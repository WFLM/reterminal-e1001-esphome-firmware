#include "overlay.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace esphome {
namespace reterminal_e1001 {

namespace {

// The 5x7 glyphs below follow the classic 5x7 font of the Adafruit GFX library
// (glcdfont.c), used under its BSD license:
//
// Software License Agreement (BSD License)
//
// Copyright (c) 2012 Adafruit Industries.  All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are met:
//
// - Redistributions of source code must retain the above copyright notice,
//   this list of conditions and the following disclaimer.
// - Redistributions in binary form must reproduce the above copyright notice,
//   this list of conditions and the following disclaimer in the documentation
//   and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
// ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
// LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
// POSSIBILITY OF SUCH DAMAGE.

const uint8_t *glyph_5x7(char ch) {
  static const uint8_t space[5] = {0x00, 0x00, 0x00, 0x00, 0x00};
  static const uint8_t dash[5] = {0x08, 0x08, 0x08, 0x08, 0x08};
  static const uint8_t colon[5] = {0x00, 0x00, 0x14, 0x00, 0x00};
  static const uint8_t slash[5] = {0x40, 0x20, 0x10, 0x08, 0x04};
  static const uint8_t underscore[5] = {0x40, 0x40, 0x40, 0x40, 0x40};
  static const uint8_t zero[5] = {0x3E, 0x41, 0x41, 0x41, 0x3E};
  static const uint8_t one[5] = {0x00, 0x42, 0x7F, 0x40, 0x00};
  static const uint8_t two[5] = {0x42, 0x61, 0x51, 0x49, 0x46};
  static const uint8_t three[5] = {0x21, 0x41, 0x45, 0x4B, 0x31};
  static const uint8_t four[5] = {0x18, 0x14, 0x12, 0x7F, 0x10};
  static const uint8_t five[5] = {0x27, 0x45, 0x45, 0x45, 0x39};
  static const uint8_t six[5] = {0x3C, 0x4A, 0x49, 0x49, 0x30};
  static const uint8_t seven[5] = {0x01, 0x71, 0x09, 0x05, 0x03};
  static const uint8_t eight[5] = {0x36, 0x49, 0x49, 0x49, 0x36};
  static const uint8_t nine[5] = {0x06, 0x49, 0x49, 0x29, 0x1E};
  static const uint8_t a[5] = {0x7E, 0x11, 0x11, 0x11, 0x7E};
  static const uint8_t b[5] = {0x7F, 0x49, 0x49, 0x49, 0x36};
  static const uint8_t c[5] = {0x3E, 0x41, 0x41, 0x41, 0x22};
  static const uint8_t d[5] = {0x7F, 0x41, 0x41, 0x22, 0x1C};
  static const uint8_t e[5] = {0x7F, 0x49, 0x49, 0x49, 0x41};
  static const uint8_t f[5] = {0x7F, 0x09, 0x09, 0x09, 0x01};
  static const uint8_t g[5] = {0x3E, 0x41, 0x49, 0x49, 0x7A};
  static const uint8_t h[5] = {0x7F, 0x08, 0x08, 0x08, 0x7F};
  static const uint8_t i[5] = {0x00, 0x41, 0x7F, 0x41, 0x00};
  static const uint8_t j[5] = {0x20, 0x40, 0x41, 0x3F, 0x01};
  static const uint8_t k[5] = {0x7F, 0x08, 0x14, 0x22, 0x41};
  static const uint8_t l[5] = {0x7F, 0x40, 0x40, 0x40, 0x40};
  static const uint8_t m[5] = {0x7F, 0x02, 0x0C, 0x02, 0x7F};
  static const uint8_t n[5] = {0x7F, 0x04, 0x08, 0x10, 0x7F};
  static const uint8_t o[5] = {0x3E, 0x41, 0x41, 0x41, 0x3E};
  static const uint8_t p[5] = {0x7F, 0x09, 0x09, 0x09, 0x06};
  static const uint8_t q[5] = {0x3E, 0x41, 0x51, 0x21, 0x5E};
  static const uint8_t r[5] = {0x7F, 0x09, 0x19, 0x29, 0x46};
  static const uint8_t s[5] = {0x46, 0x49, 0x49, 0x49, 0x31};
  static const uint8_t t[5] = {0x01, 0x01, 0x7F, 0x01, 0x01};
  static const uint8_t u[5] = {0x3F, 0x40, 0x40, 0x40, 0x3F};
  static const uint8_t v[5] = {0x1F, 0x20, 0x40, 0x20, 0x1F};
  static const uint8_t w[5] = {0x3F, 0x40, 0x38, 0x40, 0x3F};
  static const uint8_t x[5] = {0x63, 0x14, 0x08, 0x14, 0x63};
  static const uint8_t y[5] = {0x07, 0x08, 0x70, 0x08, 0x07};
  static const uint8_t z[5] = {0x61, 0x51, 0x49, 0x45, 0x43};

  if (ch >= 'a' && ch <= 'z') {
    ch = static_cast<char>(ch - 'a' + 'A');
  }

  switch (ch) {
    case ' ': return space;
    case '-': return dash;
    case ':': return colon;
    case '/': return slash;
    case '_': return underscore;
    case '0': return zero;
    case '1': return one;
    case '2': return two;
    case '3': return three;
    case '4': return four;
    case '5': return five;
    case '6': return six;
    case '7': return seven;
    case '8': return eight;
    case '9': return nine;
    case 'A': return a;
    case 'B': return b;
    case 'C': return c;
    case 'D': return d;
    case 'E': return e;
    case 'F': return f;
    case 'G': return g;
    case 'H': return h;
    case 'I': return i;
    case 'J': return j;
    case 'K': return k;
    case 'L': return l;
    case 'M': return m;
    case 'N': return n;
    case 'O': return o;
    case 'P': return p;
    case 'Q': return q;
    case 'R': return r;
    case 'S': return s;
    case 'T': return t;
    case 'U': return u;
    case 'V': return v;
    case 'W': return w;
    case 'X': return x;
    case 'Y': return y;
    case 'Z': return z;
    default: return space;
  }
}

void draw_char(Frame &frame, uint16_t x, uint16_t y, char ch, uint8_t gray2) {
  const uint8_t *glyph = glyph_5x7(ch);
  for (uint8_t col = 0; col < 5U; ++col) {
    for (uint8_t row = 0; row < 7U; ++row) {
      if ((glyph[col] & (1U << row)) == 0U) {
        continue;
      }
      const uint16_t px = static_cast<uint16_t>(x + col);
      const uint16_t py = static_cast<uint16_t>(y + row);
      if (px < WIDTH && py < HEIGHT) {
        frame.set(px, py, gray2);
      }
    }
  }
}

void draw_text(Frame &frame, uint16_t x, uint16_t y, const std::string &text, uint8_t gray2) {
  uint16_t cursor_x = x;
  for (char ch : text) {
    draw_char(frame, cursor_x, y, ch, gray2);
    cursor_x = static_cast<uint16_t>(cursor_x + 6U);
  }
}

void draw_wifi_icon(Frame &frame, uint16_t x, uint16_t y, uint8_t level, uint8_t gray2) {
  auto draw_pixel = [&frame, gray2](uint16_t px, uint16_t py) {
    if (px < WIDTH && py < HEIGHT) {
      frame.set(px, py, gray2);
    }
  };
  auto draw_hline = [&draw_pixel](uint16_t x0, uint16_t x1, uint16_t py) {
    for (uint16_t px = x0; px <= x1; ++px) {
      draw_pixel(px, py);
      if (px == 0xFFFFU) {
        break;
      }
    }
  };

  if (level == 0U) {
    for (uint8_t i = 0; i < 10U; ++i) {
      draw_pixel(static_cast<uint16_t>(x + 3U + i), static_cast<uint16_t>(y + 2U + i));
      draw_pixel(static_cast<uint16_t>(x + 12U - i), static_cast<uint16_t>(y + 2U + i));
    }
    return;
  }

  for (uint8_t dx = 7U; dx <= 8U; ++dx) {
    for (uint8_t dy = 11U; dy <= 12U; ++dy) {
      draw_pixel(static_cast<uint16_t>(x + dx), static_cast<uint16_t>(y + dy));
    }
  }
  if (level >= 1U) {
    draw_hline(static_cast<uint16_t>(x + 6U), static_cast<uint16_t>(x + 9U), static_cast<uint16_t>(y + 8U));
    draw_pixel(static_cast<uint16_t>(x + 5U), static_cast<uint16_t>(y + 9U));
    draw_pixel(static_cast<uint16_t>(x + 10U), static_cast<uint16_t>(y + 9U));
  }
  if (level >= 2U) {
    draw_hline(static_cast<uint16_t>(x + 4U), static_cast<uint16_t>(x + 11U), static_cast<uint16_t>(y + 5U));
    draw_pixel(static_cast<uint16_t>(x + 3U), static_cast<uint16_t>(y + 6U));
    draw_pixel(static_cast<uint16_t>(x + 12U), static_cast<uint16_t>(y + 6U));
  }
  if (level >= 3U) {
    draw_hline(static_cast<uint16_t>(x + 3U), static_cast<uint16_t>(x + 12U), static_cast<uint16_t>(y + 2U));
    draw_pixel(static_cast<uint16_t>(x + 2U), static_cast<uint16_t>(y + 3U));
    draw_pixel(static_cast<uint16_t>(x + 13U), static_cast<uint16_t>(y + 3U));
    draw_pixel(static_cast<uint16_t>(x + 1U), static_cast<uint16_t>(y + 4U));
    draw_pixel(static_cast<uint16_t>(x + 14U), static_cast<uint16_t>(y + 4U));
  }
}

void draw_battery_icon(Frame &frame, uint16_t x, uint16_t y, int16_t percent, uint8_t gray2) {
  auto draw_pixel = [&frame, gray2](uint16_t px, uint16_t py) {
    if (px < WIDTH && py < HEIGHT) {
      frame.set(px, py, gray2);
    }
  };

  const uint8_t width = 30U;
  const uint8_t body_width = 26U;
  const uint8_t height = 13U;
  for (uint8_t dx = 0; dx < body_width; ++dx) {
    draw_pixel(static_cast<uint16_t>(x + dx), y);
    draw_pixel(static_cast<uint16_t>(x + dx), static_cast<uint16_t>(y + height - 1U));
  }
  for (uint8_t dy = 0; dy < height; ++dy) {
    draw_pixel(x, static_cast<uint16_t>(y + dy));
    draw_pixel(static_cast<uint16_t>(x + body_width - 1U), static_cast<uint16_t>(y + dy));
  }
  for (uint8_t dy = 4U; dy <= 8U; ++dy) {
    for (uint8_t dx = body_width; dx < width - 1U; ++dx) {
      draw_pixel(static_cast<uint16_t>(x + dx), static_cast<uint16_t>(y + dy));
    }
  }

  char value[8] = "--";  // "--" or 0..100; sized for any int so GCC 13+ sees no truncation
  if (percent >= 0) {
    snprintf(value, sizeof(value), "%d", static_cast<int>(std::min<int16_t>(100, percent)));
  }
  const size_t value_width = text_width(value);
  const uint16_t text_x =
      static_cast<uint16_t>(x + ((body_width > value_width) ? ((body_width - value_width) / 2U) : 2U));
  draw_text(frame, text_x, static_cast<uint16_t>(y + 3U), value, gray2);
}

}  // namespace

std::string header_time_text(time_t now, const std::string &format) {
  return format_time_text(now + HEADER_CLOCK_LEAD_S, format);
}

std::string format_time_text(time_t now, const std::string &format) {
  if (now < 1600000000) {
    return "--:--";
  }

  tm local_time{};
  localtime_r(&now, &local_time);
  char buffer[32]{};
  const char *effective_format = format.empty() ? "%H:%M" : format.c_str();
  if (strftime(buffer, sizeof(buffer), effective_format, &local_time) == 0U) {
    return "--:--";
  }
  return buffer;
}

std::string format_page_text(size_t page_index, size_t page_count, const std::string &page_name) {
  return std::to_string(page_index + 1U) + "/" + std::to_string(page_count) + " " + page_name;
}

uint8_t wifi_level_from_rssi(bool connected, int32_t rssi) {
  if (!connected) {
    return 0U;
  }
  if (rssi >= -55) {
    return 3U;
  }
  if (rssi >= -70) {
    return 2U;
  }
  return 1U;
}

size_t text_width(const std::string &text) {
  return text.empty() ? 0U : (text.size() * 6U) - 1U;
}

void draw_header(Frame &frame, HeaderPosition position, const std::string &time_format, const HeaderState &state) {
  if (position == HeaderPosition::NONE || frame.empty()) {
    return;
  }
  static constexpr uint16_t BAR_HEIGHT = 31;
  static constexpr uint16_t WIFI_X = 744;     // icons 16 + 6 + 30 px wide, 4 px from the right edge
  static constexpr uint16_t BATTERY_X = 766;
  const uint16_t y0 = position == HeaderPosition::TOP ? 0 : static_cast<uint16_t>(HEIGHT - BAR_HEIGHT);
  frame.fill_rect(Rect{"header", 0, y0, WIDTH - 1U, static_cast<uint16_t>(y0 + BAR_HEIGHT - 1U)}, 3U);

  const uint16_t y = static_cast<uint16_t>(y0 + (BAR_HEIGHT - 13U) / 2U);
  draw_text(frame, 4U, static_cast<uint16_t>(y + 3U), header_time_text(state.now, time_format), 0U);
  const std::string page = format_page_text(state.page_index, state.page_count, state.page_name);
  const size_t page_width = text_width(page);
  const uint16_t page_x = static_cast<uint16_t>(page_width < WIDTH ? (WIDTH - page_width) / 2U : 0U);
  draw_text(frame, page_x, static_cast<uint16_t>(y + 3U), page, 0U);
  draw_wifi_icon(frame, WIFI_X, static_cast<uint16_t>(y + 1U), state.wifi_level, 0U);
  draw_battery_icon(frame, BATTERY_X, y, state.battery_percent, 0U);
}

void draw_dead_battery_screen(Frame &frame) {
  static constexpr uint16_t BODY_WIDTH = 520U;
  static constexpr uint16_t BODY_HEIGHT = 260U;
  static constexpr uint16_t TERMINAL_WIDTH = 40U;
  static constexpr uint16_t TERMINAL_HEIGHT = 110U;
  static constexpr uint16_t BORDER_WIDTH = 20U;
  static constexpr uint16_t MARK_HORIZONTAL_MARGIN = 100U;
  static constexpr uint16_t MARK_VERTICAL_MARGIN = 55U;
  static constexpr int16_t MARK_HALF_THICKNESS = 10;

  const uint16_t total_width = BODY_WIDTH + TERMINAL_WIDTH;
  const uint16_t body_x0 = static_cast<uint16_t>((WIDTH - total_width) / 2U);
  const uint16_t body_y0 = static_cast<uint16_t>((HEIGHT - BODY_HEIGHT) / 2U);
  const uint16_t body_x1 = static_cast<uint16_t>(body_x0 + BODY_WIDTH - 1U);
  const uint16_t body_y1 = static_cast<uint16_t>(body_y0 + BODY_HEIGHT - 1U);

  auto fill_area = [&frame](uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1, uint8_t gray2) {
    Rect rect{};
    rect.x0 = x0;
    rect.y0 = y0;
    rect.x1 = x1;
    rect.y1 = y1;
    frame.fill_rect(rect, gray2);
  };

  fill_area(body_x0, body_y0, body_x1, body_y1, 0U);
  fill_area(
      static_cast<uint16_t>(body_x0 + BORDER_WIDTH),
      static_cast<uint16_t>(body_y0 + BORDER_WIDTH),
      static_cast<uint16_t>(body_x1 - BORDER_WIDTH),
      static_cast<uint16_t>(body_y1 - BORDER_WIDTH), 3U);

  const uint16_t terminal_y0 =
      static_cast<uint16_t>(body_y0 + ((BODY_HEIGHT - TERMINAL_HEIGHT) / 2U));
  fill_area(
      static_cast<uint16_t>(body_x1 + 1U), terminal_y0,
      static_cast<uint16_t>(body_x1 + TERMINAL_WIDTH),
      static_cast<uint16_t>(terminal_y0 + TERMINAL_HEIGHT - 1U), 0U);

  const uint16_t mark_x0 = static_cast<uint16_t>(body_x0 + MARK_HORIZONTAL_MARGIN);
  const uint16_t mark_x1 = static_cast<uint16_t>(body_x1 - MARK_HORIZONTAL_MARGIN);
  const uint16_t mark_y0 = static_cast<uint16_t>(body_y0 + MARK_VERTICAL_MARGIN);
  const uint16_t mark_y1 = static_cast<uint16_t>(body_y1 - MARK_VERTICAL_MARGIN);
  const uint16_t mark_width = static_cast<uint16_t>(mark_x1 - mark_x0);
  const uint16_t mark_height = static_cast<uint16_t>(mark_y1 - mark_y0);

  for (uint16_t x = mark_x0; x <= mark_x1; ++x) {
    const uint16_t offset_x = static_cast<uint16_t>(x - mark_x0);
    const uint16_t rising_y = static_cast<uint16_t>(
        mark_y0 + ((static_cast<uint32_t>(offset_x) * mark_height) / mark_width));
    const uint16_t falling_y = static_cast<uint16_t>(
        mark_y1 - ((static_cast<uint32_t>(offset_x) * mark_height) / mark_width));

    for (int16_t offset_y = -MARK_HALF_THICKNESS;
         offset_y <= MARK_HALF_THICKNESS; ++offset_y) {
      const int32_t rising_pixel_y = static_cast<int32_t>(rising_y) + offset_y;
      const int32_t falling_pixel_y = static_cast<int32_t>(falling_y) + offset_y;
      if (rising_pixel_y >= mark_y0 && rising_pixel_y <= mark_y1) {
        frame.set(x, static_cast<uint16_t>(rising_pixel_y), 0U);
      }
      if (falling_pixel_y >= mark_y0 && falling_pixel_y <= mark_y1) {
        frame.set(x, static_cast<uint16_t>(falling_pixel_y), 0U);
      }
    }
  }
}

void draw_sleep_screen(Frame &frame) {
  const int32_t center_x = WIDTH / 2;
  const int32_t center_y = HEIGHT / 2;
  const int32_t radius = 150;
  const int32_t cutout_x = center_x + 65;
  const int32_t cutout_y = center_y - 45;
  const int32_t cutout_radius = 135;

  for (int32_t y = center_y - radius; y <= center_y + radius; ++y) {
    for (int32_t x = center_x - radius; x <= center_x + radius; ++x) {
      const int32_t dx = x - center_x;
      const int32_t dy = y - center_y;
      const int32_t cx = x - cutout_x;
      const int32_t cy = y - cutout_y;
      if (dx * dx + dy * dy <= radius * radius && cx * cx + cy * cy > cutout_radius * cutout_radius) {
        frame.set(static_cast<uint16_t>(x), static_cast<uint16_t>(y), 0U);
      }
    }
  }
}

}  // namespace reterminal_e1001
}  // namespace esphome
