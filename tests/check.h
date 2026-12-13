// Minimalni okvir za testove: bez vanjskih biblioteka.
//
//   TEST(ime) { CHECK(uslov); CHECK_EQ(a, b); }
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
  // TEST_FILTER=dio_imena pokrece samo testove ciji naziv sadrzi taj tekst.
  const char* filter = std::getenv("TEST_FILTER");
  std::vector<TestCase> selected;
  for (auto& t : registry()) {
    if (!filter || std::string(t.name).find(filter) != std::string::npos) selected.push_back(t);
  }
  registry() = selected;
  for (auto& t : registry()) {
    int before = failures();
    std::cout << "[ RADIM ] " << t.name << std::endl;
    try {
      t.fn();
    } catch (const std::exception& e) {
      std::cout << "  izuzetak: " << e.what() << std::endl;
      failures()++;
    }
    bool ok = failures() == before;
    std::cout << (ok ? "[  OK   ] " : "[ PAO   ] ") << t.name << std::endl;
    if (!ok) failedTests++;
  }
  std::cout << "\n" << (registry().size() - failedTests) << "/" << registry().size() << " testova proslo."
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
      std::cout << "  " << __FILE__ << ":" << __LINE__ << ": CHECK(" #cond ") nije prosao" \
                << std::endl;                                                        \
      testing::failures()++;                                                         \
    }                                                                                \
  } while (0)

#define CHECK_EQ(a, b)                                                                   \
  do {                                                                                   \
    auto _va = (a);                                                                      \
    auto _vb = (b);                                                                      \
    if (!(_va == _vb)) {                                                                 \
      std::cout << "  " << __FILE__ << ":" << __LINE__ << ": " #a " == " #b " nije prosao (" \
                << _va << " != " << _vb << ")" << std::endl;                             \
      testing::failures()++;                                                             \
    }                                                                                    \
  } while (0)

// Za uslove poslije kojih nema smisla nastaviti test.
#define REQUIRE(cond)                                                                 \
  do {                                                                                \
    if (!(cond)) {                                                                    \
      std::cout << "  " << __FILE__ << ":" << __LINE__ << ": REQUIRE(" #cond ") nije prosao" \
                << std::endl;                                                         \
      testing::failures()++;                                                          \
      return;                                                                         \
    }                                                                                 \
  } while (0)
