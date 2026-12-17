// Слой L0 для lib/hamming.cpp: каждая функция файла проверяется отдельно, чтобы
// в тексте упавшего теста стояло её имя.
//
// Файл лабы подключается прямо сюда директивой #include, а заголовок перед этим
// читается с подменённым словом private: иначе приватные методы HammingCodec
// (CalcParity, SetDataBits, CalcSyndrome, SECDED, ExtractData) и поля классов
// снаружи не видны. Подмена живёт только в этой единице трансляции, файлы лабы
// не меняются, раскладка объектов от смены доступа не зависит, поэтому
// библиотеки, собранные обычным образом, линкуются с этой программой как есть.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "support.h"

#define private public
#include "hamming.h"
#undef private

#include "hamming.cpp"  // NOLINT

namespace {

using hamarc::BitBlock;
using hamarc::DecodeResult;
using hamarc::HammingCodec;

// Биты блока как вектор значений — читать и печатать удобнее, чем байты.
ref::Bits BitsOfBlock(const BitBlock& block) {
  ref::Bits bits;
  for (std::size_t pos = 0; pos < block.BitSize(); ++pos) {
    bits.push_back(block.GetBit(pos));
  }
  return bits;
}

BitBlock BlockOfBits(const ref::Bits& bits) {
  BitBlock block(bits.size());
  for (std::size_t pos = 0; pos < bits.size(); ++pos) {
    block.SetBit(pos, bits[pos]);
  }
  return block;
}

ref::Bytes RawOf(const BitBlock& block) {
  const std::vector<uint8_t>& bytes = block.RawBytes();
  return ref::Bytes(bytes.begin(), bytes.end());
}

std::string BitsText(const ref::Bits& bits) {
  std::ostringstream out;
  for (unsigned char bit : bits) out << int{bit};
  return out.str();
}

// Информационное слово номер value для k битов, младший бит первым.
ref::Bits WordOf(uint64_t value, uint32_t data_bits) {
  ref::Bits bits(data_bits, 0);
  for (uint32_t i = 0; i < data_bits && i < 64; ++i) {
    bits[i] = static_cast<unsigned char>((value >> i) & 1U);
  }
  return bits;
}

// Независимо от лабы: сколько контрольных битов нужно для k информационных.
uint32_t ExpectedParityBits(uint32_t data_bits) {
  for (uint32_t r = 0; r < 40; ++r) {
    if ((uint64_t{1} << r) >= uint64_t{data_bits} + r + 1) return r;
  }
  return 40;
}

// Размеры, на которых гоняются переборы: маленькие целиком, большие выборочно.
const std::vector<uint32_t>& SmallSizes() {
  static const std::vector<uint32_t> sizes = {1, 2, 3, 4, 5, 6, 7};
  return sizes;
}

const std::vector<uint32_t>& WorkSizes() {
  static const std::vector<uint32_t> sizes = {1, 2, 3, 4, 5, 8, 11, 16, 26, 57};
  return sizes;
}

}  // namespace

// ---------------------------------------------------------------- BitBlock

TEST(L0Hamming_BitBlockCtor, SizeAndBytes) {
  for (std::size_t bit_size = 0; bit_size <= 129; ++bit_size) {
    const BitBlock block(bit_size);
    EXPECT_EQ(block.BitSize(), bit_size)
        << "конструктор BitBlock(" << bit_size << ") запомнил не тот размер";
    EXPECT_EQ(block.RawBytes().size(), (bit_size + 7) / 8)
        << "конструктор BitBlock(" << bit_size << ") выделил "
        << block.RawBytes().size() << " байт, ожидалось " << (bit_size + 7) / 8;
    for (std::size_t pos = 0; pos < bit_size; ++pos) {
      ASSERT_EQ(block.GetBit(pos), 0)
          << "конструктор BitBlock(" << bit_size << ") оставил бит " << pos << " не нулевым";
    }
  }
}

TEST(L0Hamming_BitBlockCtor, DefaultIsEmpty) {
  const BitBlock block;
  EXPECT_EQ(block.BitSize(), 0u) << "BitBlock по умолчанию должен быть пустым";
  EXPECT_TRUE(block.RawBytes().empty()) << "BitBlock по умолчанию не должен занимать байтов";
}

