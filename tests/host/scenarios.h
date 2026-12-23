#pragma once
// Golden scenarios: each drives the display through the fakes and the
// fixture server; the trace they leave is compared byte for byte.

#include <fstream>
#include <functional>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "e1001_display.h"
#include "fixture_server.h"
#include "host_worker.h"
#include "trace.h"

using Impl = esphome::reterminal_e1001::E1001Display;

// Exposes the protected state the scenarios and screen-mode tests use.
// These names must stay in E1001Display.
template<class T> struct Probe : T {
  using typename T::PendingAction;
  using typename T::ScreenMode;
  using T::current_frame_;
  using T::current_page_index_;
  using T::displayed_screen_mode_;
  using T::pending_action_;
  using T::target_page_index_;
  using T::worker_;

  bool asleep() const { return this->displayed_screen_mode_ == ScreenMode::SLEEP; }
  bool empty_battery() const { return this->displayed_screen_mode_ == ScreenMode::DEAD_BATTERY; }
  bool page() const { return this->displayed_screen_mode_ == ScreenMode::PAGE; }
  void stale_button() {
    this->target_page_index_ = 1;
    this->pending_action_ = PendingAction::REFRESH;
  }
  void stale_timer() { this->pending_action_ = PendingAction::FULL_REFRESH; }
  // busy(true): a refresh started from now on stays unfinished until busy(false).
  void busy(bool value) {
    fake::worker_mode = value ? fake::WorkerMode::HELD : fake::WorkerMode::INLINE;
    if (!value) {
      this->worker_.run_held();
    }
  }
  size_t page_index() const { return this->current_page_index_; }
};

