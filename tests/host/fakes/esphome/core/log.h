#pragma once
// Host stand-in for ESPHome logging: printf-checked, printed to stderr only
// when E1001_HOST_LOG=1.
#include <cinttypes>

namespace esphome {
void fake_log(char level, const char *tag, const char *format, ...) __attribute__((format(printf, 3, 4)));
}  // namespace esphome

#define ESP_LOGE(tag, ...) ::esphome::fake_log('E', tag, __VA_ARGS__)
#define ESP_LOGW(tag, ...) ::esphome::fake_log('W', tag, __VA_ARGS__)
#define ESP_LOGI(tag, ...) ::esphome::fake_log('I', tag, __VA_ARGS__)
#define ESP_LOGD(tag, ...) ::esphome::fake_log('D', tag, __VA_ARGS__)
#define ESP_LOGV(tag, ...) ::esphome::fake_log('V', tag, __VA_ARGS__)
#define ESP_LOGCONFIG(tag, ...) ::esphome::fake_log('C', tag, __VA_ARGS__)
#define LOG_PIN(prefix, pin)                                              \
  if ((pin) != nullptr) {                                                 \
    ESP_LOGCONFIG(TAG, prefix "%s", (pin)->dump_summary().c_str());       \
  }
#define LOG_UPDATE_INTERVAL(component) \
  ESP_LOGCONFIG(TAG, "  Update Interval: %" PRIu32 " ms", (component)->get_update_interval())
#define YESNO(b) ((b) ? "YES" : "NO")
