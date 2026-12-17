#include "dirty_regions.h"

#include <algorithm>

#include "platform.h"

namespace esphome {
namespace reterminal_e1001 {

namespace {
static const char *const TAG = "reterminal_e1001";
}  // namespace

void TileMask::set_rect(const Rect &rect, bool value) {
  const uint16_t tx1 = std::min<uint16_t>(TILES_X - 1U, rect.x1 / TILE_SIZE);
  const uint16_t ty1 = std::min<uint16_t>(TILES_Y - 1U, rect.y1 / TILE_SIZE);
  for (uint16_t ty = rect.y0 / TILE_SIZE; ty <= ty1; ++ty) {
    for (uint16_t tx = rect.x0 / TILE_SIZE; tx <= tx1; ++tx) {
      this->tiles_[index(tx, ty)] = value;
    }
  }
}

void apply_tile_mask(Frame &frame, const TileMask &mask) {
  if (frame.empty()) {
    return;
  }
  for (uint16_t ty = 0; ty < TILES_Y; ++ty) {
    for (uint16_t tx = 0; tx < TILES_X; ++tx) {
      if (!mask.test(tx, ty)) {
        continue;
      }
      for (uint16_t y = ty * TILE_SIZE; y < (ty + 1U) * TILE_SIZE; ++y) {
        for (uint16_t x = tx * TILE_SIZE; x < (tx + 1U) * TILE_SIZE; ++x) {
          if (frame.get(x, y) != 3U) {
            frame.set(x, y, 0U);
          }
        }
      }
    }
  }
}

namespace {

// More separate groups than this make the update a full refresh before the
// (quadratic) merge runs; real pages change in a few spots per update.
constexpr size_t MAX_GROUPS = 256;

struct Box {
  uint16_t tx0;
  uint16_t ty0;
  uint16_t tx1;
  uint16_t ty1;
  bool image;  // holds a changed group that looks like an image
};

bool is_gray(uint8_t gray2) { return gray2 == 1U || gray2 == 2U; }

bool close_enough(const Box &a, const Box &b) {
  return a.tx0 <= b.tx1 + 2U && b.tx0 <= a.tx1 + 2U && a.ty0 <= b.ty1 + 2U && b.ty0 <= a.ty1 + 2U;
}

// The byte as a set mask tile shows it: white pixels stay, the others are black.
uint8_t keep_white(uint8_t byte) {
  const uint8_t white = static_cast<uint8_t>(byte & (byte >> 1U) & 0x55U);
  return static_cast<uint8_t>(white | (white << 1U));
}

// 1 for each tile with at least one changed pixel; `count` gets their number.
std::vector<uint8_t> changed_tiles(const Frame &previous, const Frame &current, const TileMask &mask, size_t &count) {
  std::vector<uint8_t> changed(static_cast<size_t>(TILES_X) * TILES_Y, 0);
  count = 0;
  const auto &old_bytes = previous.bytes();
  const auto &new_bytes = current.bytes();
  for (uint16_t y = 0; y < HEIGHT; ++y) {
    const uint16_t ty = y / TILE_SIZE;
    const size_t row = static_cast<size_t>(y) * FRAME_ROW_BYTES;
    for (size_t b = 0; b < FRAME_ROW_BYTES; ++b) {
      const uint16_t tx = static_cast<uint16_t>(b * 4U / TILE_SIZE);
      uint8_t &tile = changed[static_cast<size_t>(ty) * TILES_X + tx];
      const uint8_t shown = mask.test(tx, ty) ? keep_white(new_bytes[row + b]) : new_bytes[row + b];
      if (tile == 0U && old_bytes[row + b] != shown) {
        tile = 1U;
        ++count;
      }
    }
    platform::feed_watchdog();
    if ((y & 0x0FU) == 0U) {
      platform::yield_now();
    }
  }
  return changed;
}

// Gray counts over some pixels. The content share counts the non-white pixels
// of `previous`, and those of `current` outside set mask tiles; the gray area
// is the larger of the old and the new gray pixel counts.
struct GrayCount {
  uint32_t ink{0};
  uint32_t gray_ink{0};
  uint32_t old_gray{0};
  uint32_t new_gray{0};
  uint32_t area{0};

