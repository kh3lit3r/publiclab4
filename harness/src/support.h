#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "reference.h"

namespace support {

// Какой файл лабы смотреть, если упал тест из этого набора. Пустая строка —
// набор неизвестен.
std::string HintFor(const std::string& test_suite_name);

// HAMARC_TEST_BUDGET=fast прореживает переборы: те же тесты и те же проверки,
// но меньше точек. Нужно мутационному скрипту; человеку нужен полный режим.
bool FastMode();

// Точки перебора: в полном режиме все, в быстром — равномерная выборка.
std::vector<uint64_t> Sweep(uint64_t total, uint64_t fast_samples);

// То же, но и полный режим ограничен сверху: там, где полный перебор слишком
// дорог (большие data_bits).
std::vector<uint64_t> Pick(uint64_t total, uint64_t full_samples, uint64_t fast_samples);

// Размер данных: в быстром режиме меньше.
uint64_t Scale(uint64_t full_value, uint64_t fast_value);

ref::Bytes Pattern(uint64_t size, uint32_t seed);
ref::Bytes Repeat(unsigned char byte, uint64_t size);
ref::Bytes AllByteValues();

void FlipBit(ref::Bytes& bytes, uint64_t bit_index);
void FlipBitInFile(const std::filesystem::path& path, uint64_t bit_index);
uint64_t FileBits(const std::filesystem::path& path);

void WriteFile(const std::filesystem::path& path, const ref::Bytes& bytes);
void WriteText(const std::filesystem::path& path, const std::string& text);
ref::Bytes ReadFile(const std::filesystem::path& path);

std::string Hex(unsigned char byte);
std::string Describe(const ref::Bytes& bytes, uint64_t limit);

// Чем является позиция кодового слова: общая чётность, контрольный бит или
// данные. Нужно, чтобы по расхождению сразу было видно, что именно сломалось.
std::string PositionRole(uint32_t position);

::testing::AssertionResult BytesEqual(const ref::Bytes& actual, const ref::Bytes& expected);

// Для одного блока кодека: называет разошедшиеся позиции и их роль.
::testing::AssertionResult BlockEqual(const ref::Bytes& actual, const ref::Bytes& expected,
                                      uint32_t code_bits);

struct RunResult {
  bool exited_normally = false;
  int code = -1;
  std::string out;
  std::string err;
  std::string command;
};

RunResult Run(const std::vector<std::string>& args, const std::filesystem::path& work_dir);

// Своя пустая временная папка на каждый тест; на время теста она же рабочая.
class TempTest : public ::testing::Test {
 protected:
  void SetUp() override;
  void TearDown() override;

  std::filesystem::path dir_;

 private:
  std::filesystem::path previous_;
};

}  // namespace support
