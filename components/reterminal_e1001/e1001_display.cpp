#include "e1001_display.h"
#include "dirty_regions.h"
#include "http_client.h"
#include "overlay.h"
#include "panel.h"
#include "png_decoder.h"

#include <algorithm>
#include <cinttypes>
#include <ctime>
#include <string>
#include <utility>

#include <Arduino.h>
#include <esp_heap_caps.h>

#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/application.h"

namespace esphome {
namespace reterminal_e1001 {

namespace {

static const char *const TAG = "reterminal_e1001";
static constexpr int16_t DEAD_BATTERY_ENTER_PERCENT = 1;
static constexpr int16_t DEAD_BATTERY_EXIT_PERCENT = 3;

struct ScopedBool {
  explicit ScopedBool(bool &value) : value_(value) { this->value_ = true; }
  ~ScopedBool() { this->value_ = false; }

 protected:
  bool &value_;
};

}  // namespace


void E1001Display::setup() {
  this->spi_setup();

  if (this->dc_pin_ == nullptr || this->reset_pin_ == nullptr || this->busy_pin_ == nullptr) {
    ESP_LOGE(TAG, "Display control pins are not configured");
    this->mark_failed();
    return;
  }

  this->panel_.configure(this, this->dc_pin_, this->reset_pin_, this->busy_pin_);
  this->dc_pin_->setup();
  this->reset_pin_->setup();
  this->busy_pin_->setup();

  this->dc_pin_->digital_write(true);
  this->reset_pin_->digital_write(true);

  if (this->rotation_deg_ != 0 && this->rotation_deg_ != 180) {
    ESP_LOGE(TAG, "Only 0 and 180 degree rotation are supported");
    this->mark_failed();
    return;
  }
  if (this->pages_.empty()) {
    ESP_LOGE(TAG, "No pages configured");
    this->mark_failed();
    return;
  }

  this->panel_ready_ = true;
}

void E1001Display::loop() {
  if (this->is_failed()) {
    return;
  }

  this->process_pending_action_();
}

void E1001Display::update() {
  this->refresh_current_page();
}

void E1001Display::next_page() {
  if (this->is_failed() || this->requested_screen_mode_() != ScreenMode::PAGE) {
    return;
  }
  this->pending_action_ = PendingAction::NEXT_PAGE;
}

void E1001Display::previous_page() {
  if (this->is_failed() || this->requested_screen_mode_() != ScreenMode::PAGE) {
    return;
  }
  this->pending_action_ = PendingAction::PREVIOUS_PAGE;
}

void E1001Display::refresh_current_page() {
  if (this->is_failed()) {
    return;
  }
  if (this->requested_screen_mode_() != ScreenMode::PAGE || this->displayed_screen_mode_ != ScreenMode::PAGE) {
    this->refresh_battery_state();
    return;
  }
  this->pending_action_ = PendingAction::REFRESH;
}

void E1001Display::full_refresh_current_page() {
  if (this->is_failed()) {
    return;
  }
  if (this->requested_screen_mode_() != ScreenMode::PAGE) {
    this->refresh_battery_state();
    return;
  }
  this->pending_action_ = PendingAction::FULL_REFRESH;
}

void E1001Display::refresh_battery_state() {
  if (this->is_failed()) {
    return;
  }
  const ScreenMode requested_mode = this->requested_screen_mode_();
  if (requested_mode != ScreenMode::PAGE) {
    this->pending_action_ = this->displayed_screen_mode_ != requested_mode
                                ? PendingAction::STATUS_SCREEN
                                : PendingAction::NONE;
    return;
  }
  if (this->displayed_screen_mode_ != ScreenMode::PAGE) {
    this->pending_action_ = PendingAction::FULL_REFRESH;
  }
}

E1001Display::ScreenMode E1001Display::requested_screen_mode_() const {
  if (this->dead_battery_mode_) {
    return ScreenMode::DEAD_BATTERY;
  }
  return this->sleep_mode_ ? ScreenMode::SLEEP : ScreenMode::PAGE;
}

void E1001Display::set_sleep_mode(bool sleep_mode) {
  if (this->sleep_mode_ == sleep_mode) {
    return;
  }
  ESP_LOGI(TAG, "%s sleep mode", sleep_mode ? "Entering" : "Leaving");
  this->sleep_mode_ = sleep_mode;
  this->pending_action_ = PendingAction::NONE;
  this->refresh_current_page();
}

void E1001Display::hold_refresh(uint32_t duration_ms) {
  this->hold_started_ms_ = millis();
  this->hold_duration_ms_ = duration_ms;
}

void E1001Display::perform_switch_page_(bool forward) {
  const size_t count = this->pages_.size();
  this->current_page_index_ = (this->current_page_index_ + (forward ? 1U : count - 1U)) % count;
  ESP_LOGI(TAG, "Switching to page %" PRIu32 ": %s", static_cast<uint32_t>(this->current_page_index_ + 1U),
           this->pages_[this->current_page_index_].name.c_str());
  if (this->render_current_page_(true)) {
    this->displayed_screen_mode_ = ScreenMode::PAGE;
  }
}

void E1001Display::perform_refresh_current_page_(bool force_full_refresh) {
  if (!this->render_current_page_(force_full_refresh)) {
    ESP_LOGE(TAG, "Display update failed");
    return;
  }
  this->displayed_screen_mode_ = ScreenMode::PAGE;
}

void E1001Display::perform_status_refresh_() {
  const ScreenMode requested_mode = this->requested_screen_mode_();
  if (requested_mode == ScreenMode::PAGE || this->displayed_screen_mode_ == requested_mode) {
    return;
  }
  if (!this->render_status_screen_()) {
    ESP_LOGE(TAG, "Status screen update failed");
  }
}

void E1001Display::process_pending_action_() {
  if (this->refreshing_ || this->pending_action_ == PendingAction::NONE) {
    return;
  }
  if (this->hold_duration_ms_ != 0U) {
    if (millis() - this->hold_started_ms_ < this->hold_duration_ms_) {
      return;
    }
    this->hold_duration_ms_ = 0;
  }

  // Recheck before dispatch so an older button/timer action cannot overwrite a status screen.
  if (this->requested_screen_mode_() != ScreenMode::PAGE) {
    this->refresh_battery_state();
  }

  const PendingAction action = this->pending_action_;
  this->pending_action_ = PendingAction::NONE;

  switch (action) {
    case PendingAction::REFRESH:
      this->perform_refresh_current_page_(false);
      break;
    case PendingAction::FULL_REFRESH:
      this->perform_refresh_current_page_(true);
      break;
    case PendingAction::NEXT_PAGE:
      this->perform_switch_page_(true);
      break;
    case PendingAction::PREVIOUS_PAGE:
      this->perform_switch_page_(false);
      break;
    case PendingAction::STATUS_SCREEN:
      this->perform_status_refresh_();
      break;
    case PendingAction::NONE:
      break;
  }
}

void E1001Display::set_battery_percent(int16_t battery_percent) {
  if (battery_percent < 0) {
    this->battery_percent_ = -1;
    return;
  }

  this->battery_percent_ = static_cast<int16_t>(std::min<int16_t>(100, battery_percent));
  if (!this->dead_battery_mode_ && this->battery_percent_ <= DEAD_BATTERY_ENTER_PERCENT) {
    ESP_LOGW(TAG, "Entering dead battery mode at %d%%", static_cast<int>(this->battery_percent_));
    this->dead_battery_mode_ = true;
    this->pending_action_ = PendingAction::NONE;
    return;
  }

  if (this->dead_battery_mode_ && this->battery_percent_ >= DEAD_BATTERY_EXIT_PERCENT) {
    ESP_LOGI(TAG, "Leaving dead battery mode at %d%%", static_cast<int>(this->battery_percent_));
    this->dead_battery_mode_ = false;
    this->pending_action_ = PendingAction::NONE;
  }
}

void E1001Display::dump_config() {
  ESP_LOGCONFIG(TAG, "E1001 PNG 4-Gray:");
  ESP_LOGCONFIG(TAG, "  Pages: %" PRIu32, static_cast<uint32_t>(this->pages_.size()));
  for (size_t i = 0; i < this->pages_.size(); ++i) {
    ESP_LOGCONFIG(TAG, "    %" PRIu32 ": %s (%s)", static_cast<uint32_t>(i + 1U), this->pages_[i].name.c_str(),
                  this->pages_[i].url.c_str());
  }
  static const char *const HEADER_POSITIONS[] = {"bottom", "top", "none"};
  ESP_LOGCONFIG(TAG, "  Header: %s, time format %s", HEADER_POSITIONS[static_cast<uint8_t>(this->header_position_)],
                this->header_time_format_.c_str());
  ESP_LOGCONFIG(TAG, "  Size: %ux%u", WIDTH, HEIGHT);
  ESP_LOGCONFIG(TAG, "  Rotation: %u", this->rotation_deg_);
  ESP_LOGCONFIG(TAG, "  Image Gray Limit: %u%%", this->image_gray_limit_);
  ESP_LOGCONFIG(TAG, "  Partial Gray Updates: %u", this->partial_gray_updates_);
  ESP_LOGCONFIG(TAG, "  Full Refresh Every: %" PRIu32 " frames", this->full_refresh_every_);
  ESP_LOGCONFIG(TAG, "  Full Refresh Interval: %" PRIu32 " ms", this->full_refresh_interval_ms_);
  LOG_PIN("  DC Pin: ", this->dc_pin_);
  LOG_PIN("  Reset Pin: ", this->reset_pin_);
  LOG_PIN("  Busy Pin: ", this->busy_pin_);
  LOG_UPDATE_INTERVAL(this);
}

bool E1001Display::render_current_page_(bool force_full_refresh) {
  if (!this->panel_ready_) {
    ESP_LOGE(TAG, "Panel setup is incomplete");
    return false;
  }
  ScopedBool refresh_guard(this->refreshing_);
  const Page &page = this->pages_[this->current_page_index_];
  ESP_LOGI(TAG, "Rendering page %" PRIu32 "/%" PRIu32 ": %s",
           static_cast<uint32_t>(this->current_page_index_ + 1U),
           static_cast<uint32_t>(this->pages_.size()), page.name.c_str());

  if (!this->download_png_to_frame_(page.url)) {
    return false;
  }

  this->apply_header_to_frame_();
  this->apply_rotation_to_frame_();

  const bool page_changed = this->displayed_page_index_ != this->current_page_index_;
  if (this->should_do_full_refresh_for_page_(millis(), force_full_refresh || page_changed)) {
    return this->full_refresh_(page_changed ? "page change" : "forced or scheduled");
  }

  std::vector<Window> windows;
  if (!find_windows(this->previous_frame_, this->current_frame_, this->bw_mask_, this->image_gray_limit_, windows)) {
    return this->full_refresh_("changes too large");
  }
  if (windows.empty()) {
    // The panel already shows this frame (masked tiles in black/white).
    ESP_LOGD(TAG, "No display changes detected");
    return true;
  }
  const size_t gray_windows = static_cast<size_t>(std::count_if(
      windows.begin(), windows.end(), [](const Window &window) { return window.kind == WindowKind::IMAGE; }));
  if (gray_windows > 0U && this->gray_updates_since_full_ >= this->partial_gray_updates_) {
    return this->full_refresh_("image change, no gray window update left");
  }
  return this->partial_refresh_(windows, gray_windows);
}

bool E1001Display::full_refresh_(const char *reason) {
  ESP_LOGI(TAG, "Starting full 4-gray refresh (%s)", reason);
  Panel::PowerGuard panel_power_guard(this->panel_);
  if (!this->panel_.init_full_gray() || !this->panel_.push_gray_frame(this->current_frame_) ||
      !this->panel_.finalize_update()) {
    return false;
  }

  this->has_completed_update_ = true;
  this->partial_updates_since_full_ = 0;
  this->gray_updates_since_full_ = 0;
  this->bw_mask_.clear();
  this->last_full_refresh_ms_ = millis();
  this->displayed_page_index_ = this->current_page_index_;
  this->copy_current_frame_to_previous_();
  return true;
}

// Image windows are refreshed in gray with our own LUT, value windows in
// black/white. Value tiles join the mask and image tiles leave it; nothing is
// committed unless both passes succeed.
bool E1001Display::partial_refresh_(const std::vector<Window> &windows, size_t gray_windows) {
  TileMask next_mask = this->bw_mask_;
  for (const Window &window : windows) {
    next_mask.set_rect(window.rect, window.kind == WindowKind::VALUE);
  }
  apply_tile_mask(this->current_frame_, next_mask);

  ESP_LOGI(TAG, "Partial refresh: %" PRIu32 " windows (%" PRIu32 " gray)", static_cast<uint32_t>(windows.size()),
           static_cast<uint32_t>(gray_windows));
  if (gray_windows > 0U) {
    ESP_LOGI(TAG, "Image change, gray window update %" PRIu32 "/%u", this->gray_updates_since_full_ + 1U,
             this->partial_gray_updates_);
    if (!this->refresh_windows_(windows, WindowKind::IMAGE)) {
      return false;
    }
  }
  if (gray_windows < windows.size() && !this->refresh_windows_(windows, WindowKind::VALUE)) {
    return false;
  }

  this->bw_mask_ = std::move(next_mask);
  if (gray_windows > 0U) {
    this->gray_updates_since_full_++;
  }
  this->has_completed_update_ = true;
  this->partial_updates_since_full_++;
  this->displayed_page_index_ = this->current_page_index_;
  this->copy_current_frame_to_previous_();
  return true;
}

// One panel pass over the windows of one kind: gray LUT for images, the
// no-flash black/white waveform for values.
bool E1001Display::refresh_windows_(const std::vector<Window> &windows, WindowKind kind) {
  const bool gray = kind == WindowKind::IMAGE;
  Panel::PowerGuard panel_power_guard(this->panel_);
  if (!(gray ? this->panel_.init_gray_window() : this->panel_.init_partial_bw_no_flash())) {
    return false;
  }
  for (const Window &window : windows) {
    if (window.kind != kind) {
      continue;
    }
    if (!(gray ? this->panel_.push_gray_window(this->current_frame_, window.rect)
               : this->panel_.push_partial_window(this->current_frame_, window.rect))) {
      return false;
    }
  }
  return this->panel_.finalize_update();
}

bool E1001Display::render_status_screen_() {
  if (!this->panel_ready_) {
    ESP_LOGE(TAG, "Panel setup is incomplete");
    return false;
  }

  ScopedBool refresh_guard(this->refreshing_);
  const ScreenMode mode = this->requested_screen_mode_();
  this->current_frame_.clear_white();
  if (mode == ScreenMode::DEAD_BATTERY) {
    draw_dead_battery_screen(this->current_frame_);
  } else {
    draw_sleep_screen(this->current_frame_);
  }
  this->apply_rotation_to_frame_();

  ESP_LOGI(TAG, "Displaying %s screen", mode == ScreenMode::DEAD_BATTERY ? "dead battery" : "sleep");
  if (!this->full_refresh_("status screen")) {
    return false;
  }
  this->displayed_screen_mode_ = mode;
  this->displayed_page_index_ = NO_PAGE;
  return true;
}

bool E1001Display::download_png_to_frame_(const std::string &url) {
  std::vector<uint8_t> body;
  std::string content_type;
  if (!http_get(url, "image/png", MAX_PNG_BODY_SIZE, body, content_type)) {
    return false;
  }
  ESP_LOGD(TAG, "PNG body received: %" PRIu32 " bytes", static_cast<uint32_t>(body.size()));

  if (body.size() < sizeof(PNG_SIGNATURE) ||
      !std::equal(std::begin(PNG_SIGNATURE), std::end(PNG_SIGNATURE), body.begin())) {
    ESP_LOGE(TAG, "HTTP body is not a PNG image");
    return false;
  }

  if (!content_type.empty() && content_type.find("image/png") == std::string::npos) {
    ESP_LOGW(TAG, "Unexpected content type for PNG image: %s", content_type.c_str());
  }

  if (!this->parse_png_into_frame_(body)) {
    return false;
  }
  ESP_LOGD(TAG, "PNG decoded into 4-gray frame");

  return true;
}

bool E1001Display::parse_png_into_frame_(const std::vector<uint8_t> &body) {
  const PngStatus status = decode_png(body, this->current_frame_);
  if (status == PngStatus::DECODER_ALLOC_FAILED) {
    ESP_LOGE(TAG, "Unable to allocate PNG decoder, free_heap=%u, largest_heap_block=%u, free_psram=%u",
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_8BIT)),
             static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)),
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
  }
  return status == PngStatus::OK;
}

