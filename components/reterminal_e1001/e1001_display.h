#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "esphome/components/spi/spi.h"
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "dirty_regions.h"
#include "frame.h"
#include "overlay.h"
#include "panel.h"
#include "worker.h"

namespace esphome {
namespace reterminal_e1001 {

// One configured page: its name in the header and the URL of its PNG.
struct Page {
  std::string name;
  std::string url;
};

class E1001Display : public PollingComponent, public PanelSpiDevice {
 public:
  void add_page(const std::string &name, const std::string &url) { this->pages_.push_back(Page{name, url}); }
  void set_cycle_pages(bool cycle_pages) { this->cycle_pages_ = cycle_pages; }
  void set_header_position(HeaderPosition position) { this->header_position_ = position; }
  void set_header_time_format(const std::string &format) { this->header_time_format_ = format; }
  void set_image_gray_limit(uint8_t percent) { this->image_gray_limit_ = percent; }
  void set_partial_gray_updates(uint8_t count) { this->partial_gray_updates_ = count; }
  void set_rotation_deg(uint16_t rotation_deg) { this->rotation_deg_ = rotation_deg; }
  void set_full_refresh_every(uint32_t full_refresh_every) { this->full_refresh_every_ = full_refresh_every; }
  void set_full_refresh_interval_ms(uint32_t full_refresh_interval_ms) {
    this->full_refresh_interval_ms_ = full_refresh_interval_ms;
  }
  void set_dc_pin(GPIOPin *dc_pin) { this->dc_pin_ = dc_pin; }
  void set_reset_pin(GPIOPin *reset_pin) { this->reset_pin_ = reset_pin; }
  void set_busy_pin(GPIOPin *busy_pin) { this->busy_pin_ = busy_pin; }

  void setup() override;
  void loop() override;
  void update() override;
  void dump_config() override;
  void on_shutdown() override;
  void next_page();
  void previous_page();
  void refresh_current_page();
  void full_refresh_current_page();
  void refresh_battery_state();
  void set_battery_percent(int16_t battery_percent);
  void set_sleep_mode(bool sleep_mode);

  float get_setup_priority() const override { return setup_priority::HARDWARE; }

 protected:
  // A later one includes what the earlier ones do, see queue_refresh_().
  enum class PendingAction : uint8_t {
    NONE = 0,
    REFRESH = 1,
    FULL_REFRESH = 2,
    STATUS_SCREEN = 3,
  };

  enum class ScreenMode : uint8_t {
    PAGE = 0,
    DEAD_BATTERY = 1,
    SLEEP = 2,
  };

  // What a refresh needs to know, copied when it starts: the main loop may
  // change the originals while it runs.
  struct RefreshJob {
    ScreenMode screen{ScreenMode::PAGE};
    size_t page_index{0};
    bool force_full{false};
    int16_t battery_percent{-1};
    uint8_t wifi_level{0};
  };

  // Main loop
  void process_pending_action_();
  // Unless a waiting action, such as the green button, already does more.
  void queue_refresh_(PendingAction refresh);
  void drop_pending_();
  void step_page_(bool forward);
  void start_page_refresh_(bool force_full);
  void start_refresh_(ScreenMode screen, bool force_full);
  void finish_refresh_();
  ScreenMode requested_screen_mode_() const;
  // The screen being drawn now or, between refreshes, the one on the panel.
  ScreenMode latest_screen_mode_() const;
  bool status_screen_due_() const;
  uint8_t wifi_level_() const;

  // Worker task: everything below runs there and reads the state from `job_`.
  void run_job_();
  bool render_page_();
  bool render_status_screen_();
  bool download_png_to_frame_(const std::string &url);
  bool parse_png_into_frame_(const std::vector<uint8_t> &body);
  bool should_do_full_refresh_for_page_(uint32_t now, bool force_full_refresh) const;
  void apply_header_to_frame_();
  // Turn the finished upright picture for a device mounted upside down.
  void apply_rotation_to_frame_();
  void copy_current_frame_to_previous_();
  bool full_refresh_(const char *reason);
  bool partial_refresh_(const std::vector<Window> &windows, size_t gray_windows);
  bool refresh_windows_(const std::vector<Window> &windows, WindowKind kind);

  // Config
  std::vector<Page> pages_;
  bool cycle_pages_{true};
  HeaderPosition header_position_{HeaderPosition::BOTTOM};
  std::string header_time_format_{"%H:%M"};
  uint8_t image_gray_limit_{75};
  uint8_t partial_gray_updates_{3};
  uint16_t rotation_deg_{0};
  uint32_t full_refresh_every_{10};
  uint32_t full_refresh_interval_ms_{3600000U};
  GPIOPin *dc_pin_{nullptr};
  GPIOPin *reset_pin_{nullptr};
  GPIOPin *busy_pin_{nullptr};

  // Main loop state
  int16_t battery_percent_{-1};
  bool dead_battery_mode_{false};
  bool sleep_mode_{false};
  size_t current_page_index_{0};
  size_t target_page_index_{0};  // moved by the buttons, current from the next refresh on
  PendingAction pending_action_{PendingAction::NONE};
  ScreenMode displayed_screen_mode_{ScreenMode::PAGE};
  uint32_t status_screen_drawn_ms_{0};
  bool refreshing_{false};  // from start_refresh_() to finish_refresh_()

  // Set by the main loop before a reboot: the worker task then powers the panel
  // off as soon as it can and does not power it on again.
  std::atomic<bool> stopping_{false};

  // While `refreshing_` is set, nobody changes the job, and only the worker task
  // touches the rest.
  RefreshJob job_;
  bool job_ok_{false};
  static constexpr size_t NO_PAGE = std::numeric_limits<size_t>::max();
  size_t displayed_page_index_{NO_PAGE};
  Panel panel_;
  Frame current_frame_;
  Frame previous_frame_;

  bool has_completed_update_{false};
  uint32_t partial_updates_since_full_{0};
  uint32_t last_full_refresh_ms_{0};
  // Tiles shown in black/white, and gray-window updates, since the last full refresh.
  TileMask bw_mask_;
  uint32_t gray_updates_since_full_{0};

  Worker worker_;  // last, so that it goes first
};

}  // namespace reterminal_e1001
}  // namespace esphome
