// Слой L0 для lib/hamming_stream.cpp: по одной функции потока блоков.
//
// Файл лабы подключается сюда директивой #include, заголовки перед этим
// читаются с подменённым словом private: внутренние шаги (AppendByte,
// EncodeAvailableBlock, WriteEncodedBlock, ReadEncodedBlock,
// DecodeAndAppendBlock) и счётчики иначе снаружи не видны. Эта программа
// линкуется с библиотекой из hamming.cpp, но не из hamming_stream.cpp: иначе
// символы подключённого файла задвоились бы.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "support.h"

#define private public
#include "hamming.h"
#include "hamming_stream.h"
#undef private

#include "hamming_stream.cpp"  // NOLINT

namespace {

using hamarc::BitBlock;
using hamarc::HammingCodec;
using hamarc::HammingDecoder;
using hamarc::HammingEncoder;

ref::Bytes BytesOfText(const std::string& text) {
  return ref::Bytes(text.begin(), text.end());
}

std::string TextOfBytes(const ref::Bytes& bytes) {
  return std::string(bytes.begin(), bytes.end());
}

ref::Bits BitsOfBlock(const BitBlock& block) {
  ref::Bits bits;
  for (std::size_t pos = 0; pos < block.BitSize(); ++pos) bits.push_back(block.GetBit(pos));
  return bits;
}

std::string BitsText(const ref::Bits& bits) {
  std::ostringstream out;
  for (unsigned char bit : bits) out << int{bit};
  return out.str();
}

ref::Bytes Encoded(uint32_t data_bits, const ref::Bytes& payload) {
  std::ostringstream out;
  HammingEncoder encoder(out, data_bits);
  encoder.WriteBytes(reinterpret_cast<const char*>(payload.data()), payload.size());
  encoder.Finish();
  return BytesOfText(out.str());
}

ref::Bytes Decoded(uint32_t data_bits, const ref::Bytes& stream, std::size_t want, bool& ok) {
  std::istringstream in(TextOfBytes(stream));
  HammingDecoder decoder(in, stream.size(), data_bits);
  std::string buffer(want, '\0');
  ok = decoder.ReadBytes(buffer.data(), buffer.size());
  return BytesOfText(buffer);
}

const std::vector<uint32_t>& WorkSizes() {
  static const std::vector<uint32_t> sizes = {1, 2, 3, 4, 5, 8, 11, 16, 26, 57};
  return sizes;
}

}  // namespace

// --------------------------------------------------------- HammingEncoder

TEST(L0Stream_EncoderCtor, StartsEmpty) {
  for (uint32_t data_bits : WorkSizes()) {
    std::ostringstream out;
    const HammingEncoder encoder(out, data_bits);
    ASSERT_EQ(encoder.codec_.DataBits(), data_bits)
        << "конструктор HammingEncoder передал кодеку не то число битов данных";
    ASSERT_EQ(encoder.data_block_.BitSize(), data_bits)
        << "конструктор HammingEncoder завёл буфер блока длиной "
        << encoder.data_block_.BitSize() << " битов, ожидалось " << data_bits;
    ASSERT_EQ(encoder.bit_count_, 0u) << "конструктор HammingEncoder начал не с нуля битов";
    ASSERT_EQ(encoder.GetEncodedBytes(), 0u)
        << "функция HammingEncoder::GetEncodedBytes до записи обязана давать 0";
    ASSERT_TRUE(out.str().empty()) << "конструктор HammingEncoder уже что-то записал в поток";
  }
}

