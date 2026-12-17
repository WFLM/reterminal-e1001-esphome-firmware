#pragma once
// Which parts of the panel changed since the last frame (automatic windows),
// and whether the next update must be a full 4-gray refresh.

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "frame.h"

namespace esphome {
namespace reterminal_e1001 {

// ---- Automatic windows ----
//
// The panel is a grid of 8x8-pixel tiles. Changed tiles that touch (also
// diagonally) form a group; groups whose boxes have at most one free tile
// between them merge. Each box is a window. A window whose content is mostly
// gray looks like an image; the others hold values (text, digits).

constexpr uint16_t TILE_SIZE = 8;
constexpr uint16_t TILES_X = WIDTH / TILE_SIZE;   // 100
constexpr uint16_t TILES_Y = HEIGHT / TILE_SIZE;  // 60

// Tiles shown in black/white since the last full refresh.
class TileMask {
 public:
  void clear() { this->tiles_.reset(); }
  bool test(uint16_t tile_x, uint16_t tile_y) const { return this->tiles_[index(tile_x, tile_y)]; }
  bool test_pixel(uint16_t x, uint16_t y) const { return this->test(x / TILE_SIZE, y / TILE_SIZE); }
  // Sets or clears every tile the rectangle touches.
  void set_rect(const Rect &rect, bool value);

 private:
  static size_t index(uint16_t tile_x, uint16_t tile_y) { return static_cast<size_t>(tile_y) * TILES_X + tile_x; }
  std::bitset<static_cast<size_t>(TILES_X) * TILES_Y> tiles_;
};

// Gray 0, 1 and 2 become black inside set tiles; white stays.
void apply_tile_mask(Frame &frame, const TileMask &mask);

enum class WindowKind : uint8_t { VALUE, IMAGE };

struct Window {
  Rect rect;              // tile-aligned, id "window"
  WindowKind kind;
  uint8_t gray_percent;       // share of gray among the window's non-white pixels, 0..100
  uint8_t gray_area_percent;  // share of the window area that is gray, old or new frame (the larger)
};

// Limits of a partial update; beyond them the update is a full refresh.
constexpr size_t MAX_WINDOWS = 16;
constexpr uint32_t MAX_WINDOW_AREA_PX = static_cast<uint32_t>(WIDTH) * HEIGHT / 3U;
constexpr size_t MAX_IMAGE_WINDOWS = 4;  // a gray window costs about 3 s

// A window is an image when its content share reaches `image_gray_limit`, or
// when gray covers at least this much of its area (a gray card or background:
// turning it black would hide what is on it).
constexpr uint8_t IMAGE_GRAY_AREA_PERCENT = 50;

// Finds the windows to refresh. Inside set mask tiles a non-white pixel of
// `current` counts as black, because that is how those tiles are shown. The
// content share counts the non-white pixels of `previous`, and those of
// `current` outside set tiles. Returns false when the update must be a full
// refresh (frames of different size, or a limit exceeded); `windows` is then
// empty. True with no windows means nothing changed. Windows are sorted by
// y0, then x0.
bool find_windows(const Frame &previous, const Frame &current, const TileMask &mask, uint8_t image_gray_limit,
                  std::vector<Window> &windows);

struct RefreshPolicy {
  uint32_t full_refresh_every{10};
  uint32_t full_refresh_interval_ms{3600000};
};

struct RefreshHistory {
  bool has_completed_update{false};
  uint32_t partial_updates_since_full{0};
  uint32_t last_full_refresh_ms{0};
};

// True when the update count or the elapsed time (millis wrap-safe) calls for a full refresh.
bool full_refresh_due(const RefreshPolicy &policy, const RefreshHistory &history, uint32_t now);

}  // namespace reterminal_e1001
}  // namespace esphome