  void add(const Frame &previous, const Frame &current, const TileMask &mask, const Rect &rect) {
    for (uint16_t y = rect.y0; y <= rect.y1; ++y) {
      for (uint16_t x = rect.x0; x <= rect.x1; ++x) {
        const uint8_t old_pixel = previous.get(x, y);
        const uint8_t new_pixel = current.get(x, y);
        this->ink += (old_pixel != 3U ? 1U : 0U) + (new_pixel != 3U && !mask.test_pixel(x, y) ? 1U : 0U);
        this->gray_ink += (is_gray(old_pixel) ? 1U : 0U) + (is_gray(new_pixel) && !mask.test_pixel(x, y) ? 1U : 0U);
        this->old_gray += is_gray(old_pixel) ? 1U : 0U;
        this->new_gray += is_gray(new_pixel) ? 1U : 0U;
        ++this->area;
      }
    }
  }
  uint8_t content_percent() const { return static_cast<uint8_t>(this->ink == 0U ? 0U : this->gray_ink * 100U / this->ink); }
  uint8_t area_percent() const {
    return static_cast<uint8_t>(this->area == 0U ? 0U : std::max(this->old_gray, this->new_gray) * 100U / this->area);
  }
  bool image(uint8_t image_gray_limit) const {
    return this->content_percent() >= image_gray_limit || this->area_percent() >= IMAGE_GRAY_AREA_PERCENT;
  }
};

Rect tile_rect(uint16_t tx0, uint16_t ty0, uint16_t tx1, uint16_t ty1) {
  return Rect{"window", static_cast<uint16_t>(tx0 * TILE_SIZE), static_cast<uint16_t>(ty0 * TILE_SIZE),
              static_cast<uint16_t>(tx1 * TILE_SIZE + TILE_SIZE - 1U), static_cast<uint16_t>(ty1 * TILE_SIZE + TILE_SIZE - 1U)};
}

// Boxes of the 8-connected groups of changed tiles; false if there are too many.
// Each group is classified on its own changed tiles, so that a changed icon
// keeps its kind when it is merged with a changed value next to it.
bool group_tiles(const Frame &previous, const Frame &current, const TileMask &mask, uint8_t image_gray_limit,
                 std::vector<uint8_t> &changed, std::vector<Box> &boxes) {
  std::vector<size_t> stack;
  for (size_t start = 0; start < changed.size(); ++start) {
    if (changed[start] != 1U) {
      continue;
    }
    if (boxes.size() == MAX_GROUPS) {
      return false;
    }
    Box box{static_cast<uint16_t>(start % TILES_X), static_cast<uint16_t>(start / TILES_X),
            static_cast<uint16_t>(start % TILES_X), static_cast<uint16_t>(start / TILES_X), false};
    GrayCount count;
    changed[start] = 2U;  // visited
    stack.assign(1, start);
    while (!stack.empty()) {
      const size_t index = stack.back();
      stack.pop_back();
      const int tx = static_cast<int>(index % TILES_X);
      const int ty = static_cast<int>(index / TILES_X);
      box.tx0 = std::min<uint16_t>(box.tx0, static_cast<uint16_t>(tx));
      box.ty0 = std::min<uint16_t>(box.ty0, static_cast<uint16_t>(ty));
      box.tx1 = std::max<uint16_t>(box.tx1, static_cast<uint16_t>(tx));
      box.ty1 = std::max<uint16_t>(box.ty1, static_cast<uint16_t>(ty));
      count.add(previous, current, mask,
                tile_rect(static_cast<uint16_t>(tx), static_cast<uint16_t>(ty), static_cast<uint16_t>(tx),
                          static_cast<uint16_t>(ty)));
      for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
          const int nx = tx + dx;
          const int ny = ty + dy;
          if (nx < 0 || ny < 0 || nx >= TILES_X || ny >= TILES_Y) {
            continue;
          }
          const size_t next = static_cast<size_t>(ny) * TILES_X + static_cast<size_t>(nx);
          if (changed[next] == 1U) {
            changed[next] = 2U;
            stack.push_back(next);
          }
        }
      }
    }
    box.image = count.image(image_gray_limit);
    boxes.push_back(box);
  }
  return true;
}

void merge_close_boxes(std::vector<Box> &boxes) {
  bool merged = true;
  while (merged) {
    merged = false;
    for (size_t a = 0; a < boxes.size() && !merged; ++a) {
      for (size_t b = a + 1; b < boxes.size() && !merged; ++b) {
        if (!close_enough(boxes[a], boxes[b])) {
          continue;
        }
        boxes[a].tx0 = std::min(boxes[a].tx0, boxes[b].tx0);
        boxes[a].ty0 = std::min(boxes[a].ty0, boxes[b].ty0);
        boxes[a].tx1 = std::max(boxes[a].tx1, boxes[b].tx1);
        boxes[a].ty1 = std::max(boxes[a].ty1, boxes[b].ty1);
        boxes[a].image = boxes[a].image || boxes[b].image;
        boxes.erase(boxes.begin() + static_cast<std::ptrdiff_t>(b));
        merged = true;
      }
    }
  }
}

}  // namespace