TEST(L0Stream_WriteEncodedBlock, WritesBytesAndCountsThem) {
  std::ostringstream out;
  HammingEncoder encoder(out, 11);
  BitBlock block(16);
  block.RawBytes()[0] = 0x3C;
  block.RawBytes()[1] = 0xA5;
  encoder.WriteEncodedBlock(block);
  EXPECT_TRUE(support::BytesEqual(BytesOfText(out.str()), ref::Bytes{0x3C, 0xA5}))
      << "функция HammingEncoder::WriteEncodedBlock записала не байты блока";
  EXPECT_EQ(encoder.GetEncodedBytes(), 2u)
      << "функция HammingEncoder::WriteEncodedBlock насчитала " << encoder.GetEncodedBytes()
      << " записанных байт, ожидалось 2";
  encoder.WriteEncodedBlock(block);
  EXPECT_EQ(encoder.GetEncodedBytes(), 4u)
      << "функция HammingEncoder::WriteEncodedBlock не накапливает счётчик";
  EXPECT_EQ(out.str().size(), 4u)
      << "функция HammingEncoder::WriteEncodedBlock должна дописывать, а не перезаписывать";
}

TEST(L0Stream_AppendByte, FillsBlockLowBitFirst) {
  for (uint32_t value = 0; value < 256; ++value) {
    std::ostringstream out;
    HammingEncoder encoder(out, 11);
    encoder.AppendByte(static_cast<uint8_t>(value));
    ASSERT_EQ(encoder.bit_count_, 8u)
        << "функция HammingEncoder::AppendByte должна класть ровно 8 битов";
    ASSERT_TRUE(out.str().empty())
        << "функция HammingEncoder::AppendByte записала блок раньше времени: 8 битов из 11";
    for (std::size_t i = 0; i < 8; ++i) {
      ASSERT_EQ(encoder.data_block_.GetBit(i), (value >> i) & 1U)
          << "функция HammingEncoder::AppendByte(" << support::Hex(static_cast<unsigned char>(value))
          << ") положила бит " << i << " не туда: байт разбирается с младшего бита";
    }
    for (std::size_t i = 8; i < 11; ++i) {
      ASSERT_EQ(encoder.data_block_.GetBit(i), 0)
          << "функция HammingEncoder::AppendByte залезла в бит " << i;
    }
  }
}

TEST(L0Stream_AppendByte, FlushesExactlyOnBlockBoundary) {
  std::ostringstream out;
  HammingEncoder encoder(out, 11);
  encoder.AppendByte(0xB7);
  encoder.AppendByte(0x4D);
  EXPECT_EQ(out.str().size(), 2u)
      << "функция HammingEncoder::AppendByte должна записать блок ровно в момент, когда набралось "
         "11 битов (после двух байтов это один блок и 5 битов в остатке)";
  EXPECT_EQ(encoder.bit_count_, 5u)
      << "функция HammingEncoder::AppendByte оставила в буфере " << encoder.bit_count_
      << " битов, ожидалось 5";
  const uint32_t pair = 0xB7U | (0x4DU << 8);
  for (std::size_t i = 0; i < 5; ++i) {
    EXPECT_EQ(encoder.data_block_.GetBit(i), (pair >> (11 + i)) & 1U)
        << "функция HammingEncoder::AppendByte перенесла в новый блок не тот остаток (бит " << i
        << ")";
  }
}

TEST(L0Stream_EncodeAvailableBlock, WritesCodeWordAndResetsBuffer) {
  std::ostringstream out;
  HammingEncoder encoder(out, 11);
  for (std::size_t i = 0; i < 11; ++i) encoder.data_block_.SetBit(i, static_cast<uint8_t>(i % 3 == 0));
  encoder.bit_count_ = 11;
  const ref::Bits word = BitsOfBlock(encoder.data_block_);
  encoder.EncodeAvailableBlock();

  EXPECT_TRUE(support::BlockEqual(BytesOfText(out.str()), ref::EncodeBlock(ref::ShapeOf(11), word), 16))
      << "функция HammingEncoder::EncodeAvailableBlock записала не кодовое слово блока "
      << BitsText(word);
  EXPECT_EQ(encoder.bit_count_, 0u)
      << "функция HammingEncoder::EncodeAvailableBlock не обнулила счётчик битов";
  EXPECT_EQ(encoder.data_block_.BitSize(), 11u)
      << "функция HammingEncoder::EncodeAvailableBlock завела новый блок не того размера";
  for (std::size_t i = 0; i < 11; ++i) {
    EXPECT_EQ(encoder.data_block_.GetBit(i), 0)
        << "функция HammingEncoder::EncodeAvailableBlock не очистила буфер: бит " << i
        << " остался от прошлого блока";
  }
}

