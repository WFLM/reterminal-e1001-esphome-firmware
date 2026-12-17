#include <vector>

#include "check.h"
#include "dirty_regions.h"

using namespace esphome::reterminal_e1001;

TEST_CASE(full_refresh_due_rules) {
  const RefreshPolicy every10{10, 3600000};
  CHECK(full_refresh_due(every10, RefreshHistory{false, 0, 0}, 0));
  CHECK(full_refresh_due(RefreshPolicy{1, 3600000}, RefreshHistory{true, 0, 0}, 0));
  CHECK(!full_refresh_due(every10, RefreshHistory{true, 8, 0}, 0));
  CHECK(full_refresh_due(every10, RefreshHistory{true, 9, 0}, 0));
  CHECK(!full_refresh_due(every10, RefreshHistory{true, 0, 1000}, 1000 + 3599999));
  CHECK(full_refresh_due(every10, RefreshHistory{true, 0, 1000}, 1000 + 3600000));
  CHECK(!full_refresh_due(RefreshPolicy{10, 0}, RefreshHistory{true, 0, 0}, 0xFFFFFFFFU));
}

TEST_CASE(full_refresh_interval_survives_millis_wrap) {
  const RefreshHistory history{true, 0, 0xFFFFFF00U};
  CHECK(full_refresh_due(RefreshPolicy{10, 512}, history, 0x100U));
  CHECK(!full_refresh_due(RefreshPolicy{10, 513}, history, 0x100U));
}

// ---- Automatic windows ----

namespace {

struct Auto {
  Frame previous;
  Frame current;
  TileMask mask;
  uint8_t image_gray_limit{75};
  std::vector<Window> windows;

  Auto() {
    this->previous.clear_white();
    this->current.clear_white();
  }
  bool find() { return find_windows(this->previous, this->current, this->mask, this->image_gray_limit, this->windows); }
};

void block(Frame &f, uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, uint8_t gray) {
  f.fill_rect(Rect{"b", x0, y0, x1, y1}, gray);
}

// A 24x32 "digit": a black core with a 1-px light gray and a 1-px dark gray
// ring, like anti-aliased text (208 of 768 pixels gray: 27 %).
void digit(Frame &f, uint16_t x, uint16_t y) {
  block(f, x, y, x + 23, y + 31, 2);
  block(f, x + 1, y + 1, x + 22, y + 30, 1);
  block(f, x + 2, y + 2, x + 21, y + 29, 0);
}

void tile_pixel(Frame &f, uint16_t tx, uint16_t ty, uint8_t gray) {
  f.set(static_cast<uint16_t>(tx * 8), static_cast<uint16_t>(ty * 8), gray);
}

bool is_rect(const Rect &r, uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1) {
  return r.x0 == x0 && r.y0 == y0 && r.x1 == x1 && r.y1 == y1;
}

}  // namespace

TEST_CASE(tile_mask_set_and_clear) {
  TileMask mask;
  CHECK(!mask.test(1, 1));
  mask.set_rect(Rect{"m", 8, 8, 23, 15}, true);
  CHECK(mask.test(1, 1));
  CHECK(mask.test(2, 1));
  CHECK(!mask.test(3, 1));
  CHECK(!mask.test(1, 2));
  CHECK(mask.test_pixel(15, 15));
  CHECK(!mask.test_pixel(24, 15));
  mask.set_rect(Rect{"m", 8, 8, 15, 15}, false);
  CHECK(!mask.test(1, 1));
  CHECK(mask.test(2, 1));
  mask.clear();
  CHECK(!mask.test(2, 1));
}

TEST_CASE(apply_tile_mask_only_in_set_tiles) {
  Frame f;
  f.clear_white();
  f.set(10, 10, 1);
  f.set(11, 10, 2);
  f.set(12, 10, 3);
  f.set(40, 10, 1);
  TileMask mask;
  mask.set_rect(Rect{"m", 8, 8, 15, 15}, true);
  apply_tile_mask(f, mask);
  CHECK_EQ(f.get(10, 10), 0);
  CHECK_EQ(f.get(11, 10), 0);
  CHECK_EQ(f.get(12, 10), 3);
  CHECK_EQ(f.get(40, 10), 1);
}

TEST_CASE(identical_frames_give_no_windows) {
  Auto a;
  block(a.previous, 300, 100, 363, 163, 1);
  block(a.current, 300, 100, 363, 163, 1);
  CHECK(a.find());
  CHECK(a.windows.empty());
}

TEST_CASE(size_mismatch_needs_full) {
  Auto a;
  a.previous = Frame();
  a.current.set(10, 10, 0);
  CHECK(!a.find());
  CHECK(a.windows.empty());
}