TEST(L0Hamming_GetBit, ReadsEveryPosition) {
  const std::size_t bit_size = 67;
  for (std::size_t pos = 0; pos < bit_size; ++pos) {
    BitBlock block(bit_size);
    block.RawBytes()[pos / 8] = static_cast<uint8_t>(1U << (pos % 8));
    for (std::size_t probe = 0; probe < bit_size; ++probe) {
      ASSERT_EQ(block.GetBit(probe), probe == pos ? 1 : 0)
          << "функция BitBlock::GetBit(" << probe << ") на блоке с единственным битом " << pos
          << " вернула не то значение";
    }
  }
}

TEST(L0Hamming_GetBit, ReadsHighBitsOfByte) {
  BitBlock block(16);
  block.RawBytes()[0] = 0x80;
  block.RawBytes()[1] = 0x01;
  EXPECT_EQ(block.GetBit(7), 1) << "функция BitBlock::GetBit(7) не видит старший бит байта 0";
  EXPECT_EQ(block.GetBit(8), 1) << "функция BitBlock::GetBit(8) не видит младший бит байта 1";
  EXPECT_EQ(block.GetBit(0), 0) << "функция BitBlock::GetBit(0) вернула лишнюю единицу";
}

TEST(L0Hamming_GetBit, OutOfRangeIsZero) {
  BitBlock block(9);
  for (uint8_t& byte : block.RawBytes()) byte = 0xFF;
  for (std::size_t pos = 9; pos < 40; ++pos) {
    ASSERT_EQ(block.GetBit(pos), 0)
        << "функция BitBlock::GetBit(" << pos << ") за пределами блока размера 9 должна давать 0";
  }
}

TEST(L0Hamming_SetBit, SingleOneOnZeroBackground) {
  const std::size_t bit_size = 67;
  for (std::size_t pos = 0; pos < bit_size; ++pos) {
    BitBlock block(bit_size);
    block.SetBit(pos, 1);
    for (std::size_t probe = 0; probe < bit_size; ++probe) {
      ASSERT_EQ(block.GetBit(probe), probe == pos ? 1 : 0)
          << "функция BitBlock::SetBit(" << pos << ", 1) задела бит " << probe;
    }
  }
}

TEST(L0Hamming_SetBit, SingleZeroOnOnesBackground) {
  const std::size_t bit_size = 67;
  for (std::size_t pos = 0; pos < bit_size; ++pos) {
    BitBlock block(bit_size);
    for (uint8_t& byte : block.RawBytes()) byte = 0xFF;
    block.SetBit(pos, 0);
    for (std::size_t probe = 0; probe < bit_size; ++probe) {
      ASSERT_EQ(block.GetBit(probe), probe == pos ? 0 : 1)
          << "функция BitBlock::SetBit(" << pos << ", 0) задела бит " << probe;
    }
  }
}

TEST(L0Hamming_SetBit, OnlyLowBitOfValueMatters) {
  for (uint32_t value = 0; value < 256; ++value) {
    BitBlock zeros(8);
    zeros.SetBit(3, static_cast<uint8_t>(value));
    ASSERT_EQ(zeros.GetBit(3), value % 2)
        << "функция BitBlock::SetBit(3, " << value << ") должна смотреть только на младший бит";

    BitBlock ones(8);
    ones.RawBytes()[0] = 0xFF;
    ones.SetBit(3, static_cast<uint8_t>(value));
    ASSERT_EQ(ones.GetBit(3), value % 2)
        << "функция BitBlock::SetBit(3, " << value << ") на единичном фоне ведёт себя иначе";
  }
}

TEST(L0Hamming_SetBit, OutOfRangeChangesNothing) {
  for (std::size_t pos = 9; pos < 40; ++pos) {
    BitBlock block(9);
    block.RawBytes()[0] = 0xA5;
    const ref::Bytes before = RawOf(block);
    block.SetBit(pos, 1);
    ASSERT_TRUE(support::BytesEqual(RawOf(block), before))
        << "функция BitBlock::SetBit(" << pos << ", 1) за пределами блока размера 9 что-то записала";
    block.SetBit(pos, 0);
    ASSERT_TRUE(support::BytesEqual(RawOf(block), before))
        << "функция BitBlock::SetBit(" << pos << ", 0) за пределами блока размера 9 что-то стёрла";
  }
}