TEST(L0Stream_WriteBytes, IgnoresEmptyInput) {
  std::ostringstream out;
  HammingEncoder encoder(out, 11);
  encoder.WriteBytes(nullptr, 7);
  encoder.WriteBytes("abc", 0);
  EXPECT_TRUE(out.str().empty())
      << "функция HammingEncoder::WriteBytes на пустом входе ничего писать не должна";
  EXPECT_EQ(encoder.bit_count_, 0u)
      << "функция HammingEncoder::WriteBytes на пустом входе не должна трогать счётчик";
  EXPECT_EQ(encoder.GetEncodedBytes(), 0u)
      << "функция HammingEncoder::WriteBytes на пустом входе не должна трогать счётчик байтов";
}

TEST(L0Stream_WriteBytes, MatchesReferenceStream) {
  for (uint32_t data_bits : WorkSizes()) {
    for (uint64_t size : {uint64_t{1}, uint64_t{2}, uint64_t{7}, uint64_t{11},
                          support::Scale(300, 40)}) {
      const ref::Bytes payload = support::Pattern(size, static_cast<uint32_t>(size + data_bits));
      ASSERT_TRUE(support::BytesEqual(Encoded(data_bits, payload),
                                      ref::EncodeStream(data_bits, payload)))
          << "функция HammingEncoder::WriteBytes при " << data_bits << " битах данных и "
          << payload.size() << " байтах входа разошлась с эталоном";
    }
  }
}

TEST(L0Stream_Finish, PadsTailWithZeros) {
  std::ostringstream out;
  HammingEncoder encoder(out, 11);
  encoder.WriteBytes("A", 1);
  EXPECT_TRUE(out.str().empty()) << "до Finish неполный блок записываться не должен";
  encoder.Finish();
  ref::Bits word(11, 0);
  for (std::size_t i = 0; i < 8; ++i) word[i] = static_cast<unsigned char>(('A' >> i) & 1);
  EXPECT_TRUE(support::BlockEqual(BytesOfText(out.str()), ref::EncodeBlock(ref::ShapeOf(11), word), 16))
      << "функция HammingEncoder::Finish обязана дописать неполный блок, добив его нулями";
}

TEST(L0Stream_Finish, WritesNothingWhenBufferEmpty) {
  std::ostringstream empty_out;
  HammingEncoder empty(empty_out, 11);
  empty.Finish();
  EXPECT_TRUE(empty_out.str().empty())
      << "функция HammingEncoder::Finish без данных писать ничего не должна";

  std::ostringstream aligned_out;
  HammingEncoder aligned(aligned_out, 8);
  aligned.WriteBytes("xy", 2);
  const std::size_t before = aligned_out.str().size();
  aligned.Finish();
  EXPECT_EQ(aligned_out.str().size(), before)
      << "функция HammingEncoder::Finish на ровной границе блока дописала лишний блок";
  EXPECT_EQ(before, 4u) << "два байта по 8 битов данных — это два блока по 2 байта";
}

TEST(L0Stream_GetEncodedBytes, EqualsStreamSize) {
  for (uint32_t data_bits : WorkSizes()) {
    std::ostringstream out;
    HammingEncoder encoder(out, data_bits);
    const ref::Bytes payload = support::Pattern(support::Scale(129, 33), data_bits);
    encoder.WriteBytes(reinterpret_cast<const char*>(payload.data()), payload.size());
    encoder.Finish();
    ASSERT_EQ(encoder.GetEncodedBytes(), out.str().size())
        << "функция HammingEncoder::GetEncodedBytes разошлась с тем, что реально легло в поток ("
        << data_bits << " битов данных)";
    ASSERT_EQ(encoder.GetEncodedBytes(), ref::EncodedSize(payload.size(), data_bits))
        << "функция HammingEncoder::GetEncodedBytes при " << data_bits << " битах данных и "
        << payload.size() << " байтах входа насчитала не тот размер";
  }
}

