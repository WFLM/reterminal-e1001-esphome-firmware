// Runs every golden scenario and compares its trace with tests/host/golden/<name>.trace.
//   golden_test [--write <dir>] [--only <name>] [--reverse]
#include <algorithm>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "scenarios.h"

namespace {

std::string read_file(const std::string &path, bool &found) {
  std::ifstream in(path, std::ios::binary);
  found = static_cast<bool>(in);
  return found ? std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()) : std::string();
}

size_t first_difference_line(const std::string &a, const std::string &b) {
  size_t line = 1;
  for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
    if (a[i] != b[i]) {
      return line;
    }
    if (a[i] == '\n') {
      ++line;
    }
  }
  return line;
}

}  // namespace

int main(int argc, char **argv) {
  std::signal(SIGPIPE, SIG_IGN);
  fake::use_test_timezone();

  std::string write_dir;
  std::string only;
  bool reverse = false;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--write" && i + 1 < argc) {
      write_dir = argv[++i];
    } else if (arg == "--only" && i + 1 < argc) {
      only = argv[++i];
    } else if (arg == "--reverse") {
      reverse = true;
    } else {
      std::cerr << "usage: golden_test [--write <dir>] [--only <name>] [--reverse]\n";
      return 2;
    }
  }

  std::vector<Scenario> scenarios = all_scenarios();
  if (reverse) {
    std::reverse(scenarios.begin(), scenarios.end());
  }

  int failed = 0;
  int ran = 0;
  for (const Scenario &scenario : scenarios) {
    if (!only.empty() && only != scenario.name) {
      continue;
    }
    std::string actual;
    {
      Harness harness;
      scenario.run(harness);
      actual = trace::text();
    }
    ++ran;
    if (!write_dir.empty()) {
      std::ofstream(write_dir + "/" + scenario.name + ".trace", std::ios::binary) << actual;
      continue;
    }
    bool found = false;
    const std::string expected = read_file(std::string(E1001_GOLDEN_DIR) + "/" + scenario.name + ".trace", found);
    if (!found) {
      std::cerr << "MISSING: " << scenario.name << "\n";
      ++failed;
    } else if (expected != actual) {
      std::cerr << "MISMATCH: " << scenario.name << " (first difference at line "
                << first_difference_line(expected, actual) << ")\n";
      ++failed;
    }
  }
  if (!write_dir.empty()) {
    std::cout << "wrote " << ran << " traces to " << write_dir << "\n";
    return ran > 0 ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  std::cout << (ran - failed) << "/" << ran << " golden scenarios match\n";
  return failed == 0 && ran > 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
