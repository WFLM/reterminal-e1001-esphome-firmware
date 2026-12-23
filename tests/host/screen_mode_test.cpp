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
  report(before, "a status screen counts as shown only when its refresh is done");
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

// The refresh runs in the background: loop() returns at once, and what happens
// meanwhile is handled when the refresh is done.
void loop_runs_during_refresh() {
  const int before = failures;
  Harness h;
  auto &d = h.display;
  d.setup();
  d.busy(true); d.update();
  for (int i = 0; i < 100; ++i) d.loop();
  EXPECT(count().png_requests == 0);
  d.next_page();
  for (int i = 0; i < 100; ++i) d.loop();
  EXPECT(d.page_index() == 0);
  d.busy(false); d.loop();
  EXPECT(count().png_requests == 1 && d.page_index() == 0);
  d.loop();
  EXPECT(count().png_requests == 2 && d.page_index() == 1);
  d.loop();
  EXPECT(count().png_requests == 2);
  report(before, "the loop keeps running during a refresh, a button press waits for its end");
}

void screen_changes_during_refresh() {
  const int before = failures;
  {
    Harness h;
    auto &d = h.display;
    d.setup();
    d.busy(true); d.update(); d.loop();
    d.set_sleep_mode(true); d.loop();
    d.busy(false); d.loop();
    EXPECT(d.page() && count().status_refreshes == 0);
    d.loop();
    EXPECT(d.asleep() && count().status_refreshes == 1);
  }
  {
    Harness h;
    auto &d = h.display;
    d.setup();
    d.busy(true); d.set_sleep_mode(true); d.loop();
    d.set_sleep_mode(false); d.loop();
    d.busy(false); d.loop();
    EXPECT(d.asleep());
    d.loop();
    EXPECT(d.page() && count().status_refreshes == 1 && count().page_full_refreshes == 1);
  }
  {
    // Nothing but the new battery level tells the display what to do next.
    Harness h;
    auto &d = h.display;
    d.setup();
    d.busy(true); d.update(); d.loop();
    d.set_battery_percent(1);
    d.busy(false); d.loop(); d.loop();
    EXPECT(d.empty_battery() && count().status_refreshes == 1);
    d.set_battery_percent(-1); d.loop();
    EXPECT(d.empty_battery() && count().status_refreshes == 1);
  }
  {
    Harness h;
    auto &d = h.display;
    d.setup();
    h.battery(1); d.busy(true); d.loop();
    d.set_battery_percent(50);
    d.busy(false); d.loop(); d.loop();
    EXPECT(d.page() && count().status_refreshes == 1 && count().page_full_refreshes == 1);
  }
  report(before, "sleep and battery changes during a refresh are applied after it");
}

// The timer fires every minute, so it often meets a waiting button press.
void timer_keeps_waiting_buttons() {
  const int before = failures;
  {
    Harness h;
    auto &d = h.display;
    h.boot();
    d.busy(true); h.tick(60);
    d.next_page(); d.update(); d.full_refresh_current_page();
    d.busy(false); d.loop(); d.loop();
    EXPECT(d.page_index() == 1 && count().page_full_refreshes == 2);
  }
  {
    Harness h;
    auto &d = h.display;
    h.boot();
    d.busy(true); h.tick(60);
    d.full_refresh_current_page(); d.update();
    d.busy(false); d.loop(); d.loop();
    EXPECT(d.page_index() == 0 && count().page_full_refreshes == 2);
  }
  {
    Harness h;  // the button wakes up on the other page
    auto &d = h.display;
    d.setup();
    d.busy(true); d.set_sleep_mode(true); d.loop();
    d.set_sleep_mode(false); d.next_page(); d.update();
    d.busy(false); d.loop(); d.loop();
    EXPECT(d.page() && d.page_index() == 1 && count().page_full_refreshes == 1);
  }
  report(before, "the minute timer does not replace a waiting button press");
}