// --------------------------------------------------------- HammingDecoder

TEST(L0Stream_DecoderCtor, StartsEmpty) {
  std::istringstream in("");
  const HammingDecoder decoder(in, 48, 11);
  EXPECT_EQ(decoder.remaining_bytes_, 48u)
      << "конструктор HammingDecoder не запомнил размер закодированных данных";
  EXPECT_EQ(decoder.codec_.DataBits(), 11u)
      << "конструктор HammingDecoder передал кодеку не то число битов данных";
  EXPECT_EQ(decoder.bit_pos_, 0u) << "конструктор HammingDecoder начал не с нуля";
  EXPECT_EQ(decoder.decoded_block_.BitSize(), 0u)
      << "конструктор HammingDecoder должен оставить буфер пустым, чтобы первый же запрос прочитал "
         "блок из потока";
}

TEST(L0Stream_ReadEncodedBlock, ReadsOneBlockAndSpendsBudget) {
  const ref::Bytes payload = support::Pattern(8, 3);
  const ref::Bytes stream = ref::EncodeStream(11, payload);
  std::istringstream in(TextOfBytes(stream));
  HammingDecoder decoder(in, stream.size(), 11);

  BitBlock code;
  ASSERT_TRUE(decoder.ReadEncodedBlock(code))
      << "функция HammingDecoder::ReadEncodedBlock не прочитала первый блок";
  EXPECT_EQ(code.BitSize(), 16u)
      << "функция HammingDecoder::ReadEncodedBlock вернула блок длиной " << code.BitSize()
      << " битов, ожидалось 16";
  EXPECT_TRUE(support::BytesEqual(ref::Bytes(code.RawBytes().begin(), code.RawBytes().end()),
                                  ref::Bytes(stream.begin(), stream.begin() + 2)))
      << "функция HammingDecoder::ReadEncodedBlock прочитала не те байты";
  EXPECT_EQ(decoder.remaining_bytes_, stream.size() - 2)
      << "функция HammingDecoder::ReadEncodedBlock списала из остатка не 2 байта";
}

TEST(L0Stream_ReadEncodedBlock, RefusesWhenBudgetTooSmall) {
  const ref::Bytes stream = ref::EncodeStream(11, support::Pattern(8, 4));
  for (uint64_t budget = 0; budget < 2; ++budget) {
    std::istringstream in(TextOfBytes(stream));
    HammingDecoder decoder(in, budget, 11);
    BitBlock code;
    ASSERT_FALSE(decoder.ReadEncodedBlock(code))
        << "функция HammingDecoder::ReadEncodedBlock при остатке " << budget
        << " байт обязана отказаться: блок занимает 2 байта";
    ASSERT_EQ(decoder.remaining_bytes_, budget)
        << "функция HammingDecoder::ReadEncodedBlock при отказе не должна трогать остаток";
  }
}

TEST(L0Stream_ReadEncodedBlock, RefusesOnTruncatedStream) {
  const ref::Bytes stream = ref::EncodeStream(11, support::Pattern(8, 5));
  std::istringstream in(TextOfBytes(ref::Bytes(stream.begin(), stream.begin() + 1)));
  HammingDecoder decoder(in, stream.size(), 11);
  BitBlock code;
  EXPECT_FALSE(decoder.ReadEncodedBlock(code))
      << "функция HammingDecoder::ReadEncodedBlock обязана заметить, что в потоке байтов меньше, "
         "чем обещал заголовок";
}

