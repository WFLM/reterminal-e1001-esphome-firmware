#pragma once
// Everything the component draws itself: the header bar (time, page, Wi-Fi
// and battery icons in a 5x7 font) and the dead-battery and sleep screens.

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

#include "frame.h"

namespace esphome {
namespace reterminal_e1001 {

enum class HeaderPosition : uint8_t {
  BOTTOM = 0,  // y 449-479
  TOP = 1,     // y 0-30
  NONE = 2,
};


// What the header shows, gathered once per render.
struct HeaderState {
  time_t now;
  size_t page_index;  // 0-based
  size_t page_count;
  std::string page_name;
  uint8_t wifi_level;       // 0 (no link) .. 3
  int16_t battery_percent;  // -1 = unknown
};

// "--:--" until the clock is synced (now < 1600000000) or when strftime fails;
// an empty format means "%H:%M".
std::string format_time_text(time_t now, const std::string &format);
// The header clock runs this far ahead. Updates start at second 55, so the bar
// shows the minute that begins as the refresh ends, and it stays right until
// the next update; a button press earlier in a minute shows that minute.
constexpr time_t HEADER_CLOCK_LEAD_S = 10;
// format_time_text() of the time HEADER_CLOCK_LEAD_S ahead.
std::string header_time_text(time_t now, const std::string &format);
// "2/3 NAME": the 1-based page index, the page count and the page name.
std::string format_page_text(size_t page_index, size_t page_count, const std::string &page_name);
uint8_t wifi_level_from_rssi(bool connected, int32_t rssi);
// Width in pixels of text in the 5x7 font (6 px per character, no trailing gap).
size_t text_width(const std::string &text);

// A 31 px bar at `position` (nothing for NONE): the time on the left, the page
// in the center, the Wi-Fi and battery icons on the right.
void draw_header(Frame &frame, HeaderPosition position, const std::string &time_format, const HeaderState &state);
// Both expect a white frame.
void draw_dead_battery_screen(Frame &frame);
void draw_sleep_screen(Frame &frame);

}  // namespace reterminal_e1001
}  // namespace esphome
