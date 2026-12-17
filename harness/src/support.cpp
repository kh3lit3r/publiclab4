#include "support.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace support {
namespace {

struct Hint {
  const char* prefix;
  const char* where;
};

constexpr std::array<Hint, 9> kHints = {{
    {"L0Hamming", "lib/hamming.cpp — сломанная функция названа в самом тесте"},
    {"L0Stream", "lib/hamming_stream.cpp — сломанная функция названа в самом тесте"},
    {"L0Archiver", "lib/archiver.cpp — сломанная функция названа в самом тесте"},
    {"L0Main", "bin/main.cpp — сломанная функция названа в самом тесте"},
    {"L1Codec", "lib/hamming.cpp — кодек целиком (BitBlock, HammingCodec)"},
    {"L2Stream", "lib/hamming_stream.cpp — HammingEncoder и HammingDecoder"},
    {"L3Format", "lib/archiver.cpp — заголовок записи, порядок полей, размеры"},
    {"L4Operations", "lib/archiver.cpp — Create, Append, List, Extract, Delete, Concatenate"},
    {"L5Cli", "bin/main.cpp — разбор аргументов и коды возврата"},
}};

std::string Env(const char* name) {
  const char* value = std::getenv(name);
  return value == nullptr ? std::string() : std::string(value);
}

std::string Quote(const std::string& text) {
  std::string out = "'";
  for (char symbol : text) {
    if (symbol == '\'') {
      out += "'\\''";
    } else {
      out += symbol;
    }
  }
  out += "'";
  return out;
}

std::string Slurp(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream buffer;
  buffer << in.rdbuf();
  return buffer.str();
}

}  // namespace

std::string HintFor(const std::string& test_suite_name) {
  for (const Hint& hint : kHints) {
    if (test_suite_name.rfind(hint.prefix, 0) == 0) return hint.where;
  }
  return std::string();
}

bool FastMode() { return Env("HAMARC_TEST_BUDGET") == "fast"; }

std::vector<uint64_t> Pick(uint64_t total, uint64_t full_samples, uint64_t fast_samples) {
  const uint64_t limit = FastMode() ? fast_samples : full_samples;
  std::vector<uint64_t> points;
  if (total == 0) return points;
  if (limit == 0 || total <= limit) {
    points.reserve(total);
    for (uint64_t i = 0; i < total; ++i) points.push_back(i);
    return points;
  }
  points.reserve(limit);
  for (uint64_t i = 0; i < limit; ++i) {
    points.push_back(i * total / limit);
  }
  return points;
}

std::vector<uint64_t> Sweep(uint64_t total, uint64_t fast_samples) {
  return Pick(total, 0, fast_samples);
}

uint64_t Scale(uint64_t full_value, uint64_t fast_value) {
  return FastMode() ? fast_value : full_value;
}

ref::Bytes Pattern(uint64_t size, uint32_t seed) {
  ref::Bytes bytes;
  bytes.reserve(size);
  uint32_t state = seed * 2654435761U + 1013904223U;
  for (uint64_t i = 0; i < size; ++i) {
    state = state * 1664525U + 1013904223U;
    bytes.push_back(static_cast<unsigned char>((state >> 16) & 0xFFU));
  }
  return bytes;
}

ref::Bytes Repeat(unsigned char byte, uint64_t size) {
  return ref::Bytes(static_cast<std::size_t>(size), byte);
}

ref::Bytes AllByteValues() {
  ref::Bytes bytes;
  bytes.reserve(256);
  for (uint32_t i = 0; i < 256; ++i) bytes.push_back(static_cast<unsigned char>(i));
  return bytes;
}

void FlipBit(ref::Bytes& bytes, uint64_t bit_index) {
  bytes[static_cast<std::size_t>(bit_index / 8)] ^=
      static_cast<unsigned char>(1U << (bit_index % 8));
}

uint64_t FileBits(const fs::path& path) { return fs::file_size(path) * 8; }

void FlipBitInFile(const fs::path& path, uint64_t bit_index) {
  ref::Bytes bytes = ReadFile(path);
  FlipBit(bytes, bit_index);
  WriteFile(path, bytes);
}

void WriteFile(const fs::path& path, const ref::Bytes& bytes) {
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
}

