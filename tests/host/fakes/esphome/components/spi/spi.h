#pragma once
// Host stand-in for ESPHome's SPI device. Every transaction (enable ...
// disable) becomes one trace line:
//   "C hh"                 DC low (command), one byte
//   "D hh" / "D hh hh ..." DC high (data), 1 to 8 bytes
//   "D n=<len> fnv=<hex>"  more than 8 bytes (FNV-1a-64 of the bytes)
#include <cstddef>
#include <cstdint>
#include <vector>

namespace esphome {
namespace spi {

enum SPIBitOrder { BIT_ORDER_LSB_FIRST, BIT_ORDER_MSB_FIRST };
enum SPIClockPolarity { CLOCK_POLARITY_LOW, CLOCK_POLARITY_HIGH };
enum SPIClockPhase { CLOCK_PHASE_LEADING, CLOCK_PHASE_TRAILING };
enum SPIDataRate : uint32_t {
  DATA_RATE_1MHZ = 1000000,
  DATA_RATE_2MHZ = 2000000,
  DATA_RATE_4MHZ = 4000000,
  DATA_RATE_8MHZ = 8000000,
};

class SPIRecorder {
 public:
  void spi_setup() {}
  void enable();
  void disable();
  void write_byte(uint8_t data);
  void write_array(const uint8_t *data, size_t length);

 protected:
  std::vector<uint8_t> pending_;
  bool active_{false};
};

template<SPIBitOrder BIT_ORDER, SPIClockPolarity CLOCK_POLARITY, SPIClockPhase CLOCK_PHASE, SPIDataRate DATA_RATE>
class SPIDevice : public SPIRecorder {};

}  // namespace spi
}  // namespace esphome
