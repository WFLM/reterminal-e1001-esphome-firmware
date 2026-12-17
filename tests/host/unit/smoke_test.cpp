#include <algorithm>

#include "check.h"
#include "e1001_display.h"
#include "trace.h"

TEST_CASE(setup_configures_pins_and_releases_reset) {
  esphome::GPIOPin dc("DC");
  esphome::GPIOPin rst("RST");
  esphome::GPIOPin busy("BUSY");
  esphome::reterminal_e1001::E1001Display display;
  display.add_page("one", "http://127.0.0.1:1/one.png");
  display.set_dc_pin(&dc);
  display.set_reset_pin(&rst);
  display.set_busy_pin(&busy);

  display.setup();

  CHECK(!display.is_failed());
  const auto lines = trace::lines();
  CHECK(std::find(lines.begin(), lines.end(), "RST 1") != lines.end());
}
