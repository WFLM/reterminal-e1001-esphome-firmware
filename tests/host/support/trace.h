#pragma once

#include <cstdint>
#include <ctime>
#include <functional>
#include <string>
#include <vector>

// Recorder for everything the component does to the outside world: SPI
// transactions, reset/busy pin activity, delays and HTTP requests.
namespace trace {

void reset();
void add(const std::string &line);
std::vector<std::string> lines();
// FNV-1a-64, and "n=<size> fnv=<16 hex digits>" as long SPI writes are traced.
uint64_t fnv1a64(const uint8_t *data, size_t size);
std::string hashed_bytes(const uint8_t *data, size_t size);

// Lines joined with '\n'. Consecutive identical lines become "<line> x<N>";
// consecutive repeats of an identical 2-line pair become "<a> | <b> x<N>".
std::string text();

}  // namespace trace

// Host stand-ins for time, pins and Wi-Fi.
namespace fake {

constexpr time_t BASE_EPOCH = 1767268800;  // 2026-01-01 12:00:00 UTC

extern bool busy_level;
extern bool wifi_connected;
extern int32_t wifi_rssi;
extern bool block_tz_override;
extern time_t epoch_base;

uint32_t now_ms();
void advance_ms(uint32_t ms);
// Run `action` once, inside the delay() that brings the clock to `ms`.
void at_ms(uint32_t ms, std::function<void()> action);
void run_due_action();

// BUSY reads with index >= n (counted from the last reset()) return "busy"
// until busy_release(); other reads return busy_level.
void busy_stuck_from_read(uint32_t n);
void busy_release();
uint32_t busy_reads();

// Restore every fake to its initial state.
void reset();

// TZ=UTC0 for the whole process, then ignore later attempts to change TZ.
void use_test_timezone();

}  // namespace fake
