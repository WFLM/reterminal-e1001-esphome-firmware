#pragma once
// UC8179 panel driver: reset, busy wait, full 4-gray refresh, no-flash
// black/white partial refresh of windows, and power off + deep sleep.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "esphome/components/spi/spi.h"
#include "esphome/core/hal.h"
#include "frame.h"

namespace esphome {
namespace reterminal_e1001 {

using PanelSpiDevice = spi::SPIDevice<spi::BIT_ORDER_MSB_FIRST, spi::CLOCK_POLARITY_LOW, spi::CLOCK_PHASE_LEADING,
                                      spi::DATA_RATE_4MHZ>;

class Panel {
 public:
  void configure(PanelSpiDevice *spi, GPIOPin *dc, GPIOPin *reset, GPIOPin *busy);

  // Full 4-gray update: init_full_gray(), push_gray_frame(), finalize_update().
  bool init_full_gray();
  bool push_gray_frame(const Frame &frame);
  // Partial black/white update: init_partial_bw_no_flash(), push_partial_window()
  // per window, finalize_update().
  bool init_partial_bw_no_flash();
  bool push_partial_window(const Frame &frame, const Rect &rect);
  // Partial 4-gray update with our own LUT (gray_lut.h): init_gray_window(),
  // push_gray_window() per window, finalize_update(). Pixels outside the
  // windows are not driven, and VCOM stays at DC, so the rest keeps its look.
  bool init_gray_window();
  bool push_gray_window(const Frame &frame, const Rect &rect);
  // Power off and deep sleep. False if the power off could not be confirmed.
  bool finalize_update();
  // After a failed update: finalize if the panel is still powered.
  void shutdown_best_effort();

  // Calls shutdown_best_effort() when it goes out of scope.
  class PowerGuard {
   public:
    explicit PowerGuard(Panel &panel) : panel_(panel) {}
    PowerGuard(const PowerGuard &) = delete;
    PowerGuard &operator=(const PowerGuard &) = delete;
    ~PowerGuard();

   private:
    Panel &panel_;
  };

 private:
  bool wait_until_idle_(const char *stage);
  void reset_();
  bool turn_on_display_();
  // Reset, power on, and the register settings shared by both register-LUT
  // modes; `cdi` is the first data byte of command 0x50.
  bool init_register_lut_mode_(uint8_t cdi, const char *stage);
  void window_(const Rect &rect);
  void send_plane_(const Frame &frame, const Rect &rect, GrayPlane plane);
  bool end_window_();
  void command_(uint8_t value);
  void data_(uint8_t value);
  void data_(const uint8_t *src, size_t len);

  PanelSpiDevice *spi_{nullptr};
  GPIOPin *dc_pin_{nullptr};
  GPIOPin *reset_pin_{nullptr};
  GPIOPin *busy_pin_{nullptr};
  std::vector<uint8_t> plane_row_;
  bool powered_{false};
};

}  // namespace reterminal_e1001
}  // namespace esphome
