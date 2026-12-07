#pragma once
// Minimal self-registering test harness for host-side unit tests of pure DS2 app code.
// Build and run with tools/run_cpp_tests.sh.

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace mini_test {

struct Case {
  const char* name;
  std::function<void()> fn;
};

inline std::vector<Case>& Registry() {
  static std::vector<Case> cases;
  return cases;
}

inline int& Failures() {
  static int failures = 0;
  return failures;
}

struct Registrar {
  Registrar(const char* name, std::function<void()> fn) { Registry().push_back({name, std::move(fn)}); }
};

}  // namespace mini_test

#define MT_CAT2(a, b) a##b
#define MT_CAT(a, b) MT_CAT2(a, b)
#define TEST_CASE(name)                                                       \
  static void name();                                                         \
  static ::mini_test::Registrar MT_CAT(mt_reg_, name)(#name, &name);         \
  static void name()

#define CHECK(expr)                                                                 \
  do {                                                                              \
    if (!(expr)) {                                                                  \
      std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr);                 \
      ++::mini_test::Failures();                                                    \
    }                                                                               \
  } while (0)