TEST_CASE(moved_black_block_gives_value_windows) {
  // The block moves by 8 px: only its two edge tiles change, and two unchanged
  // tiles lie between them, so they stay two windows.
  Auto a;
  block(a.previous, 104, 48, 127, 63, 0);
  block(a.current, 112, 48, 135, 63, 0);
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{2});
  CHECK(is_rect(a.windows[0].rect, 104, 48, 111, 63));
  CHECK(is_rect(a.windows[1].rect, 128, 48, 135, 63));
  CHECK(a.windows[0].kind == WindowKind::VALUE);
  CHECK_EQ(a.windows[0].gray_percent, 0);
}

TEST_CASE(diagonal_tiles_form_one_group) {
  Auto a;
  tile_pixel(a.current, 10, 10, 0);
  tile_pixel(a.current, 11, 11, 0);
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{1});
  CHECK(is_rect(a.windows[0].rect, 80, 80, 95, 95));
}

TEST_CASE(one_free_tile_between_merges) {
  Auto a;
  tile_pixel(a.current, 10, 10, 0);
  tile_pixel(a.current, 12, 10, 0);
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{1});
  CHECK(is_rect(a.windows[0].rect, 80, 80, 103, 87));
}

TEST_CASE(two_free_tiles_between_stay_apart) {
  Auto a;
  tile_pixel(a.current, 10, 10, 0);
  tile_pixel(a.current, 13, 10, 0);
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{2});
  CHECK_EQ(a.windows[0].rect.x0, 80);
  CHECK_EQ(a.windows[1].rect.x0, 104);
}

TEST_CASE(windows_sorted_by_y_then_x) {
  Auto a;
  tile_pixel(a.current, 10, 40, 0);
  tile_pixel(a.current, 50, 20, 0);
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{2});
  CHECK(is_rect(a.windows[0].rect, 400, 160, 407, 167));
  CHECK(is_rect(a.windows[1].rect, 80, 320, 87, 327));
}

TEST_CASE(digit_shape_is_a_value) {
  Auto a;
  digit(a.current, 600, 100);
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{1});
  CHECK(is_rect(a.windows[0].rect, 600, 96, 623, 135));
  CHECK(a.windows[0].kind == WindowKind::VALUE);
  CHECK_EQ(a.windows[0].gray_percent, 27);
}

TEST_CASE(shaded_icon_is_an_image) {
  Auto a;
  block(a.previous, 464, 216, 479, 231, 1);
  block(a.current, 464, 216, 479, 231, 2);
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{1});
  CHECK(is_rect(a.windows[0].rect, 464, 216, 479, 231));
  CHECK(a.windows[0].kind == WindowKind::IMAGE);
  CHECK_EQ(a.windows[0].gray_percent, 100);
}

TEST_CASE(image_limit_is_inclusive) {
  Auto a;
  a.current.set(160, 160, 1);
  a.current.set(161, 160, 2);
  a.current.set(162, 160, 1);
  a.current.set(163, 160, 0);
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{1});
  CHECK_EQ(a.windows[0].gray_percent, 75);
  CHECK(a.windows[0].kind == WindowKind::IMAGE);
  a.image_gray_limit = 76;
  CHECK(a.find());
  CHECK(a.windows[0].kind == WindowKind::VALUE);
}

TEST_CASE(masked_gray_compares_as_black) {
  Auto a;
  digit(a.previous, 600, 100);
  a.mask.set_rect(Rect{"m", 600, 100, 623, 131}, true);
  apply_tile_mask(a.previous, a.mask);
  digit(a.current, 600, 100);
  CHECK(a.find());
  CHECK(a.windows.empty());
}

TEST_CASE(masked_new_gray_is_not_counted) {
  Auto a;
  a.mask.set_rect(Rect{"m", 592, 96, 639, 135}, true);
  block(a.previous, 602, 102, 621, 129, 0);
  digit(a.current, 608, 100);
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{1});
  CHECK(is_rect(a.windows[0].rect, 600, 96, 631, 135));
  CHECK(a.windows[0].kind == WindowKind::VALUE);
  CHECK_EQ(a.windows[0].gray_percent, 0);
}

TEST_CASE(sixteen_windows_are_fine) {
  Auto a;
  for (uint16_t k = 0; k < 16; ++k) {
    tile_pixel(a.current, static_cast<uint16_t>(4 * k), 10, 0);
  }
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{16});
}

TEST_CASE(seventeen_windows_need_full) {
  Auto a;
  for (uint16_t k = 0; k < 17; ++k) {
    tile_pixel(a.current, static_cast<uint16_t>(4 * k), 10, 0);
  }
  CHECK(!a.find());
  CHECK(a.windows.empty());
}

