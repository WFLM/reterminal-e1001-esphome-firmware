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
// The panel makers advise a refresh at least every 24 hours.
static constexpr uint32_t STATUS_SCREEN_REDRAW_MS = 24U * 60U * 60U * 1000U;
// One window at most, then power off; both may run into the 10 s busy timeout.
static constexpr uint32_t SHUTDOWN_WAIT_MS = 30000;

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

  if (!this->worker_.setup()) {
    ESP_LOGE(TAG, "Not enough memory for the display task");
    this->mark_failed();
  }
}

void E1001Display::loop() {
  if (this->is_failed()) {
    return;
  }

  this->process_pending_action_();
  this->finish_refresh_();
}

// A reboot in the middle of a refresh would leave the panel under voltage. Not
// on_safe_shutdown(): a forced reboot (no Wi-Fi or API for too long) skips that.
void E1001Display::on_shutdown() {
  this->stopping_ = true;
  if (this->worker_.busy()) {
    ESP_LOGI(TAG, "Waiting for the display refresh to end");
  }
  const uint32_t start = millis();
  while (this->worker_.busy() && millis() - start < SHUTDOWN_WAIT_MS) {
    App.feed_wdt();
    delay(10);
  }
}

void E1001Display::update() {
  this->refresh_current_page();
}

void E1001Display::next_page() {
  this->step_page_(true);
}

void E1001Display::previous_page() {
  this->step_page_(false);
}

void E1001Display::step_page_(bool forward) {
  if (this->is_failed() || this->requested_screen_mode_() != ScreenMode::PAGE) {
    return;
  }
  const size_t count = this->pages_.size();
  if (!this->cycle_pages_ && this->target_page_index_ == (forward ? count - 1U : 0U)) {
    return;
  }
  this->target_page_index_ = (this->target_page_index_ + (forward ? 1U : count - 1U)) % count;
  this->queue_refresh_(PendingAction::REFRESH);
}

void E1001Display::refresh_current_page() {
  if (this->is_failed()) {
    return;
  }
  if (this->requested_screen_mode_() != ScreenMode::PAGE || this->latest_screen_mode_() != ScreenMode::PAGE) {
    this->refresh_battery_state();
    return;
  }
  this->queue_refresh_(PendingAction::REFRESH);
}

void E1001Display::full_refresh_current_page() {
  if (this->is_failed()) {
    return;
  }
  if (this->requested_screen_mode_() != ScreenMode::PAGE) {
    this->refresh_battery_state();
    return;
  }
  this->queue_refresh_(PendingAction::FULL_REFRESH);
}

void E1001Display::refresh_battery_state() {
  if (this->is_failed()) {
    return;
  }
  const ScreenMode requested_mode = this->requested_screen_mode_();
  if (requested_mode != ScreenMode::PAGE) {
    this->pending_action_ = this->status_screen_due_() ? PendingAction::STATUS_SCREEN : PendingAction::NONE;
    return;
  }
  if (this->latest_screen_mode_() != ScreenMode::PAGE) {
    this->queue_refresh_(PendingAction::FULL_REFRESH);
  }
}

void E1001Display::queue_refresh_(PendingAction refresh) {
  this->pending_action_ = std::max(this->pending_action_, refresh);
}

void E1001Display::drop_pending_() {
  this->pending_action_ = PendingAction::NONE;
  this->target_page_index_ = this->current_page_index_;
}

E1001Display::ScreenMode E1001Display::requested_screen_mode_() const {
  if (this->dead_battery_mode_) {
    return ScreenMode::DEAD_BATTERY;
  }
  return this->sleep_mode_ ? ScreenMode::SLEEP : ScreenMode::PAGE;
}

E1001Display::ScreenMode E1001Display::latest_screen_mode_() const {
  return this->refreshing_ ? this->job_.screen : this->displayed_screen_mode_;
}

// Not shown yet, or shown for so long that the picture might stick.
bool E1001Display::status_screen_due_() const {
  return this->latest_screen_mode_() != this->requested_screen_mode_() ||
         millis() - this->status_screen_drawn_ms_ >= STATUS_SCREEN_REDRAW_MS;
}

void E1001Display::set_sleep_mode(bool sleep_mode) {
  if (this->sleep_mode_ == sleep_mode) {
    return;
  }
  ESP_LOGI(TAG, "%s sleep mode", sleep_mode ? "Entering" : "Leaving");
  this->sleep_mode_ = sleep_mode;
  this->drop_pending_();
  this->refresh_current_page();
}

void E1001Display::start_page_refresh_(bool force_full) {
  if (this->target_page_index_ != this->current_page_index_) {
    this->current_page_index_ = this->target_page_index_;
    ESP_LOGI(TAG, "Switching to page %" PRIu32 ": %s", static_cast<uint32_t>(this->current_page_index_ + 1U),
             this->pages_[this->current_page_index_].name.c_str());
    force_full = true;
  }
  this->start_refresh_(ScreenMode::PAGE, force_full);
}

