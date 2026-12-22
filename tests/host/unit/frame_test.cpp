#include "check.h"
#include "frame.h"

using namespace esphome::reterminal_e1001;

TEST_CASE(quantize_boundaries) {
  CHECK_EQ(quantize_gray2(0, 0, 0), 0);
  CHECK_EQ(quantize_gray2(42, 42, 42), 0);
  CHECK_EQ(quantize_gray2(43, 43, 43), 1);
  CHECK_EQ(quantize_gray2(170, 170, 170), 2);
  CHECK_EQ(quantize_gray2(255, 255, 255), 3);
}

TEST_CASE(frame_packing) {
  Frame f;
  f.clear_white();
  CHECK_EQ(f.bytes().size(), 96000u);
  f.set(0, 0, 1);
  CHECK_EQ(f.bytes()[0], 0x7F);
  f.set(3, 0, 0);
  CHECK_EQ(f.bytes()[0], 0x7C);
  CHECK_EQ(f.get(3, 0), 0);
  CHECK_EQ(f.get(799, 479), 3);
}

TEST_CASE(rotate_180_turns_every_pixel) {
  Frame f;
  f.clear_white();
  f.set(0, 0, 0);
  f.set(1, 0, 1);
  f.set(6, 2, 2);
  f.rotate_180();
  CHECK_EQ(f.get(799, 479), 0);
  CHECK_EQ(f.get(798, 479), 1);
  CHECK_EQ(f.get(793, 477), 2);
  CHECK_EQ(f.get(0, 0), 3);
  f.rotate_180();
  CHECK_EQ(f.get(0, 0), 0);
  CHECK_EQ(f.get(1, 0), 1);
  CHECK_EQ(f.get(6, 2), 2);
  CHECK_EQ(f.get(799, 479), 3);
}

TEST_CASE(gray_plane_rows) {
  Frame f;
  f.clear_white();
  f.set(0, 0, 0);
  f.set(1, 0, 1);
  f.set(2, 0, 2);
  std::vector<uint8_t> a, b;
  build_gray_plane_window_row(f, 0, 0, WIDTH - 1, GrayPlane::FIRST, a);
  build_gray_plane_window_row(f, 0, 0, WIDTH - 1, GrayPlane::SECOND, b);
  CHECK_EQ(a.size(), 100u);
  CHECK_EQ(a[0], 0xA0);
  CHECK_EQ(b[0], 0xC0);
}

TEST_CASE(gray_window_row_bits) {
  Frame f;
  f.clear_white();
  const uint8_t grays[8] = {0, 1, 2, 3, 0, 1, 2, 3};
  for (uint16_t i = 0; i < 8; ++i) {
    f.set(static_cast<uint16_t>(792 + i), 472, grays[i]);
  }
  std::vector<uint8_t> row;
  build_gray_plane_window_row(f, 472, 792, 799, GrayPlane::FIRST, row);
  CHECK_EQ(row.size(), 1u);
  CHECK_EQ(row[0], 0xAA);
  build_gray_plane_window_row(f, 472, 792, 799, GrayPlane::SECOND, row);
  CHECK_EQ(row[0], 0xCC);
  build_gray_plane_window_row(f, 472, 792, 795, GrayPlane::FIRST, row);
  CHECK_EQ(row.size(), 1u);
  CHECK_EQ(row[0], 0xA0);
}

TEST_CASE(frame_empty_and_fill_rect) {
  Frame f;
  CHECK(f.empty());
  f.clear_white();
  CHECK(!f.empty());
  f.fill_rect(Rect{"r", 8, 2, 15, 3}, 0);
  CHECK_EQ(f.get(8, 2), 0);
  CHECK_EQ(f.get(15, 3), 0);
  CHECK_EQ(f.get(16, 3), 3);
  CHECK_EQ(f.get(8, 4), 3);
}