bool find_windows(const Frame &previous, const Frame &current, const TileMask &mask, uint8_t image_gray_limit,
                  std::vector<Window> &windows) {
  windows.clear();
  if (previous.empty() || previous.bytes().size() != current.bytes().size()) {
    return false;
  }

  size_t changed_count = 0;
  std::vector<uint8_t> changed = changed_tiles(previous, current, mask, changed_count);
  // Windows cover at least their changed tiles: too many of them cannot fit the area limit.
  if (changed_count * TILE_SIZE * TILE_SIZE > MAX_WINDOW_AREA_PX) {
    E1001_LOGI(TAG, "Full refresh: %u changed tiles", static_cast<unsigned>(changed_count));
    return false;
  }
  std::vector<Box> boxes;
  if (!group_tiles(previous, current, mask, image_gray_limit, changed, boxes)) {
    E1001_LOGI(TAG, "Full refresh: more than %u separate changes", static_cast<unsigned>(MAX_GROUPS));
    return false;
  }
  merge_close_boxes(boxes);
  std::sort(boxes.begin(), boxes.end(),
            [](const Box &a, const Box &b) { return a.ty0 != b.ty0 ? a.ty0 < b.ty0 : a.tx0 < b.tx0; });

  if (boxes.size() > MAX_WINDOWS) {
    E1001_LOGI(TAG, "Full refresh: %u windows (limit %u)", static_cast<unsigned>(boxes.size()),
               static_cast<unsigned>(MAX_WINDOWS));
    return false;
  }
  uint32_t area = 0;
  for (const Box &box : boxes) {
    area += static_cast<uint32_t>(box.tx1 - box.tx0 + 1U) * (box.ty1 - box.ty0 + 1U) * TILE_SIZE * TILE_SIZE;
  }
  if (area > MAX_WINDOW_AREA_PX) {
    E1001_LOGI(TAG, "Full refresh: windows cover %u px (limit %u)", static_cast<unsigned>(area),
               static_cast<unsigned>(MAX_WINDOW_AREA_PX));
    return false;
  }

  size_t images = 0;
  for (const Box &box : boxes) {
    Window window;
    window.rect = tile_rect(box.tx0, box.ty0, box.tx1, box.ty1);
    GrayCount count;
    count.add(previous, current, mask, window.rect);
    window.gray_percent = count.content_percent();
    window.gray_area_percent = count.area_percent();
    window.kind = box.image || count.image(image_gray_limit) ? WindowKind::IMAGE : WindowKind::VALUE;
    images += window.kind == WindowKind::IMAGE ? 1U : 0U;
    E1001_LOGD(TAG, "Window %u,%u - %u,%u: %s, content %u%% gray, area %u%% gray", window.rect.x0, window.rect.y0,
               window.rect.x1, window.rect.y1, window.kind == WindowKind::IMAGE ? "image" : "value",
               static_cast<unsigned>(window.gray_percent), static_cast<unsigned>(window.gray_area_percent));
    windows.push_back(window);
  }
  if (images > MAX_IMAGE_WINDOWS) {
    E1001_LOGI(TAG, "Full refresh: %u image windows (limit %u)", static_cast<unsigned>(images),
               static_cast<unsigned>(MAX_IMAGE_WINDOWS));
    windows.clear();
    return false;
  }
  return true;
}

bool full_refresh_due(const RefreshPolicy &policy, const RefreshHistory &history, uint32_t now) {
  if (!history.has_completed_update) {
    return true;
  }

  if (policy.full_refresh_every <= 1U) {
    return true;
  }

  if (history.partial_updates_since_full + 1U >= policy.full_refresh_every) {
    return true;
  }

  if (policy.full_refresh_interval_ms > 0U &&
      static_cast<uint32_t>(now - history.last_full_refresh_ms) >= policy.full_refresh_interval_ms) {
    return true;
  }

  return false;
}

}  // namespace reterminal_e1001
}  // namespace esphome
