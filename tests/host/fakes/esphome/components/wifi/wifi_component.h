#pragma once
#include <cstdint>

namespace esphome {
namespace wifi {

class WiFiComponent {
 public:
  bool is_connected();
  int8_t wifi_rssi();
};

extern WiFiComponent *global_wifi_component;

}  // namespace wifi
}  // namespace esphome