void E1001Display::start_refresh_(ScreenMode screen, bool force_full) {
  this->job_ = RefreshJob{screen, this->current_page_index_, force_full, this->battery_percent_, this->wifi_level_()};
  this->refreshing_ = true;
  this->worker_.start([](void *self) { static_cast<E1001Display *>(self)->run_job_(); }, this);
}

void E1001Display::finish_refresh_() {
  if (!this->refreshing_ || this->worker_.busy()) {
    return;
  }
  this->refreshing_ = false;
  if (!this->job_ok_) {
    ESP_LOGE(TAG, "Display update failed");
    return;
  }
  this->displayed_screen_mode_ = this->job_.screen;
  if (this->job_.screen != ScreenMode::PAGE) {
    this->status_screen_drawn_ms_ = millis();
  }
  // Another screen may have become due during the refresh.
  if (this->pending_action_ == PendingAction::NONE && this->requested_screen_mode_() != this->job_.screen) {
    this->refresh_battery_state();
  }
}

void E1001Display::process_pending_action_() {
  if (this->refreshing_ || this->pending_action_ == PendingAction::NONE) {
    return;
  }

  // Recheck before dispatch so an older button/timer action cannot overwrite a status screen.
  if (this->requested_screen_mode_() != ScreenMode::PAGE) {
    this->refresh_battery_state();
  }

  const PendingAction action = this->pending_action_;
  this->pending_action_ = PendingAction::NONE;

  switch (action) {
    case PendingAction::REFRESH:
      this->start_page_refresh_(false);
      break;
    case PendingAction::FULL_REFRESH:
      this->start_page_refresh_(true);
      break;
    case PendingAction::STATUS_SCREEN:
      if (this->requested_screen_mode_() != ScreenMode::PAGE) {
        this->start_refresh_(this->requested_screen_mode_(), true);
      }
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
    this->drop_pending_();
    return;
  }

  if (this->dead_battery_mode_ && this->battery_percent_ >= DEAD_BATTERY_EXIT_PERCENT) {
    ESP_LOGI(TAG, "Leaving dead battery mode at %d%%", static_cast<int>(this->battery_percent_));
    this->dead_battery_mode_ = false;
    this->drop_pending_();
  }
}

void E1001Display::dump_config() {
  ESP_LOGCONFIG(TAG, "E1001 PNG 4-Gray:");
  ESP_LOGCONFIG(TAG, "  Pages: %" PRIu32, static_cast<uint32_t>(this->pages_.size()));
  for (size_t i = 0; i < this->pages_.size(); ++i) {
    ESP_LOGCONFIG(TAG, "    %" PRIu32 ": %s (%s)", static_cast<uint32_t>(i + 1U), this->pages_[i].name.c_str(),
                  this->pages_[i].url.c_str());
  }
  ESP_LOGCONFIG(TAG, "  Cycle Pages: %s", YESNO(this->cycle_pages_));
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

void E1001Display::run_job_() {
  this->job_ok_ = this->job_.screen == ScreenMode::PAGE ? this->render_page_() : this->render_status_screen_();
}

bool E1001Display::render_page_() {
  const Page &page = this->pages_[this->job_.page_index];
  ESP_LOGI(TAG, "Rendering page %" PRIu32 "/%" PRIu32 ": %s",
           static_cast<uint32_t>(this->job_.page_index + 1U),
           static_cast<uint32_t>(this->pages_.size()), page.name.c_str());

  if (!this->download_png_to_frame_(page.url)) {
    return false;
  }

  this->apply_header_to_frame_();
  this->apply_rotation_to_frame_();

  const bool page_changed = this->displayed_page_index_ != this->job_.page_index;
  if (this->should_do_full_refresh_for_page_(millis(), this->job_.force_full || page_changed)) {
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
  if (this->stopping_) {
    return false;
  }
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
  this->displayed_page_index_ = this->job_.page_index;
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
  this->displayed_page_index_ = this->job_.page_index;
  this->copy_current_frame_to_previous_();
  return true;
}

// One panel pass over the windows of one kind: gray LUT for images, the
// no-flash black/white waveform for values.
bool E1001Display::refresh_windows_(const std::vector<Window> &windows, WindowKind kind) {
  if (this->stopping_) {
    return false;
  }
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
    if (this->stopping_) {
      this->panel_.finalize_update();
      return false;
    }
  }
  return this->panel_.finalize_update();
}

bool E1001Display::render_status_screen_() {
  const bool dead_battery = this->job_.screen == ScreenMode::DEAD_BATTERY;
  this->current_frame_.clear_white();
  if (dead_battery) {
    draw_dead_battery_screen(this->current_frame_);
  } else {
    draw_sleep_screen(this->current_frame_);
  }
  this->apply_rotation_to_frame_();

  ESP_LOGI(TAG, "Displaying %s screen", dead_battery ? "dead battery" : "sleep");
  if (!this->full_refresh_("status screen")) {
    return false;
  }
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
  const Page &page = this->pages_[this->job_.page_index];
  const HeaderState state{time(nullptr), this->job_.page_index, this->pages_.size(), page.name,
                          this->job_.wifi_level, this->job_.battery_percent};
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