TEST(L0Hamming_FlipBit, FlipsExactlyOneBit) {
  const std::size_t bit_size = 67;
  for (std::size_t pos = 0; pos < bit_size; ++pos) {
    BitBlock zeros(bit_size);
    zeros.FlipBit(pos);
    for (std::size_t probe = 0; probe < bit_size; ++probe) {
      ASSERT_EQ(zeros.GetBit(probe), probe == pos ? 1 : 0)
          << "функция BitBlock::FlipBit(" << pos << ") на нулевом фоне задела бит " << probe;
    }

    BitBlock ones(bit_size);
    for (uint8_t& byte : ones.RawBytes()) byte = 0xFF;
    ones.FlipBit(pos);
    for (std::size_t probe = 0; probe < bit_size; ++probe) {
      ASSERT_EQ(ones.GetBit(probe), probe == pos ? 0 : 1)
          << "функция BitBlock::FlipBit(" << pos << ") на единичном фоне задела бит " << probe;
    }
  }
}

TEST(L0Hamming_FlipBit, OutOfRangeChangesNothing) {
  for (std::size_t pos = 9; pos < 40; ++pos) {
    BitBlock block(9);
    block.RawBytes()[0] = 0x5A;
    const ref::Bytes before = RawOf(block);
    block.FlipBit(pos);
    ASSERT_TRUE(support::BytesEqual(RawOf(block), before))
        << "функция BitBlock::FlipBit(" << pos << ") за пределами блока размера 9 что-то изменила";
  }
}

// ------------------------------------------------------- HammingCodec::ctor

TEST(L0Hamming_CodecCtor, GeometryMatchesFormula) {
  for (uint32_t data_bits = 1; data_bits <= 200; ++data_bits) {
    const HammingCodec codec(data_bits);
    const uint32_t parity = ExpectedParityBits(data_bits);
    ASSERT_EQ(codec.parity_bits_, parity)
        << "конструктор HammingCodec(" << data_bits << ") насчитал " << codec.parity_bits_
        << " контрольных битов, ожидалось " << parity;
    ASSERT_EQ(codec.DataBits(), data_bits)
        << "конструктор HammingCodec(" << data_bits << ") не запомнил число битов данных";
    ASSERT_EQ(codec.CodeBits(), data_bits + parity + 1)
        << "конструктор HammingCodec(" << data_bits << ") насчитал длину кодового слова "
        << codec.CodeBits() << ", ожидалось " << data_bits + parity + 1;
    ASSERT_EQ(codec.EncodedByteSize(), (codec.CodeBits() + 7) / 8)
        << "функция HammingCodec::EncodedByteSize при " << data_bits << " битах данных вернула "
        << codec.EncodedByteSize();
  }
}

TEST(L0Hamming_CodecCtor, ZeroDataBitsGivesEmptyCodec) {
  const HammingCodec codec(0);
  EXPECT_EQ(codec.DataBits(), 0u) << "HammingCodec(0): DataBits должно быть 0";
  EXPECT_EQ(codec.CodeBits(), 0u) << "HammingCodec(0): CodeBits должно быть 0";
  EXPECT_EQ(codec.parity_bits_, 0u) << "HammingCodec(0): контрольных битов быть не должно";
  EXPECT_TRUE(codec.data_positions_.empty())
      << "HammingCodec(0): список позиций данных должен быть пуст";
}

TEST(L0Hamming_CodecCtor, DataPositionsAreNonPowersOfTwo) {
  for (uint32_t data_bits : WorkSizes()) {
    const HammingCodec codec(data_bits);
    const ref::Shape shape = ref::ShapeOf(data_bits);
    ASSERT_EQ(codec.data_positions_.size(), shape.data_positions.size())
        << "конструктор HammingCodec(" << data_bits << ") набрал "
        << codec.data_positions_.size() << " позиций данных, ожидалось "
        << shape.data_positions.size();
    for (std::size_t i = 0; i < shape.data_positions.size(); ++i) {
      ASSERT_EQ(codec.data_positions_[i], shape.data_positions[i])
          << "конструктор HammingCodec(" << data_bits << "): позиция данных номер " << i
          << " равна " << codec.data_positions_[i] << ", ожидалось " << shape.data_positions[i]
          << " (позиции — это все номера от 1 до CodeBits-1, кроме степеней двойки)";
    }
  }
}

