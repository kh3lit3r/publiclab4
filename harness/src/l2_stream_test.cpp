// Слой L2: поток блоков, через публичный интерфейс lib/hamming_stream.h.
// Проверяется и то, что лаба кладёт в поток ровно эталонные байты, и то, что
// после чтения данных поток стоит ровно на границе: от этого зависит разбор
// следующей записи архива.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "hamming_stream.h"
#include "support.h"

namespace {

using hamarc::HammingDecoder;
using hamarc::HammingEncoder;

std::string TextOfBytes(const ref::Bytes& bytes) {
  return std::string(bytes.begin(), bytes.end());
}

ref::Bytes BytesOfText(const std::string& text) {
  return ref::Bytes(text.begin(), text.end());
}

ref::Bytes Encode(uint32_t data_bits, const ref::Bytes& payload) {
  std::ostringstream out;
  HammingEncoder encoder(out, data_bits);
  encoder.WriteBytes(reinterpret_cast<const char*>(payload.data()), payload.size());
  encoder.Finish();
  return BytesOfText(out.str());
}

ref::Bytes Decode(uint32_t data_bits, const ref::Bytes& stream, std::size_t want, bool& ok) {
  std::istringstream in(TextOfBytes(stream));
  HammingDecoder decoder(in, stream.size(), data_bits);
  std::string buffer(want, '\0');
  ok = decoder.ReadBytes(buffer.data(), buffer.size());
  return BytesOfText(buffer);
}

const std::vector<uint32_t>& Sizes() {
  static const std::vector<uint32_t> sizes = {1, 2, 3, 4, 5, 8, 11, 16, 26, 57};
  return sizes;
}

}  // namespace

TEST(L2Stream, EncodedBytesMatchReference) {
  for (uint32_t data_bits : Sizes()) {
    for (uint64_t size : support::Pick(40, 40, 7)) {
      const ref::Bytes payload = support::Pattern(size, static_cast<uint32_t>(size * 3 + data_bits));
      ASSERT_TRUE(support::BytesEqual(Encode(data_bits, payload),
                                      ref::EncodeStream(data_bits, payload)))
          << "поток кодирования разошёлся с эталоном при " << data_bits << " битах данных и "
          << size << " байтах входа";
    }
  }
}

TEST(L2Stream, EncodingIsChunkIndependent) {
  const uint32_t data_bits = 11;
  const ref::Bytes payload = support::Pattern(support::Scale(500, 60), 77);
  for (uint64_t chunk : {uint64_t{1}, uint64_t{2}, uint64_t{3}, uint64_t{7}, uint64_t{64}}) {
    std::ostringstream out;
    HammingEncoder encoder(out, data_bits);
    for (std::size_t offset = 0; offset < payload.size(); offset += chunk) {
      const std::size_t take = std::min<std::size_t>(chunk, payload.size() - offset);
      encoder.WriteBytes(reinterpret_cast<const char*>(payload.data() + offset), take);
    }
    encoder.Finish();
    ASSERT_TRUE(support::BytesEqual(BytesOfText(out.str()), ref::EncodeStream(data_bits, payload)))
        << "результат зависит от того, какими кусками данные передали в WriteBytes (кусок "
        << chunk << " байт), а не должен";
  }
}

TEST(L2Stream, EmptyPayloadGivesEmptyStream) {
  for (uint32_t data_bits : Sizes()) {
    ASSERT_TRUE(Encode(data_bits, ref::Bytes{}).empty())
        << "пустой вход при " << data_bits << " битах данных дал непустой поток";
  }
}

TEST(L2Stream, RoundTripSurvivesEverySize) {
  for (uint32_t data_bits : Sizes()) {
    for (uint64_t size : support::Pick(40, 40, 7)) {
      const ref::Bytes payload = support::Pattern(size, static_cast<uint32_t>(size + data_bits * 5));
      bool ok = false;
      const ref::Bytes back = Decode(data_bits, Encode(data_bits, payload), payload.size(), ok);
      ASSERT_TRUE(ok) << "чтение отказало при " << data_bits << " битах данных и " << size
                      << " байтах";
      ASSERT_TRUE(support::BytesEqual(back, payload))
          << "данные не пережили запись и чтение при " << data_bits << " битах данных и " << size
          << " байтах";
    }
  }
}

