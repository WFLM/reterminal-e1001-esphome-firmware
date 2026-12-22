#pragma once
// The 800x480 frame: 2-bit gray pixels packed 4 per byte (0 = black,
// 3 = white), stored in PSRAM on the device, and the pixel conversions the
// panel needs (quantization, black/white and gray planes).

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>

#ifndef RETERMINAL_E1001_HOST_TEST
#include <esp_heap_caps.h>
#endif

namespace esphome {
namespace reterminal_e1001 {

constexpr uint16_t WIDTH = 800;
constexpr uint16_t HEIGHT = 480;
constexpr size_t FRAME_ROW_BYTES = 200;  // 800 pixels, 4 per byte

template<typename T> class PsramAllocator {
 public:
  using value_type = T;

  PsramAllocator() noexcept = default;

  template<typename U> PsramAllocator(const PsramAllocator<U> &) noexcept {}

  T *allocate(std::size_t count) {
    if (count > std::numeric_limits<std::size_t>::max() / sizeof(T)) {
      std::abort();
    }

#ifdef RETERMINAL_E1001_HOST_TEST
    void *ptr = std::malloc(count * sizeof(T));
#else
    void *ptr = heap_caps_malloc(count * sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (ptr == nullptr) {
      ptr = heap_caps_malloc(count * sizeof(T), MALLOC_CAP_8BIT);
    }
#endif
    if (ptr == nullptr) {
      std::abort();
    }
    return static_cast<T *>(ptr);
  }

#ifdef RETERMINAL_E1001_HOST_TEST
  void deallocate(T *ptr, std::size_t) noexcept { std::free(ptr); }
#else
  void deallocate(T *ptr, std::size_t) noexcept { heap_caps_free(ptr); }
#endif
};

template<typename T, typename U> bool operator==(const PsramAllocator<T> &, const PsramAllocator<U> &) {
  return true;
}

template<typename T, typename U> bool operator!=(const PsramAllocator<T> &, const PsramAllocator<U> &) {
  return false;
}

using PsramByteVector = std::vector<uint8_t, PsramAllocator<uint8_t>>;

// Inclusive pixel rectangle, in panel-frame coordinates.
struct Rect {
  std::string id;
  uint16_t x0{0};
  uint16_t y0{0};
  uint16_t x1{0};
  uint16_t y1{0};

};

class Frame {
 public:
  // Allocate (if needed) and fill with white.
  void clear_white();
  bool empty() const { return this->data_.empty(); }
  uint8_t get(uint16_t x, uint16_t y) const;
  void set(uint16_t x, uint16_t y, uint8_t gray2);
  void fill_rect(const Rect &rect, uint8_t gray2);
  // Turn the whole picture upside down in place.
  void rotate_180();
  const PsramByteVector &bytes() const { return this->data_; }

 private:
  PsramByteVector data_;
};

// 8-bit RGB to 2-bit gray (0 = black .. 3 = white).
uint8_t quantize_gray2(uint8_t red, uint8_t green, uint8_t blue);

enum class GrayPlane : uint8_t {
  FIRST,   // command 0x10: bit set for gray 0 or 2
  SECOND,  // command 0x13: bit set for gray 0 or 1
};
// One row x0..x1 of a 4-gray plane, 1 bit per pixel, MSB first, padding bits 0.
void build_gray_plane_window_row(const Frame &frame, uint16_t y, uint16_t x0, uint16_t x1, GrayPlane plane,
                                 std::vector<uint8_t> &row);

}  // namespace reterminal_e1001
}  // namespace esphome