// With cycle_pages off, the buttons stop at the first and the last page.
void pages_end_without_cycling() {
  const int before = failures;
  Harness h;
  auto &d = h.display;
  d.set_cycle_pages(false);
  h.boot();
  d.previous_page(); d.loop();
  EXPECT(d.page_index() == 0 && count().png_requests == 1);
  d.next_page(); d.loop();
  EXPECT(d.page_index() == 1 && count().png_requests == 2);
  d.next_page(); d.loop();
  EXPECT(d.page_index() == 1 && count().png_requests == 2);
  // A press that leads nowhere leaves a waiting green button alone.
  d.full_refresh_current_page(); d.next_page(); d.loop();
  EXPECT(d.page_index() == 1 && count().page_full_refreshes == 3);
  d.previous_page(); d.loop();
  EXPECT(d.page_index() == 0 && count().png_requests == 4);
  report(before, "without cycle_pages the buttons stop at the first and last page");
}

// Every press during a refresh counts, not just the last one.
void presses_during_refresh_add_up() {
  const int before = failures;
  {
    Harness h;  // there and back
    auto &d = h.display;
    d.set_cycle_pages(false);
    h.boot();
    d.busy(true); h.tick(60);
    d.next_page(); d.previous_page();
    d.busy(false); d.loop(); d.loop();
    EXPECT(d.page_index() == 0 && count().page_full_refreshes == 1);
    // The end of the list is counted from the waiting page as well.
    d.busy(true); h.tick(60);
    d.next_page(); d.next_page(); d.previous_page();
    d.busy(false); d.loop(); d.loop();
    EXPECT(d.page_index() == 0 && count().page_full_refreshes == 1);
  }
  {
    Harness h;
    auto &d = h.display;
    d.add_page("three", h.server.base_url() + "/two.png");
    h.boot();
    d.busy(true); h.tick(60);
    d.next_page(); d.next_page();
    d.busy(false); d.loop(); d.loop();
    EXPECT(d.page_index() == 2 && count().page_full_refreshes == 2);
  }
  {
    Harness h;  // a waiting green button survives the round trip
    auto &d = h.display;
    h.boot();
    d.busy(true); h.tick(60);
    d.full_refresh_current_page(); d.next_page(); d.previous_page();
    d.busy(false); d.loop(); d.loop();
    EXPECT(d.page_index() == 0 && count().page_full_refreshes == 2);
  }
  {
    Harness h;  // going to sleep drops a waiting press
    auto &d = h.display;
    h.boot();
    d.busy(true); h.tick(60);
    d.next_page(); d.set_sleep_mode(true); d.set_sleep_mode(false);
    d.busy(false); d.loop(); d.loop();
    EXPECT(d.page() && d.page_index() == 0);
  }
  report(before, "every button press during a refresh counts");
}

// A full refresh flashes the whole screen, so waking up must not do it twice.
void timer_during_wake_up() {
  const int before = failures;
  for (const bool sleep : {true, false}) {
    Harness h;
    auto &d = h.display;
    d.setup();
    if (sleep) d.set_sleep_mode(true); else h.battery(1);
    d.loop();
    EXPECT(!d.page());
    d.busy(true);
    if (sleep) d.set_sleep_mode(false); else h.battery(50);
    d.loop();
    d.refresh_battery_state(); d.update();
    d.busy(false); d.loop(); d.loop(); d.loop();
    EXPECT(d.page() && count().page_full_refreshes == 1);
    EXPECT(count().png_requests == 2);
  }
  report(before, "the minute timer does not repeat the full refresh of a wake-up");
}

// App.reboot() (Home Assistant or Wi-Fi lost for too long) calls on_shutdown()
// only; App.safe_reboot() (OTA, restart button) calls on_safe_shutdown() first.
void reboot(esphome::Component &component, bool safe) {
  if (safe) {
    component.on_safe_shutdown();
  }
  component.on_shutdown();
}

size_t count_lines(const std::string &wanted) {
  size_t n = 0;
  for (const std::string &line : trace::lines()) {
    n += line == wanted ? 1U : 0U;
  }
  return n;
}

