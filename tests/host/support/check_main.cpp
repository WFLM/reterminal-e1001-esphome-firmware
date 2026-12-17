#include <csignal>
#include <cstdlib>
#include <ctime>

#include "check.h"
#include "trace.h"

namespace check {

namespace {
int failures_in_case = 0;
}  // namespace

std::vector<TestCase> &registry() {
  static std::vector<TestCase> cases;
  return cases;
}

void fail(const char *file, int line, const std::string &message) {
  ++failures_in_case;
  std::cerr << file << ":" << line << ": " << message << "\n";
}

}  // namespace check

int main(int argc, char **argv) {
  std::signal(SIGPIPE, SIG_IGN);
  fake::use_test_timezone();
  const char *only = argc > 1 ? argv[1] : nullptr;
  int failed = 0;
  int ran = 0;
  for (const auto &test : check::registry()) {
    if (only != nullptr && std::string(only) != test.name) {
      continue;
    }
    check::failures_in_case = 0;
    trace::reset();
    fake::reset();
    test.fn();
    ++ran;
    if (check::failures_in_case != 0) {
      ++failed;
      std::cerr << "FAIL: " << test.name << "\n";
    }
  }
  std::cout << (ran - failed) << "/" << ran << " test cases passed\n";
  return failed == 0 && ran > 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
