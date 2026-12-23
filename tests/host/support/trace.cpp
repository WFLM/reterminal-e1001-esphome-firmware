#include "trace.h"

#include "host_worker.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <utility>

namespace trace {

namespace {
std::mutex mutex;
std::vector<std::string> recorded;
}  // namespace

uint64_t fnv1a64(const uint8_t *data, size_t size) {
  uint64_t hash = 0xcbf29ce484222325ULL;
  for (size_t i = 0; i < size; ++i) {
    hash ^= data[i];
    hash *= 0x100000001b3ULL;
  }
  return hash;
}

std::string hashed_bytes(const uint8_t *data, size_t size) {
  char buffer[17];
  std::snprintf(buffer, sizeof(buffer), "%016llx", static_cast<unsigned long long>(fnv1a64(data, size)));
  return "n=" + std::to_string(size) + " fnv=" + buffer;
}

void reset() {
  std::lock_guard<std::mutex> lock(mutex);
  recorded.clear();
}

void add(const std::string &line) {
  std::lock_guard<std::mutex> lock(mutex);
  recorded.push_back(line);
}

std::vector<std::string> lines() {
  std::lock_guard<std::mutex> lock(mutex);
  return recorded;
}

std::string text() {
  const std::vector<std::string> all = lines();
  std::string out;
  size_t i = 0;
  while (i < all.size()) {
    size_t run = 1;
    while (i + run < all.size() && all[i + run] == all[i]) {
      ++run;
    }
    if (run > 1) {
      out += all[i] + " x" + std::to_string(run) + "\n";
      i += run;
      continue;
    }
    size_t pairs = 1;
    while (i + 2 * pairs + 1 < all.size() && all[i + 2 * pairs] == all[i] && all[i + 2 * pairs + 1] == all[i + 1]) {
      ++pairs;
    }
    if (pairs > 1) {
      out += all[i] + " | " + all[i + 1] + " x" + std::to_string(pairs) + "\n";
      i += 2 * pairs;
      continue;
    }
    out += all[i] + "\n";
    ++i;
  }
  return out;
}

}  // namespace trace

namespace fake {

bool busy_level = false;
bool wifi_connected = true;
int32_t wifi_rssi = -60;
bool block_tz_override = false;
time_t epoch_base = BASE_EPOCH;
WorkerMode worker_mode = WorkerMode::INLINE;
bool worker_setup_ok = true;

namespace {
std::atomic<uint32_t> clock_ms{0};  // read by the main loop while the worker waits
uint32_t busy_read_count = 0;
bool busy_stuck = false;
uint32_t busy_stuck_from = 0;
uint32_t action_ms = 0;
std::function<void()> action;
}  // namespace

uint32_t now_ms() { return clock_ms; }
void advance_ms(uint32_t ms) { clock_ms += ms; }

void at_ms(uint32_t ms, std::function<void()> new_action) {
  action_ms = ms;
  action = std::move(new_action);
}

void run_due_action() {
  if (action && now_ms() >= action_ms) {
    std::exchange(action, nullptr)();
  }
}

void busy_stuck_from_read(uint32_t n) {
  busy_stuck = true;
  busy_stuck_from = n;
}

void busy_release() { busy_stuck = false; }

uint32_t busy_reads() { return busy_read_count; }

// Called by the fake BUSY pin: returns the level for the next read.
bool next_busy_read() {
  const uint32_t index = busy_read_count++;
  if (busy_stuck && index >= busy_stuck_from) {
    return true;
  }
  return busy_level;
}

void reset_dc();

void reset() {
  clock_ms = 0;
  action = nullptr;
  busy_read_count = 0;
  busy_release();
  busy_level = false;
  reset_dc();
  wifi_connected = true;
  wifi_rssi = -60;
  epoch_base = BASE_EPOCH;
  worker_mode = WorkerMode::INLINE;
  worker_setup_ok = true;
}

void use_test_timezone() {
  block_tz_override = false;
  setenv("TZ", "UTC0", 1);
  tzset();
  block_tz_override = true;
}

}  // namespace fake
