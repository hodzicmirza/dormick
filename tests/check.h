// A minimal test framework: no external libraries.
//
//   TEST(name) { CHECK(cond); CHECK_EQ(a, b); }
//   int main() { return runAllTests(); }

#pragma once

#include <cstdlib>
#include <functional>
#include <iostream>
#include <string>
#include <vector>

namespace testing {

struct TestCase {
  const char* name;
  std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
  static std::vector<TestCase> r;
  return r;
}

inline int& failures() {
  static int f = 0;
  return f;
}

struct Registrar {
  Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

inline int runAllTests() {
  int failedTests = 0;
  // TEST_FILTER=part_of_name runs only the tests whose name contains that text.
  const char* filter = std::getenv("TEST_FILTER");
  std::vector<TestCase> selected;
  for (auto& t : registry()) {
    if (!filter || std::string(t.name).find(filter) != std::string::npos) selected.push_back(t);
  }
  registry() = selected;
  for (auto& t : registry()) {
    int before = failures();
    std::cout << "[ RUN   ] " << t.name << std::endl;
    try {
      t.fn();
    } catch (const std::exception& e) {
      std::cout << "  exception: " << e.what() << std::endl;
      failures()++;
    }
    bool ok = failures() == before;
    std::cout << (ok ? "[  OK   ] " : "[ FAIL  ] ") << t.name << std::endl;
    if (!ok) failedTests++;
  }
  std::cout << "\n" << (registry().size() - failedTests) << "/" << registry().size() << " tests passed."
            << std::endl;
  return failedTests == 0 ? 0 : 1;
}

}  // namespace testing

#define TEST_CAT2(a, b) a##b
#define TEST_CAT(a, b) TEST_CAT2(a, b)
#define TEST(name)                                                                 \
  static void TEST_CAT(test_fn_, name)();                                          \
  static testing::Registrar TEST_CAT(test_reg_, name)(#name, TEST_CAT(test_fn_, name)); \
  static void TEST_CAT(test_fn_, name)()

#define CHECK(cond)                                                                  \
  do {                                                                               \
    if (!(cond)) {                                                                   \
      std::cout << "  " << __FILE__ << ":" << __LINE__ << ": CHECK(" #cond ") failed" \
                << std::endl;                                                        \
      testing::failures()++;                                                         \
    }                                                                                \
  } while (0)

#define CHECK_EQ(a, b)                                                                   \
  do {                                                                                   \
    auto _va = (a);                                                                      \
    auto _vb = (b);                                                                      \
    if (!(_va == _vb)) {                                                                 \
      std::cout << "  " << __FILE__ << ":" << __LINE__ << ": " #a " == " #b " failed (" \
                << _va << " != " << _vb << ")" << std::endl;                             \
      testing::failures()++;                                                             \
    }                                                                                    \
  } while (0)

// For conditions after which there is no point in continuing the test.
#define REQUIRE(cond)                                                                 \
  do {                                                                                \
    if (!(cond)) {                                                                    \
      std::cout << "  " << __FILE__ << ":" << __LINE__ << ": REQUIRE(" #cond ") failed" \
                << std::endl;                                                         \
      testing::failures()++;                                                          \
      return;                                                                         \
    }                                                                                 \
  } while (0)