bool E1001Display::should_do_full_refresh_for_page_(uint32_t now, bool force_full_refresh) const {
  if (force_full_refresh || this->previous_frame_.empty()) {
    return true;
  }
  const RefreshPolicy policy{this->full_refresh_every_, this->full_refresh_interval_ms_};
  const RefreshHistory history{this->has_completed_update_, this->partial_updates_since_full_, this->last_full_refresh_ms_};
  return full_refresh_due(policy, history, now);
}

void E1001Display::apply_header_to_frame_() {
  if (this->header_position_ == HeaderPosition::NONE || this->current_frame_.empty()) {
    return;
  }
  const Page &page = this->pages_[this->current_page_index_];
  const HeaderState state{time(nullptr), this->current_page_index_, this->pages_.size(), page.name,
                          this->wifi_level_(), this->battery_percent_};
  draw_header(this->current_frame_, this->header_position_, this->header_time_format_, state);
}

void E1001Display::apply_rotation_to_frame_() {
  if (this->rotation_deg_ == 180U) {
    this->current_frame_.rotate_180();
  }
}

void E1001Display::copy_current_frame_to_previous_() {
  this->previous_frame_ = this->current_frame_;
}

uint8_t E1001Display::wifi_level_() const {
  if (wifi::global_wifi_component == nullptr || !wifi::global_wifi_component->is_connected()) {
    return 0U;
  }
  return wifi_level_from_rssi(true, wifi::global_wifi_component->wifi_rssi());
}

}  // namespace reterminal_e1001
}  // namespace esphome
