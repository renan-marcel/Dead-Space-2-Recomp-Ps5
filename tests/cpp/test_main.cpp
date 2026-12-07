#include "mini_test.h"

int main() {
  for (const auto& c : mini_test::Registry()) {
    const int before = mini_test::Failures();
    c.fn();
    std::printf("%s %s\n", mini_test::Failures() == before ? "ok  " : "FAIL", c.name);
  }
  if (mini_test::Failures() != 0) {
    std::printf("%d check(s) failed\n", mini_test::Failures());
    return 1;
  }
  std::printf("all %zu tests passed\n", mini_test::Registry().size());
  return 0;
}