TEST(L0Stream_DecodeAndAppendBlock, FillsBufferAndRewindsPosition) {
  const ref::Bytes payload = support::Pattern(8, 6);
  const ref::Bytes stream = ref::EncodeStream(11, payload);
  std::istringstream in(TextOfBytes(stream));
  HammingDecoder decoder(in, stream.size(), 11);
  decoder.bit_pos_ = 7;

  ASSERT_TRUE(decoder.DecodeAndAppendBlock())
      << "функция HammingDecoder::DecodeAndAppendBlock не разобрала целый блок";
  EXPECT_EQ(decoder.bit_pos_, 0u)
      << "функция HammingDecoder::DecodeAndAppendBlock обязана сбросить позицию чтения на начало "
         "нового блока";
  EXPECT_EQ(decoder.decoded_block_.BitSize(), 11u)
      << "функция HammingDecoder::DecodeAndAppendBlock положила в буфер блок длиной "
      << decoder.decoded_block_.BitSize() << " битов, ожидалось 11";
  const ref::Bits expected = ref::DecodeBlock(ref::ShapeOf(11),
                                              ref::Bytes(stream.begin(), stream.begin() + 2)).data;
  EXPECT_EQ(BitsText(BitsOfBlock(decoder.decoded_block_)), BitsText(expected))
      << "функция HammingDecoder::DecodeAndAppendBlock положила в буфер не те биты";
}

TEST(L0Stream_DecodeAndAppendBlock, RefusesBrokenBlock) {
  ref::Bytes stream = ref::EncodeStream(11, support::Pattern(8, 7));
  support::FlipBit(stream, 0);
  support::FlipBit(stream, 5);
  std::istringstream in(TextOfBytes(stream));
  HammingDecoder decoder(in, stream.size(), 11);
  EXPECT_FALSE(decoder.DecodeAndAppendBlock())
      << "функция HammingDecoder::DecodeAndAppendBlock обязана передать наверх отказ кодека: в "
         "первом блоке две ошибки";
}

TEST(L0Stream_ReadBytes, HandlesDegenerateArguments) {
  const ref::Bytes stream = ref::EncodeStream(11, support::Pattern(4, 8));
  std::istringstream in(TextOfBytes(stream));
  HammingDecoder decoder(in, stream.size(), 11);
  char buffer[4] = {};
  EXPECT_TRUE(decoder.ReadBytes(buffer, 0))
      << "функция HammingDecoder::ReadBytes на нулевом размере обязана вернуть true, не читая поток";
  EXPECT_EQ(decoder.remaining_bytes_, stream.size())
      << "функция HammingDecoder::ReadBytes на нулевом размере не должна трогать поток";
  EXPECT_FALSE(decoder.ReadBytes(nullptr, 3))
      << "функция HammingDecoder::ReadBytes с нулевым указателем обязана вернуть false";
}

TEST(L0Stream_ReadBytes, RoundTripsEveryWorkSize) {
  for (uint32_t data_bits : WorkSizes()) {
    for (uint64_t size : {uint64_t{1}, uint64_t{3}, uint64_t{16}, support::Scale(257, 37)}) {
      const ref::Bytes payload = support::Pattern(size, static_cast<uint32_t>(size * 7 + data_bits));
      const ref::Bytes stream = ref::EncodeStream(data_bits, payload);
      bool ok = false;
      const ref::Bytes back = Decoded(data_bits, stream, payload.size(), ok);
      ASSERT_TRUE(ok) << "функция HammingDecoder::ReadBytes отказалась читать целый поток ("
                      << data_bits << " битов данных, " << size << " байт)";
      ASSERT_TRUE(support::BytesEqual(back, payload))
          << "функция HammingDecoder::ReadBytes вернула не те данные (" << data_bits
          << " битов данных, " << size << " байт)";
    }
  }
}

