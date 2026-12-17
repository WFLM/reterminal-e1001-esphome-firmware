#pragma once

#include <cstdint>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

namespace check {

struct TestCase {
  const char *name;
  std::function<void()> fn;
};

std::vector<TestCase> &registry();
void fail(const char *file, int line, const std::string &message);

struct Registrar {
  Registrar(const char *name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

template<typename T> std::string to_text(const T &value) {
  std::ostringstream out;
  if constexpr (std::is_same_v<T, uint8_t> || std::is_same_v<T, int8_t>) {
    out << static_cast<int>(value);
  } else {
    out << value;
  }
  return out.str();
}

}  // namespace check

#define CHECK_CONCAT_INNER(a, b) a##b
#define CHECK_CONCAT(a, b) CHECK_CONCAT_INNER(a, b)

#define TEST_CASE(name)                                                       \
  static void name();                                                         \
  static ::check::Registrar CHECK_CONCAT(registrar_, name)(#name, &name);     \
  static void name()

#define CHECK(expr)                                                           \
  do {                                                                        \
    if (!(expr)) {                                                            \
      ::check::fail(__FILE__, __LINE__, "CHECK(" #expr ") failed");           \
    }                                                                         \
  } while (0)

#define CHECK_EQ(a, b)                                                        \
  do {                                                                        \
    const auto &check_a_ = (a);                                               \
    const auto &check_b_ = (b);                                               \
    if (!(check_a_ == check_b_)) {                                            \
      ::check::fail(__FILE__, __LINE__,                                       \
                    "CHECK_EQ(" #a ", " #b ") failed: " +                     \
                        ::check::to_text(check_a_) + " != " +                 \
                        ::check::to_text(check_b_));                          \
    }                                                                         \
  } while (0)

// Like CHECK_EQ, but ends the test case on failure (e.g. before indexing a
// vector whose size was wrong).
#define REQUIRE_EQ(a, b)                                                      \
  do {                                                                        \
    CHECK_EQ(a, b);                                                           \
    if (!((a) == (b))) {                                                      \
      return;                                                                 \
    }                                                                         \
  } while (0)
