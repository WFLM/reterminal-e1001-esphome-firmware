#pragma once
// The only way hardware-free modules reach ESPHome: logging, watchdog, yield.
// Host builds (RETERMINAL_E1001_HOST_TEST) log to stderr when E1001_HOST_LOG=1.

#ifdef RETERMINAL_E1001_HOST_TEST

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace esphome {
namespace reterminal_e1001 {
namespace platform {

__attribute__((format(printf, 3, 4))) inline void host_log(char level, const char *tag, const char *format, ...) {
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

inline void feed_watchdog() {}
inline void yield_now() {}

}  // namespace platform
}  // namespace reterminal_e1001
}  // namespace esphome

#define E1001_LOGE(tag, ...) ::esphome::reterminal_e1001::platform::host_log('E', tag, __VA_ARGS__)
#define E1001_LOGW(tag, ...) ::esphome::reterminal_e1001::platform::host_log('W', tag, __VA_ARGS__)
#define E1001_LOGI(tag, ...) ::esphome::reterminal_e1001::platform::host_log('I', tag, __VA_ARGS__)
#define E1001_LOGD(tag, ...) ::esphome::reterminal_e1001::platform::host_log('D', tag, __VA_ARGS__)

#else

#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome {
namespace reterminal_e1001 {
namespace platform {

inline void feed_watchdog() { App.feed_wdt(); }
inline void yield_now() { delay(0); }

}  // namespace platform
}  // namespace reterminal_e1001
}  // namespace esphome

#define E1001_LOGE ESP_LOGE
#define E1001_LOGW ESP_LOGW
#define E1001_LOGI ESP_LOGI
#define E1001_LOGD ESP_LOGD

#endif