// A reboot in the middle of a refresh would leave the panel under voltage.
void reboot_waits_for_refresh() {
  const int before = failures;
  for (const bool safe : {true, false}) {
    {
      Harness h;
      h.display.setup();
      reboot(h.display, safe);
      EXPECT(fake::now_ms() == 0);
    }
    {
      Harness h;
      auto &d = h.display;
      d.setup();
      d.busy(true); d.update(); d.loop();
      fake::at_ms(12000, [&d] { d.worker_.run_held(); });
      reboot(d, safe);
      EXPECT(!d.worker_.busy() && fake::now_ms() >= 12000 && fake::now_ms() < 13000);
    }
    {
      Harness h;  // a refresh that never ends must not block the reboot
      auto &d = h.display;
      d.setup();
      d.busy(true); d.update(); d.loop();
      reboot(d, safe);
      EXPECT(d.worker_.busy() && fake::now_ms() >= 25000 && fake::now_ms() < 31000);
      d.busy(false);
    }
  }
  report(before, "every kind of reboot waits for the refresh, but not forever");
}

// Once a reboot is due, the refresh ends at the next point where the panel can
// be powered off.
void reboot_cuts_refresh_short() {
  const int before = failures;
  // Still downloading, before a full or a partial refresh: the panel stays off.
  for (const bool partial : {false, true}) {
    Harness h;
    auto &d = h.display;
    if (partial) h.boot(); else d.setup();
    h.serve_page("/one.png", "one_b.png");
    const size_t powered_on = count_lines("C 04");
    d.busy(true); d.update(); d.loop();
    reboot(d, false);
    d.busy(false);
    EXPECT(count().png_requests == (partial ? 2 : 1) && count_lines("C 04") == powered_on);
  }
  // During the first window: no other window (one_b), no black/white pass (one_f).
  for (const char *fixture : {"one_b.png", "one_f.png"}) {
    Harness h;
    auto &d = h.display;
    h.boot();
    EXPECT(count_lines("C 04") == 1 && count_lines("C 12") == 1);
    h.serve_page("/one.png", fixture);
    fake::at_ms(fake::now_ms() + 200, [&d] { reboot(d, false); });
    d.update(); d.loop();
    EXPECT(count_lines("C 04") == 2 && count_lines("C 12") == 2);
    EXPECT(count_lines("C 02") == 2 && count_lines("C 07") == 2 && trace::lines().back() == "D a5");
  }
  report(before, "a reboot starts no further window and does not power the panel on");
}

void no_memory_for_worker() {
  const int before = failures;
  Harness h;
  auto &d = h.display;
  fake::worker_setup_ok = false;
  d.setup();
  EXPECT(d.is_failed());
  d.update(); d.loop();
  EXPECT(count().png_requests == 0);
  report(before, "without its task the component is marked failed");
}

// The panel makers advise a refresh at least every 24 hours.
void status_screen_is_redrawn_daily() {
  const int before = failures;
  for (const bool sleep : {true, false}) {
    Harness h;
    auto &d = h.display;
    d.setup();
    if (sleep) d.set_sleep_mode(true); else h.battery(1);
    d.loop();
    EXPECT(count().status_refreshes == 1);
    for (int minute = 1; minute < 24 * 60; ++minute) h.tick(60);
    EXPECT(count().status_refreshes == 1);
    h.panel_ok(false); h.tick(60);
    h.panel_ok(true); d.loop();
    const size_t after_failure = count().status_refreshes;
    h.tick(60);
    EXPECT(count().status_refreshes == after_failure + 1);
    for (int minute = 1; minute < 23 * 60; ++minute) h.tick(60);
    EXPECT(count().status_refreshes == after_failure + 1);
    EXPECT(sleep ? d.asleep() : d.empty_battery());
    EXPECT(count().png_requests == 0);
  }
  report(before, "a status screen is redrawn once a day");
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
  loop_runs_during_refresh();
  screen_changes_during_refresh();
  timer_keeps_waiting_buttons();
  pages_end_without_cycling();
  presses_during_refresh_add_up();
  timer_during_wake_up();
  reboot_waits_for_refresh();
  reboot_cuts_refresh_short();
  no_memory_for_worker();
  status_screen_is_redrawn_daily();
  if (failures != 0) {
    std::cerr << failures << " expectation(s) failed\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
