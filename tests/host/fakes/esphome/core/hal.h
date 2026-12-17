#pragma once
// Host stand-in for ESPHome's GPIO and timing API. Pins are identified by a
// label: "RST" writes and "BUSY" reads are traced; "DC" sets the level the
// fake SPI device reads.
#include <cstdint>
#include <string>

namespace esphome {

class GPIOPin {
 public:
  explicit GPIOPin(const char *label) : label_(label) {}
  virtual ~GPIOPin() = default;
  virtual void setup() {}
  virtual void digital_write(bool value);
  virtual bool digital_read();
  virtual std::string dump_summary() const { return this->label_; }

 protected:
  std::string label_;
};

uint32_t millis();
void delay(uint32_t ms);

}  // namespace esphome