TEST(L2Stream, DecoderStopsExactlyAtEncodedSize) {
  for (uint32_t data_bits : Sizes()) {
    const ref::Bytes payload = support::Pattern(support::Scale(333, 41), data_bits * 2);
    ref::Bytes stream = ref::EncodeStream(data_bits, payload);
    ASSERT_EQ(stream.size(), ref::EncodedSize(payload.size(), data_bits));
    const ref::Bytes mark = BytesOfText("@@@граница@@@");
    stream.insert(stream.end(), mark.begin(), mark.end());

    std::istringstream in(TextOfBytes(stream));
    HammingDecoder decoder(in, ref::EncodedSize(payload.size(), data_bits), data_bits);
    std::string buffer(payload.size(), '\0');
    ASSERT_TRUE(decoder.ReadBytes(buffer.data(), buffer.size()))
        << "чтение отказало при " << data_bits << " битах данных";
    ASSERT_TRUE(support::BytesEqual(BytesOfText(buffer), payload))
        << "данные прочитались неверно при " << data_bits << " битах данных";
    std::string rest((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    ASSERT_EQ(rest, TextOfBytes(mark))
        << "декодер прочитал из потока не ровно " << ref::EncodedSize(payload.size(), data_bits)
        << " байт при " << data_bits << " битах данных";
  }
}

TEST(L2Stream, OneBitErrorPerBlockIsCorrected) {
  const uint32_t data_bits = 11;
  const ref::Bytes payload = support::Pattern(support::Scale(120, 20), 5);
  const ref::Bytes clean = ref::EncodeStream(data_bits, payload);
  const std::size_t block_bytes = 2;
  for (uint64_t offset : support::Sweep(block_bytes * 8, 5)) {
    ref::Bytes stream = clean;
    for (std::size_t block = 0; block * block_bytes < stream.size(); ++block) {
      support::FlipBit(stream, block * block_bytes * 8 + offset);
    }
    bool ok = false;
    const ref::Bytes back = Decode(data_bits, stream, payload.size(), ok);
    ASSERT_TRUE(ok) << "по одной ошибке в каждом блоке (бит " << offset
                    << " блока) декодер обязан вытянуть, а он отказался";
    ASSERT_TRUE(support::BytesEqual(back, payload))
        << "по одной ошибке в каждом блоке (бит " << offset << " блока) данные не восстановились";
  }
}

TEST(L2Stream, TwoBitErrorsInABlockAreRefused) {
  const uint32_t data_bits = 11;
  const ref::Bytes payload = support::Pattern(support::Scale(120, 20), 6);
  const ref::Bytes clean = ref::EncodeStream(data_bits, payload);
  for (uint64_t block : support::Sweep(clean.size() / 2, 5)) {
    ref::Bytes stream = clean;
    support::FlipBit(stream, block * 16 + 2);
    support::FlipBit(stream, block * 16 + 9);
    bool ok = true;
    Decode(data_bits, stream, payload.size(), ok);
    ASSERT_FALSE(ok) << "две ошибки в блоке " << block
                     << " обязаны остановить чтение, а декодер молча выдал данные";
  }
}

TEST(L2Stream, TruncatedStreamIsRefused) {
  const uint32_t data_bits = 11;
  const ref::Bytes payload = support::Pattern(30, 7);
  const ref::Bytes clean = ref::EncodeStream(data_bits, payload);
  for (uint64_t cut : support::Sweep(clean.size(), 6)) {
    const ref::Bytes stream(clean.begin(), clean.begin() + static_cast<std::ptrdiff_t>(cut));
    std::istringstream in(TextOfBytes(stream));
    HammingDecoder decoder(in, clean.size(), data_bits);
    std::string buffer(payload.size(), '\0');
    ASSERT_FALSE(decoder.ReadBytes(buffer.data(), buffer.size()))
        << "обрезанный поток (" << cut << " байт из " << clean.size()
        << ") обязан кончиться отказом";
  }
}
