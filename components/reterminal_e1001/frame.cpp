#include "frame.h"

#include <algorithm>

namespace esphome {
namespace reterminal_e1001 {

void Frame::clear_white() { this->data_.assign(FRAME_ROW_BYTES * HEIGHT, 0xFF); }

uint8_t Frame::get(uint16_t x, uint16_t y) const {
  const size_t byte_index = static_cast<size_t>(y) * FRAME_ROW_BYTES + (x / 4U);
  const uint8_t shift = static_cast<uint8_t>(6U - ((x % 4U) * 2U));
  return static_cast<uint8_t>((this->data_[byte_index] >> shift) & 0x03U);
}

void Frame::set(uint16_t x, uint16_t y, uint8_t gray2) {
  const size_t byte_index = static_cast<size_t>(y) * FRAME_ROW_BYTES + (x / 4U);
  const uint8_t shift = static_cast<uint8_t>(6U - ((x % 4U) * 2U));
  this->data_[byte_index] =
      static_cast<uint8_t>((this->data_[byte_index] & ~(0x03U << shift)) | ((gray2 & 0x03U) << shift));
}

void Frame::fill_rect(const Rect &rect, uint8_t gray2) {
  for (uint16_t y = rect.y0; y <= rect.y1; ++y) {
    for (uint16_t x = rect.x0; x <= rect.x1; ++x) {
      this->set(x, y, gray2);
      if (x == 0xFFFFU) {
        break;
      }
    }
    if (y == 0xFFFFU) {
      break;
    }
  }
}

void Frame::rotate_180() {
  // Reversing all pixels = reversing the bytes and the 4 pixels in each byte.
  std::reverse(this->data_.begin(), this->data_.end());
  for (uint8_t &b : this->data_) {
    b = static_cast<uint8_t>((b << 6U) | ((b & 0x0CU) << 2U) | ((b >> 2U) & 0x0CU) | (b >> 6U));
  }
}

uint8_t quantize_gray2(uint8_t red, uint8_t green, uint8_t blue) {
  const uint16_t luma =
      static_cast<uint16_t>((77U * red) + (150U * green) + (29U * blue) + 128U) >> 8U;
  return static_cast<uint8_t>(std::min<uint16_t>(3U, (luma + 42U) / 85U));
}

void build_gray_plane_window_row(const Frame &frame, uint16_t y, uint16_t x0, uint16_t x1, GrayPlane plane,
                                 std::vector<uint8_t> &row) {
  row.assign((static_cast<size_t>(x1 - x0) + 8U) / 8U, 0x00);
  for (uint32_t x = x0; x <= x1; ++x) {
    const uint8_t gray2 = frame.get(static_cast<uint16_t>(x), y);
    const bool set = plane == GrayPlane::FIRST ? (gray2 == 0U || gray2 == 2U) : (gray2 == 0U || gray2 == 1U);
    if (set) {
      const uint32_t relative_x = x - x0;
      row[relative_x / 8U] |= static_cast<uint8_t>(0x80U >> (relative_x % 8U));
    }
  }
}

}  // namespace reterminal_e1001
}  // namespace esphome