inline std::string read_fixture(const std::string &name) {
  std::ifstream in(std::string(E1001_FIXTURE_DIR) + "/" + name, std::ios::binary);
  if (!in) {
    throw std::runtime_error("missing fixture: " + name);
  }
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

struct Harness {
  FixtureServer server;
  esphome::GPIOPin dc{"DC"};
  esphome::GPIOPin rst{"RST"};
  esphome::GPIOPin busy{"BUSY"};
  Probe<Impl> display;

  Harness() {
    trace::reset();
    fake::reset();
    this->server.start();
    this->server.clear_all();
    this->serve_page("/one.png", "one_a.png");
    this->serve_page("/two.png", "two.png");
    this->display.add_page("one", this->server.base_url() + "/one.png");
    this->display.add_page("two", this->server.base_url() + "/two.png");
    this->display.set_header_position(esphome::reterminal_e1001::HeaderPosition::BOTTOM);
    this->display.set_header_time_format("%H:%M");
    this->display.set_dc_pin(&this->dc);
    this->display.set_reset_pin(&this->rst);
    this->display.set_busy_pin(&this->busy);
    this->display.set_rotation_deg(0);
    this->display.set_full_refresh_every(10);
    this->display.set_full_refresh_interval_ms(3600000);
    this->display.set_image_gray_limit(75);
    this->display.set_partial_gray_updates(3);
    this->display.set_battery_percent(57);
  }

  void boot() {
    this->display.setup();
    this->display.update();
    this->display.loop();
  }

  void tick(uint32_t seconds) {
    fake::advance_ms(seconds * 1000U);
    this->display.update();
    this->display.loop();
  }

  void serve_page(const std::string &path, const std::string &fixture) {
    this->server.set(path, {200, "image/png", read_fixture(fixture), true, {}});
  }

  void serve_status(const std::string &path, int status) {
    this->server.set(path, {status, "text/plain", "error", true, {}});
  }

  // Stand-ins for the stubs of the original sleep/dead-battery test (a Python script
  // outside this repo; see screen_mode_test.cpp).
  void panel_ok(bool ok) { fake::busy_level = !ok; }
  void page_ok(bool ok) {
    if (ok) {
      this->serve_page("/one.png", "one_a.png");
      this->serve_page("/two.png", "two.png");
    } else {
      this->serve_status("/one.png", 500);
      this->serve_status("/two.png", 500);
    }
  }
  void battery(int16_t percent) {
    this->display.set_battery_percent(percent);
    this->display.refresh_battery_state();
  }
};

struct Scenario {
  const char *name;
  std::function<void(Harness &)> run;
};

// BUSY read indices (counted from fake::reset()) of specific busy waits, taken
// from the traces of the matching non-failing scenarios. See golden/*.trace.
constexpr uint32_t BOOT_FULL_REFRESH_WAIT_READ = 1;  // boot_full: 0 = power on, 1 = display refresh after C 12, 2 = power off
constexpr uint32_t PARTIAL_POWER_ON_WAIT_READ = 3;  // value_change_partial: 0-2 boot, 3 = partial power on
constexpr uint32_t PARTIAL_REFRESH_WAIT_READ = 4;  // value_change_partial: 4 = display refresh of the first window
constexpr uint32_t PARTIAL_POWER_OFF_WAIT_READ = 7;  // value_change_partial: 5-6 = other windows, 7 = power off
constexpr uint32_t GRAY_WINDOW_REFRESH_WAIT_READ = 4;  // icon_change_gray_window: 3 = gray power on, 4 = window refresh

inline std::vector<Scenario> all_scenarios() {
  std::vector<Scenario> s;
  s.push_back({"boot_full", [](Harness &h) { h.boot(); }});
  s.push_back({"value_change_partial", [](Harness &h) {
                 h.boot();
                 h.serve_page("/one.png", "one_b.png");
                 h.tick(60);
               }});
  s.push_back({"two_value_windows", [](Harness &h) {
                 h.boot();
                 h.serve_page("/one.png", "one_e.png");
                 h.tick(0);
               }});
  s.push_back({"icon_change_gray_window", [](Harness &h) {
                 h.display.set_partial_gray_updates(1);
                 h.boot();
                 h.serve_page("/one.png", "one_d.png");
                 h.tick(0);
               }});
  s.push_back({"second_icon_change_full", [](Harness &h) {
                 h.display.set_partial_gray_updates(1);
                 h.boot();
                 h.serve_page("/one.png", "one_d.png");
                 h.tick(0);
                 h.serve_page("/one.png", "one_a.png");
                 h.tick(0);
               }});
  s.push_back({"icon_change_full_when_disabled", [](Harness &h) {
                 h.display.set_partial_gray_updates(0);
                 h.boot();
                 h.serve_page("/one.png", "one_d.png");
                 h.tick(0);
               }});
  s.push_back({"gray_updates_limit_default", [](Harness &h) {
                 h.boot();
                 for (const char *fixture : {"one_d.png", "one_a.png", "one_d.png", "one_a.png"}) {
                   h.serve_page("/one.png", fixture);
                   h.tick(0);
                 }
               }});
  s.push_back({"icon_and_value_change", [](Harness &h) {
                 h.boot();
                 h.serve_page("/one.png", "one_f.png");
                 h.tick(0);
               }});
  s.push_back({"unchanged_no_spi", [](Harness &h) {
                 h.boot();
                 h.tick(0);
               }});
  s.push_back({"mask_keeps_value_stable", [](Harness &h) {
                 h.boot();
                 h.serve_page("/one.png", "one_h.png");
                 h.tick(0);
                 h.tick(0);
               }});
  s.push_back({"page_change_clears_mask", [](Harness &h) {
                 h.boot();
                 h.serve_page("/one.png", "one_h.png");
                 h.tick(0);
                 h.display.next_page();
                 h.display.loop();
                 h.display.previous_page();
                 h.display.loop();
                 h.tick(0);
               }});
  s.push_back({"too_many_windows_full", [](Harness &h) {
                 h.boot();
                 h.serve_page("/one.png", "one_many.png");
                 h.tick(0);
               }});
  s.push_back({"too_large_area_full", [](Harness &h) {
                 h.boot();
                 h.serve_page("/one.png", "one_big.png");
                 h.tick(0);
               }});
  s.push_back({"many_image_windows_full", [](Harness &h) {
                 h.boot();
                 h.serve_page("/one.png", "one_icons.png");
                 h.tick(0);
               }});
  s.push_back({"gray_window_refresh_timeout", [](Harness &h) {
                 h.boot();
                 h.serve_page("/one.png", "one_d.png");
                 fake::busy_stuck_from_read(GRAY_WINDOW_REFRESH_WAIT_READ);
                 h.tick(0);
                 fake::busy_release();
                 h.tick(0);
               }});
  s.push_back({"full_refresh_every", [](Harness &h) {
                 h.display.set_full_refresh_every(2);
                 h.boot();
                 h.serve_page("/one.png", "one_b.png");
                 h.tick(60);
                 h.serve_page("/one.png", "one_a.png");
                 h.tick(60);
               }});
  s.push_back({"full_refresh_interval", [](Harness &h) {
                 h.boot();
                 h.serve_page("/one.png", "one_b.png");
                 h.tick(3600);
               }});
  s.push_back({"page_navigation", [](Harness &h) {
                 h.boot();
                 h.display.next_page();
                 h.display.loop();
                 h.display.previous_page();
                 h.display.loop();
               }});
  s.push_back({"rotation_180", [](Harness &h) {
                 h.display.set_rotation_deg(180);
                 h.boot();
               }});
  s.push_back({"rotation_180_value_change", [](Harness &h) {
                 h.display.set_rotation_deg(180);
                 h.boot();
                 h.serve_page("/one.png", "one_b.png");
                 h.tick(60);
               }});
  s.push_back({"dead_battery", [](Harness &h) {
                 h.boot();
                 for (int16_t percent : {1, 2, 3}) {
                   h.display.set_battery_percent(percent);
                   h.display.refresh_battery_state();
                   h.display.loop();
                 }
               }});
  s.push_back({"sleep_mode", [](Harness &h) {
                 h.boot();
                 h.display.set_sleep_mode(true);
                 h.display.loop();
                 h.tick(60);
                 h.display.set_sleep_mode(false);
                 h.display.loop();
               }});
  s.push_back({"busy_timeout", [](Harness &h) {
                 fake::busy_level = true;
                 h.boot();
                 fake::busy_level = false;
                 h.tick(60);
               }});
  s.push_back({"partial_power_on_timeout", [](Harness &h) {
                 h.boot();
                 h.serve_page("/one.png", "one_b.png");
                 fake::busy_stuck_from_read(PARTIAL_POWER_ON_WAIT_READ);
                 h.tick(60);
                 fake::busy_release();
                 h.tick(60);
               }});
  s.push_back({"full_display_refresh_timeout", [](Harness &h) {
                 fake::busy_stuck_from_read(BOOT_FULL_REFRESH_WAIT_READ);
                 h.boot();
                 fake::busy_release();
                 h.tick(60);
               }});
  s.push_back({"partial_display_refresh_timeout", [](Harness &h) {
                 h.boot();
                 h.serve_page("/one.png", "one_b.png");
                 fake::busy_stuck_from_read(PARTIAL_REFRESH_WAIT_READ);
                 h.tick(60);
                 fake::busy_release();
                 h.tick(60);
               }});
  s.push_back({"power_off_timeout_then_recover", [](Harness &h) {
                 h.boot();
                 h.serve_page("/one.png", "one_b.png");
                 fake::busy_stuck_from_read(PARTIAL_POWER_OFF_WAIT_READ);
                 h.tick(60);
                 fake::busy_release();
                 h.tick(60);
               }});
  s.push_back({"png_http_error", [](Harness &h) {
                 h.boot();
                 h.serve_status("/one.png", 500);
                 h.tick(60);
                 h.serve_page("/one.png", "one_a.png");
                 h.tick(60);
               }});
  s.push_back({"renderer_refused", [](Harness &h) {
                 h.boot();
                 h.server.stop();
                 h.tick(60);
                 h.server.start();
                 h.tick(60);
               }});
  s.push_back({"wrong_size_png", [](Harness &h) {
                 h.boot();
                 h.serve_page("/one.png", "small.png");
                 h.tick(60);
               }});
  s.push_back({"header_wifi_0", [](Harness &h) {
                 fake::wifi_connected = false;
                 h.boot();
               }});
  s.push_back({"header_wifi_1", [](Harness &h) {
                 fake::wifi_rssi = -80;
                 h.boot();
               }});
  s.push_back({"header_wifi_3", [](Harness &h) {
                 fake::wifi_rssi = -50;
                 h.boot();
               }});
  s.push_back({"header_battery_unknown", [](Harness &h) {
                 h.display.set_battery_percent(-1);  // back to the initial "unknown" (-1), drawn as "--"
                 h.boot();
               }});
  s.push_back({"header_battery_100", [](Harness &h) {
                 h.display.set_battery_percent(100);
                 h.boot();
               }});
  s.push_back({"header_clock_unsynced", [](Harness &h) {
                 fake::epoch_base = 0;
                 h.boot();
               }});

  // The five blocks of the original sleep/dead-battery test, step for step,
  // with real panel and HTTP traffic instead of stubs.
  s.push_back({"sleep_suite_1", [](Harness &h) {
                 auto &d = h.display;
                 d.setup();
                 d.update(); d.set_sleep_mode(true); d.loop();
                 for (int i = 0; i < 120; ++i) {
                   d.update(); d.full_refresh_current_page(); d.next_page(); d.previous_page();
                   d.refresh_battery_state(); d.set_sleep_mode(true); d.loop();
                 }
                 d.stale_button(); d.loop(); d.stale_timer(); d.loop();
                 d.set_sleep_mode(false); d.loop();
                 d.loop();
                 d.next_page(); d.loop();
                 d.previous_page(); d.loop();
               }});
  s.push_back({"sleep_suite_2", [](Harness &h) {
                 auto &d = h.display;
                 d.setup();
                 d.set_sleep_mode(true); d.loop();
                 d.set_battery_percent(1); d.loop();
                 d.refresh_battery_state(); d.loop();
                 h.battery(2); d.update(); d.loop();
                 h.battery(-1); d.update(); d.loop();
                 h.battery(3); d.loop();
                 h.battery(1); d.loop(); d.set_sleep_mode(false); d.loop();
                 h.battery(3); d.loop();
               }});
  s.push_back({"sleep_suite_3", [](Harness &h) {
                 auto &d = h.display;
                 d.setup();
                 d.set_sleep_mode(true); d.set_sleep_mode(false); d.loop();
                 h.battery(1); d.set_sleep_mode(true); d.loop();
               }});
  s.push_back({"sleep_suite_4", [](Harness &h) {
                 auto &d = h.display;
                 d.setup();
                 h.panel_ok(false);
                 d.set_sleep_mode(true); d.loop();
                 for (int i = 0; i < 100; ++i) d.loop();
                 h.panel_ok(true); d.update(); d.loop();
                 h.page_ok(false); d.set_sleep_mode(false); d.loop();
                 h.page_ok(true); d.update(); d.loop();
               }});
  s.push_back({"sleep_suite_5", [](Harness &h) {
                 auto &d = h.display;
                 d.setup();
                 d.busy(true); d.set_sleep_mode(true); d.loop();
                 d.busy(false); d.loop();
               }});
  return s;
}