// ------------------------------------------------------------- CalcParity

TEST(L0Hamming_CalcParity, MatchesDirectCount) {
  const HammingCodec codec(11);
  for (uint64_t value : support::Pick(1024, 1024, 48)) {
    BitBlock block(codec.CodeBits());
    for (std::size_t pos = 0; pos < codec.CodeBits(); ++pos) {
      block.SetBit(pos, static_cast<uint8_t>((value >> (pos % 10)) & 1U));
    }
    const ref::Bits bits = BitsOfBlock(block);
    for (uint32_t k = 0; k < codec.parity_bits_; ++k) {
      const std::size_t p_pos = std::size_t{1} << k;
      unsigned char expected = 0;
      for (std::size_t pos = 1; pos < codec.CodeBits(); ++pos) {
        if ((pos & p_pos) != 0) expected ^= bits[pos];
      }
      ASSERT_EQ(codec.CalcParity(block, p_pos, 1, codec.CodeBits()), expected)
          << "функция HammingCodec::CalcParity(код, " << p_pos << ", 1, " << codec.CodeBits()
          << ") на слове " << BitsText(bits) << " вернула не ту чётность";
    }
  }
}

TEST(L0Hamming_CalcParity, ZeroMaskCountsEveryPosition) {
  const HammingCodec codec(11);
  for (uint64_t value : support::Pick(1024, 1024, 48)) {
    BitBlock block(codec.CodeBits());
    for (std::size_t pos = 0; pos < codec.CodeBits(); ++pos) {
      block.SetBit(pos, static_cast<uint8_t>((value >> (pos % 10)) & 1U));
    }
    const ref::Bits bits = BitsOfBlock(block);
    unsigned char all = 0;
    for (unsigned char bit : bits) all ^= bit;
    unsigned char without_zero = all ^ bits[0];
    ASSERT_EQ(codec.CalcParity(block, 0, 0, codec.CodeBits()), all)
        << "функция HammingCodec::CalcParity(код, 0, 0, " << codec.CodeBits()
        << ") должна сложить по модулю 2 все биты слова " << BitsText(bits);
    ASSERT_EQ(codec.CalcParity(block, 0, 1, codec.CodeBits()), without_zero)
        << "функция HammingCodec::CalcParity(код, 0, 1, " << codec.CodeBits()
        << ") должна сложить все биты слова " << BitsText(bits) << ", кроме нулевого";
  }
}

TEST(L0Hamming_CalcParity, RangeEndsAreHonoured) {
  const HammingCodec codec(11);
  BitBlock block(codec.CodeBits());
  for (std::size_t pos = 0; pos < codec.CodeBits(); ++pos) block.SetBit(pos, 1);
  for (std::size_t start = 0; start < codec.CodeBits(); ++start) {
    for (std::size_t end = start; end <= codec.CodeBits(); ++end) {
      const unsigned char expected = static_cast<unsigned char>((end - start) % 2);
      ASSERT_EQ(codec.CalcParity(block, 0, start, end), expected)
          << "функция HammingCodec::CalcParity(единицы, 0, " << start << ", " << end
          << ") должна считать ровно " << (end - start)
          << " позиций: начало включается, конец — нет";
    }
  }
}

// ------------------------------------------------------------ SetDataBits

TEST(L0Hamming_SetDataBits, PutsDataOnDataPositions) {
  for (uint32_t data_bits : SmallSizes()) {
    const HammingCodec codec(data_bits);
    const ref::Shape shape = ref::ShapeOf(data_bits);
    for (uint64_t value = 0; value < (uint64_t{1} << data_bits); ++value) {
      const ref::Bits word = WordOf(value, data_bits);
      const BitBlock code = codec.SetDataBits(BlockOfBits(word));
      ASSERT_EQ(code.BitSize(), codec.CodeBits())
          << "функция HammingCodec::SetDataBits вернула блок длиной " << code.BitSize()
          << ", ожидалось " << codec.CodeBits();
      for (std::size_t pos = 0; pos < codec.CodeBits(); ++pos) {
        unsigned char expected = 0;
        for (std::size_t i = 0; i < shape.data_positions.size(); ++i) {
          if (shape.data_positions[i] == pos) expected = word[i];
        }
        ASSERT_EQ(code.GetBit(pos), expected)
            << "функция HammingCodec::SetDataBits при " << data_bits << " битах данных и слове "
            << BitsText(word) << " поставила в позицию " << pos << " ("
            << support::PositionRole(static_cast<uint32_t>(pos)) << ") не то значение";
      }
    }
  }
}