void WriteText(const fs::path& path, const std::string& text) {
  WriteFile(path, ref::Bytes(text.begin(), text.end()));
}

ref::Bytes ReadFile(const fs::path& path) {
  const std::string text = Slurp(path);
  return ref::Bytes(text.begin(), text.end());
}

std::string Hex(unsigned char byte) {
  static const char* digits = "0123456789abcdef";
  std::string out = "0x";
  out += digits[byte >> 4];
  out += digits[byte & 0x0FU];
  return out;
}

std::string Describe(const ref::Bytes& bytes, uint64_t limit) {
  std::ostringstream out;
  out << bytes.size() << " байт:";
  for (uint64_t i = 0; i < bytes.size() && i < limit; ++i) {
    out << ' ' << Hex(bytes[static_cast<std::size_t>(i)]);
  }
  if (bytes.size() > limit) out << " ...";
  return out.str();
}

std::string PositionRole(uint32_t position) {
  if (position == 0) return "общая чётность";
  if ((position & (position - 1)) == 0) return "контрольный бит";
  return "бит данных";
}

::testing::AssertionResult BytesEqual(const ref::Bytes& actual, const ref::Bytes& expected) {
  if (actual == expected) return ::testing::AssertionSuccess();
  std::ostringstream out;
  if (actual.size() != expected.size()) {
    out << "длина " << actual.size() << ", ожидалось " << expected.size() << "; ";
  }
  for (std::size_t i = 0; i < actual.size() && i < expected.size(); ++i) {
    if (actual[i] == expected[i]) continue;
    out << "первое расхождение в байте " << i << ": " << Hex(actual[i]) << " вместо "
        << Hex(expected[i]);
    break;
  }
  out << "\n  получено: " << Describe(actual, 24);
  out << "\n  эталон:   " << Describe(expected, 24);
  return ::testing::AssertionFailure() << out.str();
}

::testing::AssertionResult BlockEqual(const ref::Bytes& actual, const ref::Bytes& expected,
                                      uint32_t code_bits) {
  if (actual == expected) return ::testing::AssertionSuccess();
  if (actual.size() != expected.size()) {
    return ::testing::AssertionFailure()
           << "длина блока " << actual.size() << " байт, ожидалось " << expected.size();
  }
  const ref::Bits got = ref::BitsOf(actual);
  const ref::Bits want = ref::BitsOf(expected);
  std::ostringstream out;
  out << "разошлись позиции:";
  for (uint32_t pos = 0; pos < code_bits; ++pos) {
    if (got[pos] == want[pos]) continue;
    out << " " << pos << " (" << PositionRole(pos) << ", получено " << int{got[pos]}
        << ", ожидалось " << int{want[pos]} << ")";
  }
  out << "\n  получено: " << Describe(actual, 24);
  out << "\n  эталон:   " << Describe(expected, 24);
  return ::testing::AssertionFailure() << out.str();
}

RunResult Run(const std::vector<std::string>& args, const fs::path& work_dir) {
  RunResult result;
  const fs::path out_path = work_dir / ".stdout";
  const fs::path err_path = work_dir / ".stderr";

  std::string command = "cd " + Quote(work_dir.string()) + " &&";
  for (const std::string& arg : args) command += " " + Quote(arg);
  command += " >" + Quote(out_path.string()) + " 2>" + Quote(err_path.string());
  result.command = command;

  const int status = std::system(command.c_str());
  result.exited_normally = status != -1;
  result.code = status == -1 ? -1 : (status >> 8) & 0xFF;
  result.out = Slurp(out_path);
  result.err = Slurp(err_path);
  fs::remove(out_path);
  fs::remove(err_path);
  return result;
}

void TempTest::SetUp() {
  const ::testing::TestInfo* info = ::testing::UnitTest::GetInstance()->current_test_info();
  std::string name = std::string(info->test_suite_name()) + "_" + info->name();
  for (char& symbol : name) {
    if (symbol == '/' || symbol == '.' || symbol == ' ') symbol = '_';
  }
  dir_ = fs::temp_directory_path() / ("hamarc_" + name);
  fs::remove_all(dir_);
  fs::create_directories(dir_);
  previous_ = fs::current_path();
  fs::current_path(dir_);
}

void TempTest::TearDown() {
  fs::current_path(previous_);
  fs::remove_all(dir_);
}

}  // namespace support
