// Bodies of the host fakes, plus the link-time wrappers for time() and setenv().
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

#include "esp_heap_caps.h"
#include "esphome/components/spi/spi.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "trace.h"

namespace fake {

bool next_busy_read();

namespace {
bool dc_level = false;

std::string hex_byte(uint8_t value) {
  char buffer[3];
  std::snprintf(buffer, sizeof(buffer), "%02x", value);
  return buffer;
}
}  // namespace

void reset_dc() { dc_level = false; }

}  // namespace fake

void *heap_caps_malloc(size_t size, uint32_t) { return std::malloc(size); }
void heap_caps_free(void *ptr) { std::free(ptr); }
unsigned int heap_caps_get_free_size(uint32_t) { return 8U * 1024U * 1024U; }
unsigned int heap_caps_get_largest_free_block(uint32_t) { return 4U * 1024U * 1024U; }

namespace esphome {

Application App;

void GPIOPin::digital_write(bool value) {
  if (this->label_ == "DC") {
    fake::dc_level = value;
  } else if (this->label_ == "RST") {
    trace::add(std::string("RST ") + (value ? "1" : "0"));
  }
}

bool GPIOPin::digital_read() {
  if (this->label_ != "BUSY") {
    return false;
  }
  const bool level = fake::next_busy_read();
  trace::add(std::string("BUSY? ") + (level ? "1" : "0"));
  return level;
}

uint32_t millis() { return fake::now_ms(); }

void delay(uint32_t ms) {
  if (ms > 0) {
    trace::add("DELAY " + std::to_string(ms));
  }
  fake::advance_ms(ms);
  fake::run_due_action();
}

void fake_log(char level, const char *tag, const char *format, ...) {
  static const bool enabled = [] {
    const char *value = std::getenv("E1001_HOST_LOG");
    return value != nullptr && std::strcmp(value, "1") == 0;
  }();
  if (!enabled) {
    return;
  }
  std::fprintf(stderr, "[%c][%s] ", level, tag);
  va_list args;
  va_start(args, format);
  std::vfprintf(stderr, format, args);
  va_end(args);
  std::fputc('\n', stderr);
}

namespace spi {

void SPIRecorder::enable() {
  this->pending_.clear();
  this->active_ = true;
}

void SPIRecorder::disable() {
  if (!this->active_) {
    return;
  }
  this->active_ = false;
  std::string line = fake::dc_level ? "D" : "C";
  if (this->pending_.size() <= 8) {
    for (uint8_t value : this->pending_) {
      line += " " + fake::hex_byte(value);
    }
  } else {
    line += " " + trace::hashed_bytes(this->pending_.data(), this->pending_.size());
  }
  trace::add(line);
  this->pending_.clear();
}

void SPIRecorder::write_byte(uint8_t data) { this->pending_.push_back(data); }

void SPIRecorder::write_array(const uint8_t *data, size_t length) {
  this->pending_.insert(this->pending_.end(), data, data + length);
}

}  // namespace spi

namespace wifi {

bool WiFiComponent::is_connected() { return fake::wifi_connected; }
int8_t WiFiComponent::wifi_rssi() { return static_cast<int8_t>(fake::wifi_rssi); }

namespace {
WiFiComponent fake_wifi;
}  // namespace

WiFiComponent *global_wifi_component = &fake_wifi;

}  // namespace wifi
}  // namespace esphome

extern "C" {

int __real_setenv(const char *name, const char *value, int overwrite);

time_t __wrap_time(time_t *out) {
  const time_t now = fake::epoch_base == 0 ? 0 : fake::epoch_base + static_cast<time_t>(fake::now_ms() / 1000U);
  if (out != nullptr) {
    *out = now;
  }
  return now;
}

int __wrap_setenv(const char *name, const char *value, int overwrite) {
  if (fake::block_tz_override && std::strcmp(name, "TZ") == 0) {
    return 0;
  }
  return __real_setenv(name, value, overwrite);
}

}  // extern "C"
