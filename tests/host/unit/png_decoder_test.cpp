#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "check.h"
#include "png_decoder.h"

using namespace esphome::reterminal_e1001;

namespace {

std::vector<uint8_t> fixture(const std::string &name) {
  std::ifstream in("tests/host/fixtures/" + name, std::ios::binary);
  if (!in) {
    check::fail(__FILE__, __LINE__, "missing fixture " + name);
  }
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

}  // namespace

TEST_CASE(gray_levels_quantize_by_column) {
  Frame f;
  CHECK(decode_png(fixture("gray_columns.png"), 0, f) == PngStatus::OK);
  CHECK_EQ(f.get(0, 0), 0);
  CHECK_EQ(f.get(250, 10), 1);
  CHECK_EQ(f.get(450, 10), 2);
  CHECK_EQ(f.get(799, 479), 3);
}

TEST_CASE(alpha_is_composited_over_white) {
  Frame f;
  CHECK(decode_png(fixture("rgba_alpha.png"), 0, f) == PngStatus::OK);
  CHECK_EQ(f.get(0, 0), 3);
  CHECK_EQ(f.get(1, 0), 1);
}

TEST_CASE(rotation_180_maps_corners) {
  Frame f;
  CHECK(decode_png(fixture("corner_black.png"), 180, f) == PngStatus::OK);
  CHECK_EQ(f.get(799, 479), 0);
  CHECK_EQ(f.get(0, 0), 3);
}

TEST_CASE(wrong_size_is_rejected) {
  Frame f;
  CHECK(decode_png(fixture("small.png"), 0, f) == PngStatus::SIZE_MISMATCH);
}

TEST_CASE(non_png_is_rejected) {
  std::vector<uint8_t> random(256);
  uint32_t state = 12345;
  for (uint8_t &byte : random) {
    state = state * 1103515245U + 12345U;
    byte = static_cast<uint8_t>(state >> 16);
  }
  Frame f;
  CHECK(decode_png(random, 0, f) == PngStatus::NOT_PNG);
}

TEST_CASE(signature_only_has_no_header) {
  Frame f;
  CHECK(decode_png(fixture("signature_only.png"), 0, f) == PngStatus::NO_HEADER);
}

TEST_CASE(invalid_bit_depth_is_a_decode_error) {
  Frame f;
  CHECK(decode_png(fixture("bad_depth.png"), 0, f) == PngStatus::DECODE_ERROR);
}
