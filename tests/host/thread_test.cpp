// Runs refreshes in a real thread, as on the device, while the main loop keeps
// changing everything it may change. Built with ThreadSanitizer (see run.sh),
// which reports any state the two share without a handover.
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <thread>

#include "scenarios.h"

int main() {
  std::signal(SIGPIPE, SIG_IGN);
  fake::use_test_timezone();
  Harness h;
  auto &d = h.display;
  fake::worker_mode = fake::WorkerMode::THREAD;
  d.setup();

  int loops = 0;
  int refreshes = 0;
  int loops_during_refresh = 0;
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
  while (refreshes < 30 && std::chrono::steady_clock::now() < deadline) {
    const bool was_refreshing = d.worker_.busy();
    const int step = loops++ % 8;
    d.set_battery_percent(static_cast<int16_t>(step == 0 ? 1 : 50 + step));
    d.set_sleep_mode(refreshes % 5 == 4);
    if (step == 1) d.next_page();
    if (step == 3) d.full_refresh_current_page();
    if (step == 5) d.previous_page();
    d.update();
    d.loop();
    if (was_refreshing) {
      ++loops_during_refresh;
    } else if (d.worker_.busy()) {
      ++refreshes;
    }
    std::this_thread::sleep_for(std::chrono::microseconds(200));
  }
  // Let the last changes settle on a page.
  d.set_battery_percent(50);
  d.set_sleep_mode(false);
  for (int i = 0; i < 50000 && (d.worker_.busy() || !d.page() || d.pending_action_ != decltype(h.display)::PendingAction::NONE); ++i) {
    d.loop();
    std::this_thread::sleep_for(std::chrono::microseconds(200));
  }
  d.on_shutdown();
  std::cout << refreshes << " refreshes, " << loops_during_refresh << " loops meanwhile\n";
  if (refreshes < 30 || loops_during_refresh < 2 * refreshes || !d.page()) {
    std::cerr << "FAIL: the loop did not keep running, or the page did not come back\n";
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
