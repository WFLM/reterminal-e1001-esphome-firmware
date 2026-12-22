// Port of the five blocks of the original sleep/dead-battery test (a Python
// script that stubbed the panel; not part of this repo), driving the real
// component through the fakes.
//
// The Python harness stubbed render_current_page_ and the best-effort panel
// shutdown, so its counters mean:
//   page_updates      -> png_requests:        "HTTP GET /*.png" lines
//   panel_updates     -> status_refreshes:    segments (ending at "C 07") with
//                        "C 12" and no "HTTP GET" (a status screen drawn)
//   full_page_updates -> page_full_refreshes: segments with a PNG request and a
//                        full init ("C 00" followed by "D 1f")
// A real page render and the shutdown after a failed init also end in "C 07",
// so counting every "C 07" would not match the original's numbers.
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <string>

#include "scenarios.h"

namespace {

int failures = 0;

void expect(bool condition, const char *what, int line) {
  if (!condition) {
    ++failures;
    std::cerr << "screen_mode_test.cpp:" << line << ": expected " << what << "\n";
  }
}
#define EXPECT(cond) expect((cond), #cond, __LINE__)

void report(int failures_before, const char *name) {
  std::cout << (failures == failures_before ? "PASS: " : "FAIL: ") << name << "\n";
}

struct Counts {
  size_t png_requests = 0;
  size_t status_refreshes = 0;
  size_t page_full_refreshes = 0;
};

bool starts_with(const std::string &s, const std::string &p) { return s.rfind(p, 0) == 0; }
bool ends_with(const std::string &s, const std::string &p) {
  return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0;
}

Counts count() {
  Counts c;
  bool any_get = false, png_get = false, refresh = false, full_init = false;
  std::string previous;
  for (const std::string &line : trace::lines()) {
    if (starts_with(line, "HTTP GET /") && ends_with(line, ".png")) {
      ++c.png_requests;
      png_get = true;
    }
    if (starts_with(line, "HTTP GET ")) {
      any_get = true;
    }
    if (line == "C 12") {
      refresh = true;
    }
    if (previous == "C 00" && line == "D 1f") {
      full_init = true;
    }
    if (line == "C 07") {
      if (refresh && !any_get) {
        ++c.status_refreshes;
      }
      if (png_get && full_init) {
        ++c.page_full_refreshes;
      }
      any_get = png_get = refresh = full_init = false;
    }
    previous = line;
  }
  return c;
}

void block_1() {
  const int before = failures;
  Harness h;
  auto &d = h.display;
  d.setup();
  d.update(); d.set_sleep_mode(true); d.loop();
  EXPECT(d.asleep() && count().status_refreshes == 1);
  for (int i = 0; i < 120; ++i) {
    d.update(); d.full_refresh_current_page(); d.next_page(); d.previous_page();
    d.refresh_battery_state(); d.set_sleep_mode(true); d.loop();
  }
  EXPECT(count().status_refreshes == 1 && count().png_requests == 0);
  d.stale_button(); d.loop(); d.stale_timer(); d.loop();
  EXPECT(count().status_refreshes == 1);
  d.set_sleep_mode(false); d.loop();
  EXPECT(d.page() && count().png_requests == 1 && count().page_full_refreshes == 1);
  d.loop(); EXPECT(count().png_requests == 1);
  d.next_page(); d.loop(); EXPECT(d.page_index() == 1);
  d.previous_page(); d.loop(); EXPECT(d.page_index() == 0);
  report(before, "one sleep frame, timers/buttons blocked, full wake, navigation restored");
}

void block_2() {
  const int before = failures;
  Harness h;
  auto &d = h.display;
  d.setup();
  d.set_sleep_mode(true); d.loop();
  d.set_battery_percent(1); d.loop();
  EXPECT(d.asleep() && count().status_refreshes == 1);
  d.refresh_battery_state(); d.loop();
  EXPECT(d.empty_battery() && count().status_refreshes == 2);
  h.battery(2); d.update(); d.loop();
  EXPECT(d.empty_battery() && count().status_refreshes == 2);
  h.battery(-1); d.update(); d.loop();
  EXPECT(d.empty_battery() && count().status_refreshes == 2);
  h.battery(3); d.loop();
  EXPECT(d.asleep() && count().status_refreshes == 3 && count().png_requests == 0);
  h.battery(1); d.loop(); d.set_sleep_mode(false); d.loop();
  EXPECT(d.empty_battery() && count().status_refreshes == 4 && count().png_requests == 0);
  h.battery(3); d.loop();
  EXPECT(d.page() && count().page_full_refreshes == 1);
  report(before, "battery priority, 1/3 percent hysteresis, recharge respects sleep");
}

void block_3() {
  const int before = failures;
  Harness h;
  auto &d = h.display;
  d.setup();
  d.set_sleep_mode(true); d.set_sleep_mode(false); d.loop();
  EXPECT(d.page() && count().status_refreshes == 0 && count().png_requests == 1);
  h.battery(1); d.set_sleep_mode(true); d.loop();
  EXPECT(d.empty_battery() && count().status_refreshes == 1);
  report(before, "rapid state changes discard obsolete frames");
}

void block_4() {
  const int before = failures;
  Harness h;
  auto &d = h.display;
  d.setup();
  h.panel_ok(false);
  d.set_sleep_mode(true); d.loop();
  for (int i = 0; i < 100; ++i) d.loop();
  EXPECT(count().status_refreshes == 0);
  h.panel_ok(true); d.update(); d.loop();
  EXPECT(d.asleep() && count().status_refreshes == 1);
  h.page_ok(false); d.set_sleep_mode(false); d.loop();
  EXPECT(d.asleep());
  h.page_ok(true); d.update(); d.loop();
  // Python: full_page_updates == 2 counted a stubbed render attempt that the
  // real code aborts at the PNG 500, before any panel init. Here: two PNG
  // requests, one of which led to a full refresh.
  EXPECT(d.page() && count().png_requests == 2 && count().page_full_refreshes == 1);
  report(before, "failed transitions retry on next update without a busy loop");
}

void block_5() {
  const int before = failures;
  Harness h;
  auto &d = h.display;
  d.setup();
  d.busy(true); d.set_sleep_mode(true); d.loop(); EXPECT(count().status_refreshes == 0);
  d.busy(false); d.loop(); EXPECT(d.asleep() && count().status_refreshes == 1);
  report(before, "status transitions wait for an ongoing refresh");
}

// With rotation 180 the panel gets the upright picture turned as a whole,
// including the header and the status screens.
void rotation_turns_everything() {
  const int before = failures;
  auto frame = [](uint16_t rotation, int screen) {
    Harness h;
    h.display.set_rotation_deg(rotation);
    h.display.setup();
    if (screen == 1) h.display.set_sleep_mode(true);
    if (screen == 2) h.battery(1);
    h.display.update();
    h.display.loop();
    EXPECT(screen == 1 ? h.display.asleep() : screen == 2 ? h.display.empty_battery() : h.display.page());
    return h.display.current_frame_;
  };
  for (int screen = 0; screen < 3; ++screen) {
    auto upright = frame(0, screen);
    const auto turned = frame(180, screen);
    EXPECT(upright.bytes() != turned.bytes());
    upright.rotate_180();
    EXPECT(upright.bytes() == turned.bytes());
  }
  report(before, "rotation 180 turns the page, the header and the status screens");
}

// A refresh blocks the main loop, so it must not start while the buzzer sounds.
void refresh_waits_for_hold() {
  const int before = failures;
  Harness h;
  auto &d = h.display;
  d.setup();
  d.hold_refresh(150);
  d.update(); d.loop();
  EXPECT(count().png_requests == 0);
  fake::advance_ms(149); d.loop();
  EXPECT(count().png_requests == 0);
  fake::advance_ms(1); d.loop();
  EXPECT(d.page() && count().png_requests == 1);
  d.update(); d.loop();
  EXPECT(count().png_requests == 2);
  report(before, "a held refresh starts when the hold ends");
}

}  // namespace

int main() {
  std::signal(SIGPIPE, SIG_IGN);
  fake::use_test_timezone();
  block_1();
  block_2();
  block_3();
  block_4();
  block_5();
  rotation_turns_everything();
  refresh_waits_for_hold();
  if (failures != 0) {
    std::cerr << failures << " expectation(s) failed\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