// ----------------------------------------------------------- CalcSyndrome

TEST(L0Hamming_CalcSyndrome, ZeroOnCleanCodeword) {
  for (uint32_t data_bits : WorkSizes()) {
    const HammingCodec codec(data_bits);
    for (uint64_t value : support::Pick(uint64_t{1} << std::min<uint32_t>(data_bits, 10), 64, 8)) {
      const BitBlock code = codec.EncodeBlock(BlockOfBits(WordOf(value, data_bits)));
      ASSERT_EQ(codec.CalcSyndrome(code), 0u)
          << "функция HammingCodec::CalcSyndrome на неиспорченном слове (" << data_bits
          << " битов данных, слово " << value << ") обязана дать 0";
    }
  }
}

TEST(L0Hamming_CalcSyndrome, EqualsPositionOfSingleError) {
  for (uint32_t data_bits : WorkSizes()) {
    const HammingCodec codec(data_bits);
    const BitBlock clean = codec.EncodeBlock(BlockOfBits(WordOf(0x2D5B7, data_bits)));
    for (std::size_t pos = 1; pos < codec.CodeBits(); ++pos) {
      BitBlock broken = clean;
      broken.FlipBit(pos);
      ASSERT_EQ(codec.CalcSyndrome(broken), pos)
          << "функция HammingCodec::CalcSyndrome при одиночной ошибке в позиции " << pos
          << " (" << support::PositionRole(static_cast<uint32_t>(pos)) << ", " << data_bits
          << " битов данных) обязана вернуть номер этой позиции";
    }
    BitBlock overall_broken = clean;
    overall_broken.FlipBit(0);
    ASSERT_EQ(codec.CalcSyndrome(overall_broken), 0u)
        << "функция HammingCodec::CalcSyndrome не должна учитывать нулевую позицию (" << data_bits
        << " битов данных)";
  }
}

// ----------------------------------------------------------------- SECDED

TEST(L0Hamming_SECDED, FullTruthTable) {
  for (uint32_t data_bits : {2u, 4u, 11u}) {
    const HammingCodec codec(data_bits);
    const std::size_t syndrome_limit = std::size_t{1} << codec.parity_bits_;
    for (std::size_t syndrome = 0; syndrome < syndrome_limit; ++syndrome) {
      for (uint8_t overall = 0; overall < 2; ++overall) {
        BitBlock code(codec.CodeBits());
        const ref::Bytes before = RawOf(code);
        const bool ok = codec.SECDED(code, syndrome, overall);
        const ref::Bits after = BitsOfBlock(code);

        bool expected_ok = false;
        std::size_t expected_flip = codec.CodeBits();
        if (overall != 0) {
          if (syndrome == 0) {
            expected_ok = true;
            expected_flip = 0;
          } else if (syndrome < codec.CodeBits()) {
            expected_ok = true;
            expected_flip = syndrome;
          }
        } else {
          expected_ok = (syndrome == 0);
        }

        ASSERT_EQ(ok, expected_ok)
            << "функция HammingCodec::SECDED(код, синдром=" << syndrome
            << ", общая чётность=" << int{overall} << ") при " << data_bits
            << " битах данных вернула " << (ok ? "true" : "false") << ", ожидалось "
            << (expected_ok ? "true" : "false")
            << " (синдром без нарушенной общей чётности — двойная ошибка, её исправить нельзя)";
        const std::string should =
            expected_flip < codec.CodeBits()
                ? "перевернуть ровно бит " + std::to_string(expected_flip)
                : std::string("не трогать блок вовсе");
        for (std::size_t pos = 0; pos < codec.CodeBits(); ++pos) {
          ASSERT_EQ(after[pos], pos == expected_flip ? 1 : 0)
              << "функция HammingCodec::SECDED(код, синдром=" << syndrome
              << ", общая чётность=" << int{overall} << ") при " << data_bits
              << " битах данных "
              << (after[pos] != 0 ? "перевернула лишний бит " : "не перевернула бит ") << pos
              << ", а должна была " << should;
        }
        EXPECT_EQ(before.size(), RawOf(code).size())
            << "функция HammingCodec::SECDED поменяла длину блока";
      }
    }
  }
}

