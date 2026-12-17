// Общая точка входа всех тестовых программ. Своя, а не gtest_main, чтобы на
// каждый упавший тест печаталась строка «ищи баг здесь»: под ctest каждый тест
// идёт отдельным процессом, и подсказку больше неоткуда взять.

#include <cstdio>
#include <string>

#include <gtest/gtest.h>

#include "support.h"

namespace {

class HintListener : public ::testing::EmptyTestEventListener {
 public:
  void OnTestEnd(const ::testing::TestInfo& info) override {
    if (info.result() == nullptr || !info.result()->Failed()) return;
    const std::string hint = support::HintFor(info.test_suite_name());
    if (hint.empty()) return;
    std::printf("\n   ищи баг здесь: %s\n", hint.c_str());
    std::fflush(stdout);
  }
};

}  // namespace

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  ::testing::UnitTest::GetInstance()->listeners().Append(new HintListener());
  return RUN_ALL_TESTS();
}
