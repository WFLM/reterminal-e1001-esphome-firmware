// UC8179 e-paper driver for the 7.5" 800x480 panel of the reTerminal E1001.
//
// The 4-gray init sequence and the power-off/deep-sleep sequence follow
// Waveshare's EPD_7in5_V2 reference driver (e-Paper/RaspberryPi_JetsonNano/
// c/lib/e-Paper/EPD_7in5_V2.c, "Waveshare team"), used under its permission
// notice:
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documnetation files(the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to  whom the Software is
// furished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS OR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.

#include "panel.h"

#include "gray_lut.h"

#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace esphome {
namespace reterminal_e1001 {

static const char *const TAG = "reterminal_e1001";

void Panel::configure(PanelSpiDevice *spi, GPIOPin *dc, GPIOPin *reset, GPIOPin *busy) {
  this->spi_ = spi;
  this->dc_pin_ = dc;
  this->reset_pin_ = reset;
  this->busy_pin_ = busy;
}

Panel::PowerGuard::~PowerGuard() { this->panel_.shutdown_best_effort(); }

bool Panel::init_partial_bw_no_flash() {
  auto write_partial_lut = [this](uint8_t command, uint8_t transition) {
    this->command_(command);
    this->data_(transition);
    this->data_(0x14);
    this->data_(0x02);
    this->data_(0x00);
    this->data_(0x00);
    this->data_(0x01);
    for (uint8_t i = 6U; i < 42U; ++i) {
      this->data_(0x00);
    }
  };

  if (!this->init_register_lut_mode_(0x22, "partial power on")) {
    return false;
  }

  write_partial_lut(0x20, 0x00);
  write_partial_lut(0x21, 0x20);
  write_partial_lut(0x22, 0x80);
  write_partial_lut(0x23, 0x40);
  write_partial_lut(0x24, 0x00);

  return true;
}

bool Panel::init_register_lut_mode_(uint8_t cdi, const char *stage) {
  this->reset_();

  this->command_(0x00);
  this->data_(0x3F);

  this->command_(0x06);
  this->data_(0x17);
  this->data_(0x17);
  this->data_(0x28);
  this->data_(0x18);

  this->command_(0x50);
  this->data_(cdi);
  this->data_(0x07);

  this->command_(0x60);
  this->data_(0x22);

  this->command_(0x61);
  this->data_(0x03);
  this->data_(0x20);
  this->data_(0x01);
  this->data_(0xE0);

  this->command_(0x65);
  this->data_(0x00);
  this->data_(0x00);
  this->data_(0x00);
  this->data_(0x00);

  this->command_(0x04);
  this->powered_ = true;
  delay(100);
  if (!this->wait_until_idle_(stage)) {
    this->shutdown_best_effort();
    return false;
  }

  this->command_(0x52);
  this->data_(0x02);

  this->command_(0x30);
  this->data_(0x06);

  this->command_(0x01);
  this->data_(0x17);
  this->data_(0x07);
  this->data_(0x3F);
  this->data_(0x3F);
  this->data_(0x0D);

  this->command_(0x2A);
  this->data_(0x00);
  this->data_(0x00);

  this->command_(0x82);
  this->data_(0x1C);
  return true;
}

bool Panel::init_gray_window() {
  if (!this->init_register_lut_mode_(0x10, "gray window power on")) {
    return false;
  }
  for (uint8_t t = 0; t < 5U; ++t) {
    this->command_(static_cast<uint8_t>(0x20U + t));
    this->data_(GRAY_WINDOW_LUT[t], sizeof(GRAY_WINDOW_LUT[t]));
  }
  return true;
}

bool Panel::push_gray_window(const Frame &frame, const Rect &rect) {
  ESP_LOGD(TAG, "Gray window: %u,%u - %u,%u", rect.x0, rect.y0, rect.x1, rect.y1);
  this->window_(rect);
  this->send_plane_(frame, rect, GrayPlane::FIRST);
  this->send_plane_(frame, rect, GrayPlane::SECOND);
  return this->end_window_();
}

bool Panel::init_full_gray() {
  this->reset_();

  this->command_(0x00);
  this->data_(0x1F);

  this->command_(0x50);
  this->data_(0x10);
  this->data_(0x07);

  this->command_(0x04);
  this->powered_ = true;
  delay(100);
  if (!this->wait_until_idle_("4-gray power on")) {
    this->shutdown_best_effort();
    return false;
  }

  this->command_(0x06);
  this->data_(0x27);
  this->data_(0x27);
  this->data_(0x18);
  this->data_(0x17);

  this->command_(0xE0);
  this->data_(0x02);

  this->command_(0xE5);
  this->data_(0x5F);

  return true;
}

bool Panel::push_gray_frame(const Frame &frame) {
  const Rect panel{"panel", 0, 0, WIDTH - 1U, HEIGHT - 1U};
  this->send_plane_(frame, panel, GrayPlane::FIRST);
  this->send_plane_(frame, panel, GrayPlane::SECOND);
  return this->turn_on_display_();
}

bool Panel::push_partial_window(const Frame &frame, const Rect &rect) {
  ESP_LOGD(TAG, "Partial window %s: %u,%u - %u,%u", rect.id.c_str(), rect.x0, rect.y0, rect.x1, rect.y1);
  this->window_(rect);
  // With the black/white waveform only the new-data plane is sent: black = gray 0 and 1.
  this->send_plane_(frame, rect, GrayPlane::SECOND);
  return this->end_window_();
}

bool Panel::finalize_update() {
  if (!this->powered_) {
    return true;
  }

  this->command_(0x50);
  this->data_(0xF7);

  this->command_(0x02);
  const bool power_off_confirmed = this->wait_until_idle_("power off");

  this->command_(0x07);
  this->data_(0xA5);
  this->powered_ = false;
  return power_off_confirmed;
}

void Panel::shutdown_best_effort() {
  if (!this->powered_) {
    return;
  }

  ESP_LOGW(TAG, "Panel update failed; forcing power off and deep sleep");
  if (!this->finalize_update()) {
    ESP_LOGE(TAG, "Unable to confirm panel power off; deep sleep command was still sent");
  }
}

bool Panel::wait_until_idle_(const char *stage) {
  const uint32_t start = millis();
  while (this->busy_pin_->digital_read()) {
    if (millis() - start > 10000U) {
      ESP_LOGE(TAG, "Timed out while waiting for panel idle during %s", stage);
      return false;
    }
    App.feed_wdt();
    delay(10);
  }
  return true;
}

void Panel::reset_() {
  this->reset_pin_->digital_write(true);
  delay(20);
  this->reset_pin_->digital_write(false);
  delay(2);
  this->reset_pin_->digital_write(true);
  delay(20);
}

bool Panel::turn_on_display_() {
  this->command_(0x12);
  delay(100);
  return this->wait_until_idle_("display refresh");
}

// Command 0x10 (FIRST) or 0x13 (SECOND), then the plane's rows inside `rect`.
void Panel::send_plane_(const Frame &frame, const Rect &rect, GrayPlane plane) {
  this->command_(plane == GrayPlane::FIRST ? 0x10 : 0x13);
  for (uint32_t y = rect.y0; y <= rect.y1; ++y) {
    build_gray_plane_window_row(frame, static_cast<uint16_t>(y), rect.x0, rect.x1, plane, this->plane_row_);
    this->data_(this->plane_row_.data(), this->plane_row_.size());
    App.feed_wdt();
    if ((y & 0x0FU) == 0U) {
      delay(0);
    }
  }
}

// Refresh the window, then leave partial mode (0x92).
bool Panel::end_window_() {
  if (!this->turn_on_display_()) {
    return false;
  }
  this->command_(0x92);
  return true;
}

// Enter partial mode (0x91) and set the window (0x90): x and y ranges as
// big-endian 16-bit values, then 0x01 (scan inside the window only).
void Panel::window_(const Rect &rect) {
  this->command_(0x91);
  this->command_(0x90);
  this->data_(static_cast<uint8_t>(rect.x0 >> 8U));
  this->data_(static_cast<uint8_t>(rect.x0 & 0xFFU));
  this->data_(static_cast<uint8_t>(rect.x1 >> 8U));
  this->data_(static_cast<uint8_t>(rect.x1 & 0xFFU));
  this->data_(static_cast<uint8_t>(rect.y0 >> 8U));
  this->data_(static_cast<uint8_t>(rect.y0 & 0xFFU));
  this->data_(static_cast<uint8_t>(rect.y1 >> 8U));
  this->data_(static_cast<uint8_t>(rect.y1 & 0xFFU));
  this->data_(0x01);
}

void Panel::command_(uint8_t value) {
  this->dc_pin_->digital_write(false);
  this->spi_->enable();
  this->spi_->write_byte(value);
  this->spi_->disable();
}

void Panel::data_(uint8_t value) {
  this->dc_pin_->digital_write(true);
  this->spi_->enable();
  this->spi_->write_byte(value);
  this->spi_->disable();
}

void Panel::data_(const uint8_t *src, size_t len) {
  this->dc_pin_->digital_write(true);
  this->spi_->enable();
  this->spi_->write_array(src, len);
  this->spi_->disable();
}

}  // namespace reterminal_e1001
}  // namespace esphome
