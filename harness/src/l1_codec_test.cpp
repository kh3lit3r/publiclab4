// Слой L1: кодек Хэмминга целиком, через публичный интерфейс lib/hamming.h.
// Байты кодового слова сравниваются с независимым эталоном — проверка
// «закодировали и раскодировали обратно» пропустила бы парный баг в кодере и
// декодере.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "hamming.h"
#include "support.h"

namespace {

using hamarc::BitBlock;
using hamarc::DecodeResult;
using hamarc::HammingCodec;

BitBlock BlockOfBits(const ref::Bits& bits) {
  BitBlock block(bits.size());
  for (std::size_t pos = 0; pos < bits.size(); ++pos) block.SetBit(pos, bits[pos]);
  return block;
}

ref::Bits BitsOfBlock(const BitBlock& block) {
  ref::Bits bits;
  for (std::size_t pos = 0; pos < block.BitSize(); ++pos) bits.push_back(block.GetBit(pos));
  return bits;
}

ref::Bytes RawOf(const BitBlock& block) {
  return ref::Bytes(block.RawBytes().begin(), block.RawBytes().end());
}

std::string BitsText(const ref::Bits& bits) {
  std::ostringstream out;
  for (unsigned char bit : bits) out << int{bit};
  return out.str();
}

ref::Bits WordOf(uint64_t value, uint32_t data_bits) {
  ref::Bits bits(data_bits, 0);
  for (uint32_t i = 0; i < data_bits && i < 64; ++i) {
    bits[i] = static_cast<unsigned char>((value >> i) & 1U);
  }
  return bits;
}

const std::vector<uint32_t>& Sizes() {
  static const std::vector<uint32_t> sizes = {1, 2, 3, 4, 5, 6, 7, 8, 11, 12, 16, 26, 57, 120};
  return sizes;
}

}  // namespace

TEST(L1Codec, GeometryMatchesReference) {
  for (uint32_t data_bits = 1; data_bits <= 300; ++data_bits) {
    const HammingCodec codec(data_bits);
    const ref::Shape shape = ref::ShapeOf(data_bits);
    ASSERT_EQ(codec.CodeBits(), shape.code_bits)
        << "кодек на " << data_bits << " битов данных заявил длину слова " << codec.CodeBits()
        << ", эталон насчитал " << shape.code_bits;
    ASSERT_EQ(codec.EncodedByteSize(), shape.code_bytes)
        << "кодек на " << data_bits << " битов данных заявил " << codec.EncodedByteSize()
        << " байт на блок, эталон насчитал " << shape.code_bytes;
  }
}

TEST(L1Codec, EncodeMatchesReferenceByteForByte) {
  for (uint32_t data_bits : Sizes()) {
    const HammingCodec codec(data_bits);
    const ref::Shape shape = ref::ShapeOf(data_bits);
    const uint64_t total = uint64_t{1} << std::min<uint32_t>(data_bits, 13);
    for (uint64_t value : support::Pick(total, 8192, 96)) {
      const ref::Bits word = WordOf(value, data_bits);
      const ref::Bytes got = RawOf(codec.EncodeBlock(BlockOfBits(word)));
      ASSERT_TRUE(support::BlockEqual(got, ref::EncodeBlock(shape, word), shape.code_bits))
          << "кодирование блока разошлось с эталоном при " << data_bits << " битах данных, слово "
          << BitsText(word);
    }
  }
}

TEST(L1Codec, DecodeMatchesReferenceOnEverySingleError) {
  for (uint32_t data_bits : Sizes()) {
    const HammingCodec codec(data_bits);
    const ref::Shape shape = ref::ShapeOf(data_bits);
    for (uint64_t value : support::Pick(uint64_t{1} << std::min<uint32_t>(data_bits, 8), 16, 3)) {
      const ref::Bits word = WordOf(value, data_bits);
      const ref::Bytes clean = ref::EncodeBlock(shape, word);
      for (uint32_t pos = 0; pos < shape.code_bits; ++pos) {
        ref::Bytes broken = clean;
        support::FlipBit(broken, pos);
        BitBlock block(shape.code_bits);
        for (uint32_t i = 0; i < shape.code_bits; ++i) {
          block.SetBit(i, static_cast<uint8_t>((broken[i / 8] >> (i % 8)) & 1U));
        }
        const DecodeResult got = codec.DecodeBlock(block);
        const ref::Decoded want = ref::DecodeBlock(shape, broken);
        ASSERT_EQ(got.is_corrupted_, want.corrupted)
            << "декодер разошёлся с эталоном по признаку порчи (ошибка в позиции " << pos << ", "
            << data_bits << " битов данных)";
        ASSERT_EQ(got.was_corrected_, want.corrected)
            << "декодер разошёлся с эталоном по признаку исправления (ошибка в позиции " << pos
            << ", " << data_bits << " битов данных)";
        ASSERT_EQ(BitsText(BitsOfBlock(got.data_)), BitsText(want.data))
            << "декодер вернул не те данные (ошибка в позиции " << pos << ", " << data_bits
            << " битов данных)";
      }
    }
  }
}

TEST(L1Codec, DoubleErrorsAreReported) {
  for (uint32_t data_bits : {4u, 11u, 26u}) {
    const HammingCodec codec(data_bits);
    const ref::Shape shape = ref::ShapeOf(data_bits);
    const ref::Bits word = WordOf(0x3C5A, data_bits);
    const ref::Bytes clean = ref::EncodeBlock(shape, word);
    for (uint32_t first = 0; first < shape.code_bits; ++first) {
      for (uint32_t second = first + 1; second < shape.code_bits; ++second) {
        ref::Bytes broken = clean;
        support::FlipBit(broken, first);
        support::FlipBit(broken, second);
        BitBlock block(shape.code_bits);
        for (uint32_t i = 0; i < shape.code_bits; ++i) {
          block.SetBit(i, static_cast<uint8_t>((broken[i / 8] >> (i % 8)) & 1U));
        }
        ASSERT_TRUE(codec.DecodeBlock(block).is_corrupted_)
            << "две ошибки (позиции " << first << " и " << second << ", " << data_bits
            << " битов данных) обязаны быть замечены: код SECDED это умеет";
      }
    }
  }
}

TEST(L1Codec, DecodeOfCleanWordKeepsFlagsDown) {
  for (uint32_t data_bits : Sizes()) {
    const HammingCodec codec(data_bits);
    for (uint64_t value : support::Pick(uint64_t{1} << std::min<uint32_t>(data_bits, 12), 2048, 48)) {
      const ref::Bits word = WordOf(value, data_bits);
      const DecodeResult result = codec.DecodeBlock(codec.EncodeBlock(BlockOfBits(word)));
      ASSERT_FALSE(result.is_corrupted_)
          << "целое слово объявлено испорченным (" << data_bits << " битов данных)";
      ASSERT_FALSE(result.was_corrected_)
          << "на целом слове поднят признак исправления (" << data_bits << " битов данных)";
      ASSERT_EQ(BitsText(BitsOfBlock(result.data_)), BitsText(word))
          << "целое слово раскодировалось неверно (" << data_bits << " битов данных)";
    }
  }
}