TEST_CASE(third_of_screen_is_fine) {
  Auto a;
  block(a.current, 0, 0, 799, 159, 0);
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{1});
  CHECK(is_rect(a.windows[0].rect, 0, 0, 799, 159));
}

TEST_CASE(more_than_a_third_needs_full) {
  Auto a;
  block(a.current, 0, 0, 799, 167, 0);
  CHECK(!a.find());
  CHECK(a.windows.empty());
}

TEST_CASE(four_image_windows_are_fine) {
  Auto a;
  for (uint16_t k = 0; k < 4; ++k) {
    block(a.current, static_cast<uint16_t>(64 * k), 400, static_cast<uint16_t>(64 * k + 7), 407, 2);
  }
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{4});
  for (const Window &w : a.windows) {
    CHECK(w.kind == WindowKind::IMAGE);
  }
}

TEST_CASE(five_image_windows_need_full) {
  Auto a;
  for (uint16_t k = 0; k < 5; ++k) {
    block(a.current, static_cast<uint16_t>(64 * k), 400, static_cast<uint16_t>(64 * k + 7), 407, 2);
  }
  CHECK(!a.find());
  CHECK(a.windows.empty());
}

TEST_CASE(corner_change_gives_corner_window) {
  Auto a;
  a.current.set(799, 479, 0);
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{1});
  CHECK(is_rect(a.windows[0].rect, 792, 472, 799, 479));
}

TEST_CASE(gray_background_counts_as_image) {
  Auto a;
  block(a.previous, 0, 0, 199, 199, 2);
  block(a.current, 0, 0, 199, 199, 2);
  block(a.current, 40, 40, 47, 40, 0);
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{1});
  CHECK(is_rect(a.windows[0].rect, 40, 40, 47, 47));
  CHECK(a.windows[0].kind == WindowKind::IMAGE);
  CHECK_EQ(a.windows[0].gray_percent, 93);
}

TEST_CASE(bold_stroke_on_gray_card_is_an_image) {
  // A light-gray card where a 24x6 black bar disappears (an "8" becoming a "0"):
  // most of the window is gray, so it must be refreshed in gray, not turned black.
  Auto a;
  block(a.previous, 96, 120, 191, 167, 2);
  block(a.current, 96, 120, 191, 167, 2);
  block(a.previous, 128, 136, 151, 141, 0);
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{1});
  CHECK(is_rect(a.windows[0].rect, 128, 136, 151, 143));
  CHECK(a.windows[0].kind == WindowKind::IMAGE);
  CHECK_EQ(a.windows[0].gray_area_percent, 100);

  Auto b;  // the bar appears
  block(b.previous, 96, 120, 191, 167, 2);
  block(b.current, 96, 120, 191, 167, 2);
  block(b.current, 128, 136, 151, 141, 0);
  CHECK(b.find());
  REQUIRE_EQ(b.windows.size(), size_t{1});
  CHECK(b.windows[0].kind == WindowKind::IMAGE);
}

TEST_CASE(digit_gray_area_stays_below_the_image_rule) {
  Auto a;
  digit(a.current, 600, 100);
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{1});
  CHECK(a.windows[0].kind == WindowKind::VALUE);
  CHECK_EQ(a.windows[0].gray_area_percent, 21);
}

TEST_CASE(icon_merged_with_a_changed_value_stays_an_image) {
  // A shaded icon and a bold value next to it (one free tile between them)
  // change in the same update. Together the window is only 25 % gray, but the
  // icon must still be refreshed in gray, not turned into a black silhouette.
  Auto a;
  block(a.previous, 80, 80, 95, 95, 1);
  block(a.current, 80, 80, 95, 95, 2);
  block(a.current, 104, 80, 151, 111, 0);
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{1});
  CHECK(is_rect(a.windows[0].rect, 80, 80, 151, 111));
  CHECK_EQ(a.windows[0].gray_percent, 25);
  CHECK(a.windows[0].kind == WindowKind::IMAGE);
}

TEST_CASE(value_next_to_an_unchanged_icon_stays_a_value) {
  Auto a;
  block(a.previous, 80, 80, 95, 95, 2);
  block(a.current, 80, 80, 95, 95, 2);
  block(a.current, 104, 80, 151, 111, 0);
  CHECK(a.find());
  REQUIRE_EQ(a.windows.size(), size_t{1});
  CHECK(is_rect(a.windows[0].rect, 104, 80, 151, 111));
  CHECK(a.windows[0].kind == WindowKind::VALUE);
}