// ------------------------------------------------------------ ExtractData

TEST(L0Hamming_ExtractData, ReadsDataPositionsBack) {
  for (uint32_t data_bits : SmallSizes()) {
    const HammingCodec codec(data_bits);
    for (uint64_t value = 0; value < (uint64_t{1} << data_bits); ++value) {
      const ref::Bits word = WordOf(value, data_bits);
      BitBlock code(codec.CodeBits());
      for (std::size_t pos = 1; pos < codec.CodeBits(); ++pos) code.SetBit(pos, 1);
      for (std::size_t i = 0; i < codec.data_positions_.size(); ++i) {
        code.SetBit(codec.data_positions_[i], word[i]);
      }
      const BitBlock data = codec.ExtractData(code);
      ASSERT_EQ(data.BitSize(), data_bits)
          << "функция HammingCodec::ExtractData вернула блок длиной " << data.BitSize()
          << ", ожидалось " << data_bits;
      ASSERT_EQ(BitsText(BitsOfBlock(data)), BitsText(word))
          << "функция HammingCodec::ExtractData при " << data_bits
          << " битах данных собрала не то слово (контрольные позиции заполнены единицами, "
             "их в данные попадать не должно)";
    }
  }
}

// ----------------------------------------------------------- EncodeBlock

TEST(L0Hamming_EncodeBlock, MatchesReferenceExhaustively) {
  for (uint32_t data_bits : SmallSizes()) {
    const HammingCodec codec(data_bits);
    const ref::Shape shape = ref::ShapeOf(data_bits);
    for (uint64_t value = 0; value < (uint64_t{1} << data_bits); ++value) {
      const ref::Bits word = WordOf(value, data_bits);
      const BitBlock code = codec.EncodeBlock(BlockOfBits(word));
      ASSERT_TRUE(support::BlockEqual(RawOf(code), ref::EncodeBlock(shape, word), shape.code_bits))
          << "функция HammingCodec::EncodeBlock при " << data_bits << " битах данных и слове "
          << BitsText(word) << " разошлась с эталоном";
    }
  }
}

TEST(L0Hamming_EncodeBlock, MatchesReferenceOnWorkSizes) {
  for (uint32_t data_bits : WorkSizes()) {
    const HammingCodec codec(data_bits);
    const ref::Shape shape = ref::ShapeOf(data_bits);
    for (uint64_t value : support::Pick(uint64_t{1} << std::min<uint32_t>(data_bits, 12), 4096, 64)) {
      const ref::Bits word = WordOf(value, data_bits);
      const BitBlock code = codec.EncodeBlock(BlockOfBits(word));
      ASSERT_TRUE(support::BlockEqual(RawOf(code), ref::EncodeBlock(shape, word), shape.code_bits))
          << "функция HammingCodec::EncodeBlock при " << data_bits << " битах данных и слове "
          << BitsText(word) << " разошлась с эталоном";
    }
  }
}

TEST(L0Hamming_EncodeBlock, ResultHasZeroSyndromeAndEvenParity) {
  for (uint32_t data_bits : WorkSizes()) {
    const HammingCodec codec(data_bits);
    for (uint64_t value : support::Pick(uint64_t{1} << std::min<uint32_t>(data_bits, 10), 256, 16)) {
      const BitBlock code = codec.EncodeBlock(BlockOfBits(WordOf(value, data_bits)));
      ASSERT_EQ(codec.CalcSyndrome(code), 0u)
          << "функция HammingCodec::EncodeBlock оставила ненулевой синдром (" << data_bits
          << " битов данных, слово " << value << ")";
      ASSERT_EQ(codec.CalcParity(code, 0, 0, codec.CodeBits()), 0)
          << "функция HammingCodec::EncodeBlock оставила нечётное число единиц (" << data_bits
          << " битов данных, слово " << value << "): нулевой бит должен это выравнивать";
    }
  }
}

// ----------------------------------------------------------- DecodeBlock

