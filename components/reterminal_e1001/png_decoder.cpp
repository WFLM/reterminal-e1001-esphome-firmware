#include "png_decoder.h"

#include <algorithm>
#include <cinttypes>
#include <iterator>

#include <pngle.h>

#include "platform.h"

namespace esphome {
namespace reterminal_e1001 {

namespace {

static const char *const TAG = "reterminal_e1001";

struct PngDecodeContext {
  uint16_t width{0};
  uint16_t height{0};
  uint16_t rotation_deg{0};
  Frame *frame{nullptr};
  bool failed{false};
  bool initialized{false};
  uint32_t pixels_written{0};
};

void pngle_init_callback(pngle_t *pngle, uint32_t width, uint32_t height) {
  auto *ctx = static_cast<PngDecodeContext *>(pngle_get_user_data(pngle));
  if (ctx == nullptr) {
    return;
  }

  ctx->initialized = true;
  if (width != ctx->width || height != ctx->height) {
    ctx->failed = true;
  }
}

void pngle_draw_callback(
    pngle_t *pngle,
    uint32_t x,
    uint32_t y,
    uint32_t w,
    uint32_t h,
    const uint8_t rgba[4]) {
  auto *ctx = static_cast<PngDecodeContext *>(pngle_get_user_data(pngle));
  if (ctx == nullptr || ctx->failed || ctx->frame == nullptr) {
    return;
  }

  const uint8_t alpha = rgba[3];
  const uint8_t red = static_cast<uint8_t>(((rgba[0] * alpha) + (255U * (255U - alpha)) + 127U) / 255U);
  const uint8_t green = static_cast<uint8_t>(((rgba[1] * alpha) + (255U * (255U - alpha)) + 127U) / 255U);
  const uint8_t blue = static_cast<uint8_t>(((rgba[2] * alpha) + (255U * (255U - alpha)) + 127U) / 255U);
  const uint8_t gray2 = quantize_gray2(red, green, blue);

  for (uint32_t dy = 0; dy < h; ++dy) {
    for (uint32_t dx = 0; dx < w; ++dx) {
      const uint16_t src_x = static_cast<uint16_t>(x + dx);
      const uint16_t src_y = static_cast<uint16_t>(y + dy);
      uint16_t target_x = src_x;
      uint16_t target_y = src_y;

      if (ctx->rotation_deg == 180U) {
        target_x = static_cast<uint16_t>(ctx->width - 1U - src_x);
        target_y = static_cast<uint16_t>(ctx->height - 1U - src_y);
      }

      ctx->frame->set(target_x, target_y, gray2);
      ctx->pixels_written++;
      if ((ctx->pixels_written & 0x03FFU) == 0U) {
        platform::feed_watchdog();
        platform::yield_now();
      }
    }
  }
}

}  // namespace

PngStatus decode_png(const std::vector<uint8_t> &body, uint16_t rotation_deg, Frame &frame) {
  if (body.size() < sizeof(PNG_SIGNATURE) ||
      !std::equal(std::begin(PNG_SIGNATURE), std::end(PNG_SIGNATURE), body.begin())) {
    E1001_LOGE(TAG, "Unexpected PNG signature");
    return PngStatus::NOT_PNG;
  }

  pngle_t *pngle = pngle_new();
  if (pngle == nullptr) {
    return PngStatus::DECODER_ALLOC_FAILED;
  }

  frame.clear_white();
  PngDecodeContext context{};
  context.width = WIDTH;
  context.height = HEIGHT;
  context.rotation_deg = rotation_deg;
  context.frame = &frame;

  pngle_set_user_data(pngle, &context);
  pngle_set_init_callback(pngle, pngle_init_callback);
  pngle_set_draw_callback(pngle, pngle_draw_callback);

  E1001_LOGD(TAG, "Feeding PNG decoder");
  size_t offset = 0;
  while (offset < body.size()) {
    const int consumed = pngle_feed(pngle, body.data() + offset, body.size() - offset);
    if (consumed < 0) {
      E1001_LOGE(TAG, "PNG decoder error: %s", pngle_error(pngle));
      pngle_destroy(pngle);
      return PngStatus::DECODE_ERROR;
    }
    if (consumed == 0) {
      E1001_LOGE(TAG, "PNG decoder requested more data before stream completion");
      pngle_destroy(pngle);
      return PngStatus::STALLED;
    }

    offset += static_cast<size_t>(consumed);
    platform::feed_watchdog();
    if ((offset & 0x0FFFU) == 0U) {
      platform::yield_now();
    }
  }

  pngle_destroy(pngle);

  if (context.failed) {
    E1001_LOGE(TAG, "PNG dimensions do not match configured display %ux%u", WIDTH, HEIGHT);
    return PngStatus::SIZE_MISMATCH;
  }
  if (!context.initialized) {
    E1001_LOGE(TAG, "PNG decoder did not emit IHDR");
    return PngStatus::NO_HEADER;
  }
  E1001_LOGD(TAG, "PNG decoder finished, pixels=%" PRIu32, context.pixels_written);
  return PngStatus::OK;
}

}  // namespace reterminal_e1001
}  // namespace esphome
