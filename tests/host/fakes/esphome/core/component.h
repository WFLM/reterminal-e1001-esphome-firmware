#pragma once
#include <cstdint>

namespace esphome {

namespace setup_priority {
constexpr float HARDWARE = 800.0f;
}  // namespace setup_priority

class Component {
 public:
  virtual ~Component() = default;
  virtual void setup() {}
  virtual void loop() {}
  virtual void dump_config() {}
  virtual void on_shutdown() {}
  virtual void on_safe_shutdown() {}
  virtual float get_setup_priority() const { return 0.0f; }
  bool is_failed() const { return this->failed_; }
  void mark_failed() { this->failed_ = true; }

 protected:
  bool failed_{false};
};

class PollingComponent : public Component {
 public:
  virtual void update() = 0;
  void set_update_interval(uint32_t update_interval) { this->update_interval_ = update_interval; }
  uint32_t get_update_interval() const { return this->update_interval_; }

 protected:
  uint32_t update_interval_{0};
};

}  // namespace esphome
