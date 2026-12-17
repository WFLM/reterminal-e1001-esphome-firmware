#pragma once
// PNG bytes -> 800x480 2-bit frame, through pngle: alpha is composited over
// white, pixels are quantized with quantize_gray2, and rotation 180 flips both
// axes. The image must be exactly 800x480.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "frame.h"

namespace esphome {
namespace reterminal_e1001 {

constexpr size_t MAX_PNG_BODY_SIZE = 2U * 1024U * 1024U;
constexpr uint8_t PNG_SIGNATURE[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};

enum class PngStatus : uint8_t {
  OK,
  NOT_PNG,               // wrong signature
  DECODER_ALLOC_FAILED,  // pngle_new() failed; the caller logs the heap figures
  DECODE_ERROR,          // pngle reported an error
  STALLED,               // pngle_feed() consumed nothing
  SIZE_MISMATCH,         // not 800x480
  NO_HEADER,             // no IHDR before the data ended
};

// frame is cleared to white once the decoder exists, then filled.
PngStatus decode_png(const std::vector<uint8_t> &body, uint16_t rotation_deg, Frame &frame);

}  // namespace reterminal_e1001
}  // namespace esphome
