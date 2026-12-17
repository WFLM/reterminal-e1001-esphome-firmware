#include <string>

#include "check.h"
#include "overlay.h"
#include "trace.h"

using namespace esphome::reterminal_e1001;

namespace {

uint64_t fnv1a64(const PsramByteVector &bytes) { return trace::fnv1a64(bytes.data(), bytes.size()); }

}  // namespace

TEST_CASE(time_text_unsynced_clock) { CHECK_EQ(format_time_text(0, "%H:%M"), std::string("--:--")); }

TEST_CASE(time_text_formats_in_utc) {
  CHECK_EQ(format_time_text(1767268800, "%H:%M"), std::string("12:00"));
  CHECK_EQ(format_time_text(1767268800, ""), std::string("12:00"));
}

TEST_CASE(header_clock_shows_the_coming_minute) {
  // Updates run at second 55: the header shows the minute that starts next.
  CHECK_EQ(header_time_text(1767268800 + 55, "%H:%M"), std::string("12:01"));
  CHECK_EQ(header_time_text(1767268800 + 50, "%H:%M"), std::string("12:01"));
  // A button press earlier in the minute shows the current minute.
  CHECK_EQ(header_time_text(1767268800 + 49, "%H:%M"), std::string("12:00"));
  CHECK_EQ(header_time_text(1767268800 + 20, "%H:%M"), std::string("12:00"));
  CHECK_EQ(header_time_text(0, "%H:%M"), std::string("--:--"));
}

TEST_CASE(page_text) {
  CHECK_EQ(format_page_text(1, 3, "Weather"), std::string("2/3 Weather"));
  CHECK_EQ(format_page_text(0, 2, "one"), std::string("1/2 one"));
}

TEST_CASE(text_widths) {
  CHECK_EQ(text_width(""), 0u);
  CHECK_EQ(text_width("12:00"), 29u);
}

TEST_CASE(wifi_levels) {
  CHECK_EQ(wifi_level_from_rssi(false, -40), 0);
  CHECK_EQ(wifi_level_from_rssi(true, -55), 3);
  CHECK_EQ(wifi_level_from_rssi(true, -56), 2);
  CHECK_EQ(wifi_level_from_rssi(true, -70), 2);
  CHECK_EQ(wifi_level_from_rssi(true, -71), 1);
}

TEST_CASE(sleep_screen_is_black_and_white) {
  Frame f;
  f.clear_white();
  draw_sleep_screen(f);
  size_t black = 0;
  bool only_bw = true;
  for (uint16_t y = 0; y < HEIGHT; ++y) {
    for (uint16_t x = 0; x < WIDTH; ++x) {
      const uint8_t g = f.get(x, y);
      only_bw = only_bw && (g == 0 || g == 3);
      black += g == 0 ? 1 : 0;
    }
  }
  CHECK(only_bw);
  CHECK(black > 20000 && black < 70000);
}

TEST_CASE(dead_battery_screen_shape) {
  Frame f;
  f.clear_white();
  draw_dead_battery_screen(f);
  CHECK_EQ(f.get(120, 240), 0);  // left border
  CHECK_EQ(f.get(130, 120), 0);  // top border
  CHECK_EQ(f.get(150, 140), 3);  // inside, clear of the X
  CHECK_EQ(f.get(660, 240), 0);  // terminal
  CHECK_EQ(f.get(700, 240), 3);  // outside, right
  CHECK_EQ(f.get(100, 240), 3);  // outside, left
}

namespace {

bool rows_white(const Frame &f, uint16_t y0, uint16_t y1) {
  for (uint16_t y = y0; y <= y1; ++y) {
    for (uint16_t x = 0; x < WIDTH; ++x) {
      if (f.get(x, y) != 3) {
        return false;
      }
    }
  }
  return true;
}

}  // namespace

// Hashes recorded from the item-list header of the first release (whose
// bottom bar matched the manifest-era header one row lower); the golden traces pin it too.
TEST_CASE(header_bottom_pixels) {
  Frame f;
  f.clear_white();
  draw_header(f, HeaderPosition::BOTTOM, "%H:%M", HeaderState{1767268800, 1, 3, "Weather", 2, 57});
  CHECK(rows_white(f, 0, 448));
  CHECK_EQ(fnv1a64(f.bytes()), 3030824070025619992ULL);
}

TEST_CASE(header_top_pixels) {
  Frame f;
  f.clear_white();
  draw_header(f, HeaderPosition::TOP, "%I:%M", HeaderState{1767268800, 1, 3, "Weather", 2, 57});
  CHECK(rows_white(f, 31, HEIGHT - 1));
  CHECK_EQ(fnv1a64(f.bytes()), 18123486902668509768ULL);
}

TEST_CASE(header_none_draws_nothing) {
  Frame f;
  f.clear_white();
  draw_header(f, HeaderPosition::NONE, "%H:%M", HeaderState{1767268800, 1, 3, "Weather", 2, 57});
  CHECK(rows_white(f, 0, HEIGHT - 1));
}

TEST_CASE(header_draws_the_coming_minute) {
  Frame at_55;
  at_55.clear_white();
  draw_header(at_55, HeaderPosition::BOTTOM, "%H:%M", HeaderState{1767268800 + 55, 0, 2, "one", 2, 57});
  Frame at_next;
  at_next.clear_white();
  draw_header(at_next, HeaderPosition::BOTTOM, "%H:%M", HeaderState{1767268800 + 60, 0, 2, "one", 2, 57});
  CHECK(at_55.bytes() == at_next.bytes());
}