TEST(L0Hamming_DecodeBlock, CleanWordDecodesBack) {
  for (uint32_t data_bits : WorkSizes()) {
    const HammingCodec codec(data_bits);
    for (uint64_t value : support::Pick(uint64_t{1} << std::min<uint32_t>(data_bits, 12), 4096, 64)) {
      const ref::Bits word = WordOf(value, data_bits);
      const DecodeResult result = codec.DecodeBlock(codec.EncodeBlock(BlockOfBits(word)));
      ASSERT_FALSE(result.is_corrupted_)
          << "функция HammingCodec::DecodeBlock назвала испорченным целое слово " << BitsText(word)
          << " (" << data_bits << " битов данных)";
      ASSERT_FALSE(result.was_corrected_)
          << "функция HammingCodec::DecodeBlock сообщила об исправлении там, где ошибок не было ("
          << data_bits << " битов данных, слово " << BitsText(word) << ")";
      ASSERT_EQ(BitsText(BitsOfBlock(result.data_)), BitsText(word))
          << "функция HammingCodec::DecodeBlock вернула не то слово (" << data_bits
          << " битов данных)";
    }
  }
}

TEST(L0Hamming_DecodeBlock, CorrectsEverySingleError) {
  for (uint32_t data_bits : WorkSizes()) {
    const HammingCodec codec(data_bits);
    for (uint64_t value : support::Pick(uint64_t{1} << std::min<uint32_t>(data_bits, 8), 32, 4)) {
      const ref::Bits word = WordOf(value, data_bits);
      const BitBlock clean = codec.EncodeBlock(BlockOfBits(word));
      for (std::size_t pos = 0; pos < codec.CodeBits(); ++pos) {
        BitBlock broken = clean;
        broken.FlipBit(pos);
        const DecodeResult result = codec.DecodeBlock(broken);
        ASSERT_FALSE(result.is_corrupted_)
            << "функция HammingCodec::DecodeBlock не справилась с одиночной ошибкой в позиции "
            << pos << " (" << support::PositionRole(static_cast<uint32_t>(pos)) << ", "
            << data_bits << " битов данных, слово " << BitsText(word) << ")";
        ASSERT_TRUE(result.was_corrected_)
            << "функция HammingCodec::DecodeBlock не отметила исправление ошибки в позиции " << pos
            << " (" << data_bits << " битов данных)";
        ASSERT_EQ(BitsText(BitsOfBlock(result.data_)), BitsText(word))
            << "функция HammingCodec::DecodeBlock после ошибки в позиции " << pos << " ("
            << support::PositionRole(static_cast<uint32_t>(pos)) << ", " << data_bits
            << " битов данных) вернула не то слово";
      }
    }
  }
}

TEST(L0Hamming_DecodeBlock, ReportsEveryDoubleError) {
  for (uint32_t data_bits : {1u, 2u, 3u, 4u, 5u, 11u}) {
    const HammingCodec codec(data_bits);
    const BitBlock clean = codec.EncodeBlock(BlockOfBits(WordOf(0x5A3, data_bits)));
    for (std::size_t first = 0; first < codec.CodeBits(); ++first) {
      for (std::size_t second = first + 1; second < codec.CodeBits(); ++second) {
        BitBlock broken = clean;
        broken.FlipBit(first);
        broken.FlipBit(second);
        const DecodeResult result = codec.DecodeBlock(broken);
        ASSERT_TRUE(result.is_corrupted_)
            << "функция HammingCodec::DecodeBlock обязана сообщить о двойной ошибке (позиции "
            << first << " и " << second << ", " << data_bits
            << " битов данных), а она молча вернула данные";
        ASSERT_EQ(result.data_.BitSize(), 0u)
            << "функция HammingCodec::DecodeBlock при двойной ошибке не должна отдавать данные";
      }
    }
  }
}

TEST(L0Hamming_DecodeBlock, DoesNotTouchCallerBlock) {
  const HammingCodec codec(11);
  BitBlock code = codec.EncodeBlock(BlockOfBits(WordOf(0x2AB, 11)));
  code.FlipBit(5);
  const ref::Bytes before = RawOf(code);
  codec.DecodeBlock(code);
  EXPECT_TRUE(support::BytesEqual(RawOf(code), before))
      << "функция HammingCodec::DecodeBlock получает блок по значению и не должна править чужой";
}