TEST(L0Stream_ReadBytes, AllByteValuesSurvive) {
  const ref::Bytes payload = support::AllByteValues();
  const ref::Bytes stream = ref::EncodeStream(11, payload);
  bool ok = false;
  const ref::Bytes back = Decoded(11, stream, payload.size(), ok);
  ASSERT_TRUE(ok) << "функция HammingDecoder::ReadBytes не прочитала поток из всех 256 значений";
  EXPECT_TRUE(support::BytesEqual(back, payload))
      << "функция HammingDecoder::ReadBytes испортила какие-то значения байтов";
}

TEST(L0Stream_ReadBytes, StopsWhenBudgetRunsOut) {
  const ref::Bytes payload = support::Pattern(10, 9);
  const ref::Bytes stream = ref::EncodeStream(11, payload);
  bool ok = true;
  Decoded(11, stream, payload.size() + 64, ok);
  EXPECT_FALSE(ok)
      << "функция HammingDecoder::ReadBytes обязана отказаться, когда закодированные данные "
         "кончились, а у неё просят ещё";
}

TEST(L0Stream_ReadBytes, LeavesStreamExactlyAfterPayload) {
  for (uint32_t data_bits : WorkSizes()) {
    const ref::Bytes payload = support::Pattern(support::Scale(97, 29), data_bits);
    ref::Bytes stream = ref::EncodeStream(data_bits, payload);
    const ref::Bytes tail = BytesOfText("ХВОСТ");
    stream.insert(stream.end(), tail.begin(), tail.end());

    std::istringstream in(TextOfBytes(stream));
    HammingDecoder decoder(in, ref::EncodedSize(payload.size(), data_bits), data_bits);
    std::string buffer(payload.size(), '\0');
    ASSERT_TRUE(decoder.ReadBytes(buffer.data(), buffer.size()))
        << "функция HammingDecoder::ReadBytes не прочитала поток (" << data_bits
        << " битов данных)";
    std::string rest((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    ASSERT_EQ(rest, TextOfBytes(tail))
        << "функция HammingDecoder::ReadBytes оставила поток не там, где кончаются её данные ("
        << data_bits
        << " битов данных): следующая запись архива начнётся не с того места";
  }
}

TEST(L0Stream_ReadBytes, CorrectsOneBitErrorAnywhere) {
  const uint32_t data_bits = 11;
  const ref::Bytes payload = support::Pattern(support::Scale(40, 8), 11);
  const ref::Bytes clean = ref::EncodeStream(data_bits, payload);
  for (uint64_t bit : support::Sweep(clean.size() * 8, 24)) {
    ref::Bytes stream = clean;
    support::FlipBit(stream, bit);
    bool ok = false;
    const ref::Bytes back = Decoded(data_bits, stream, payload.size(), ok);
    ASSERT_TRUE(ok) << "функция HammingDecoder::ReadBytes не справилась с одиночной ошибкой в бите "
                    << bit << " потока";
    ASSERT_TRUE(support::BytesEqual(back, payload))
        << "функция HammingDecoder::ReadBytes не исправила одиночную ошибку в бите " << bit;
  }
}

TEST(L0Stream_ReadBytes, ReportsTwoBitErrorsInOneBlock) {
  const uint32_t data_bits = 11;
  const ref::Bytes payload = support::Pattern(support::Scale(40, 8), 12);
  const ref::Bytes clean = ref::EncodeStream(data_bits, payload);
  for (uint64_t block : support::Sweep(clean.size() / 2, 6)) {
    for (uint64_t first : support::Sweep(16, 4)) {
      const uint64_t second = (first + 5) % 16;
      ref::Bytes stream = clean;
      support::FlipBit(stream, block * 16 + first);
      support::FlipBit(stream, block * 16 + second);
      bool ok = true;
      Decoded(data_bits, stream, payload.size(), ok);
      ASSERT_FALSE(ok) << "функция HammingDecoder::ReadBytes обязана сообщить о двойной ошибке в "
                          "блоке " << block << " (биты " << first << " и " << second << ")";
    }
  }
}
