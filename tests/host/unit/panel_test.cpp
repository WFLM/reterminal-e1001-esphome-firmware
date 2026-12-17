// Command sequences of the gray-window primitives, read from the SPI trace.
#include <cstdint>
#include <string>
#include <vector>

#include "check.h"
#include "frame.h"
#include "gray_lut.h"
#include "panel.h"
#include "trace.h"

using namespace esphome::reterminal_e1001;

namespace {

struct Rig {
  esphome::GPIOPin dc{"DC"};
  esphome::GPIOPin rst{"RST"};
  esphome::GPIOPin busy{"BUSY"};
  PanelSpiDevice spi;
  Panel panel;

  Rig() {
    trace::reset();
    fake::reset();
    this->panel.configure(&this->spi, &this->dc, &this->rst, &this->busy);
  }
};

void append(std::vector<std::string> &lines, std::initializer_list<const char *> more) {
  for (const char *line : more) {
    lines.emplace_back(line);
  }
}

void check_lines(const std::vector<std::string> &actual, const std::vector<std::string> &expected) {
  CHECK_EQ(actual.size(), expected.size());
  for (size_t i = 0; i < actual.size() && i < expected.size(); ++i) {
    if (actual[i] != expected[i]) {
      CHECK_EQ(actual[i] + " @" + std::to_string(i), expected[i] + " @" + std::to_string(i));
      return;
    }
  }
}

}  // namespace

TEST_CASE(gray_window_init_sequence) {
  Rig rig;
  CHECK(rig.panel.init_gray_window());
  std::vector<std::string> expected;
  append(expected, {"RST 1", "DELAY 20", "RST 0", "DELAY 2", "RST 1", "DELAY 20"});
  append(expected, {"C 00", "D 3f", "C 06", "D 17", "D 17", "D 28", "D 18", "C 50", "D 10", "D 07", "C 60", "D 22",
                    "C 61", "D 03", "D 20", "D 01", "D e0", "C 65", "D 00", "D 00", "D 00", "D 00"});
  append(expected, {"C 04", "DELAY 100", "BUSY? 0"});
  append(expected, {"C 52", "D 02", "C 30", "D 06", "C 01", "D 17", "D 07", "D 3f", "D 3f", "D 0d", "C 2a", "D 00",
                    "D 00", "C 82", "D 1c"});
  const char *const lut_commands[5] = {"C 20", "C 21", "C 22", "C 23", "C 24"};
  for (size_t t = 0; t < 5; ++t) {
    expected.emplace_back(lut_commands[t]);
    expected.push_back("D " + trace::hashed_bytes(GRAY_WINDOW_LUT[t], 42));
  }
  check_lines(trace::lines(), expected);
  rig.panel.shutdown_best_effort();
}

TEST_CASE(gray_window_push_at_corner) {
  Rig rig;
  Frame f;
  f.clear_white();
  const uint8_t grays[8] = {0, 1, 2, 3, 0, 1, 2, 3};
  for (uint16_t i = 0; i < 8; ++i) {
    f.set(static_cast<uint16_t>(792 + i), 472, grays[i]);
  }
  CHECK(rig.panel.push_gray_window(f, Rect{"window", 792, 472, 799, 479}));
  std::vector<std::string> expected;
  append(expected, {"C 91", "C 90", "D 03", "D 18", "D 03", "D 1f", "D 01", "D d8", "D 01", "D df", "D 01"});
  append(expected, {"C 10", "D aa"});
  for (int i = 0; i < 7; ++i) {
    expected.emplace_back("D 00");
  }
  append(expected, {"C 13", "D cc"});
  for (int i = 0; i < 7; ++i) {
    expected.emplace_back("D 00");
  }
  append(expected, {"C 12", "DELAY 100", "BUSY? 0", "C 92"});
  check_lines(trace::lines(), expected);
}
