#include "reference.h"

#include <cstring>

namespace ref {
namespace {

bool IsPowerOfTwo(uint32_t value) {
  uint32_t seen = 0;
  for (uint32_t bit = 1; bit != 0; bit <<= 1) {
    if ((value & bit) != 0) ++seen;
  }
  return seen == 1;
}

void PutLe(Bytes& out, uint64_t value, uint32_t width) {
  for (uint32_t i = 0; i < width; ++i) {
    out.push_back(static_cast<unsigned char>((value >> (8 * i)) & 0xFFU));
  }
}

}  // namespace

Shape ShapeOf(uint32_t data_bits) {
  Shape shape;
  shape.data_bits = data_bits;
  if (data_bits == 0) return shape;
  uint32_t parity = 0;
  while ((uint64_t{1} << parity) < uint64_t{data_bits} + parity + 1) ++parity;
  shape.parity_bits = parity;
  shape.code_bits = data_bits + parity + 1;
  shape.code_bytes = (shape.code_bits + 7) / 8;
  for (uint32_t pos = 1; pos < shape.code_bits; ++pos) {
    if (!IsPowerOfTwo(pos)) shape.data_positions.push_back(pos);
  }
  return shape;
}

Bits BitsOf(const Bytes& bytes) {
  Bits bits;
  bits.reserve(bytes.size() * 8);
  for (unsigned char byte : bytes) {
    for (uint32_t i = 0; i < 8; ++i) {
      bits.push_back(static_cast<unsigned char>((byte >> i) & 1U));
    }
  }
  return bits;
}

Bytes BytesOf(const Bits& bits) {
  Bytes bytes((bits.size() + 7) / 8, 0);
  for (std::size_t i = 0; i < bits.size(); ++i) {
    if (bits[i] != 0) bytes[i / 8] |= static_cast<unsigned char>(1U << (i % 8));
  }
  return bytes;
}

Bytes EncodeBlock(const Shape& shape, const Bits& data) {
  Bits word(shape.code_bits, 0);
  for (uint32_t i = 0; i < shape.data_bits && i < data.size(); ++i) {
    word[shape.data_positions[i]] = static_cast<unsigned char>(data[i] != 0 ? 1 : 0);
  }
  for (uint32_t k = 0; k < shape.parity_bits; ++k) {
    const uint32_t mask = 1U << k;
    unsigned char parity = 0;
    for (uint32_t pos = 1; pos < shape.code_bits; ++pos) {
      if (pos != mask && (pos & mask) != 0) parity ^= word[pos];
    }
    word[mask] = parity;
  }
  unsigned char overall = 0;
  for (uint32_t pos = 1; pos < shape.code_bits; ++pos) overall ^= word[pos];
  word[0] = overall;
  return BytesOf(word);
}

Decoded DecodeBlock(const Shape& shape, const Bytes& code) {
  Bits word = BitsOf(code);
  word.resize(shape.code_bits, 0);

  uint32_t syndrome = 0;
  unsigned char overall = 0;
  for (uint32_t pos = 0; pos < shape.code_bits; ++pos) {
    if (word[pos] == 0) continue;
    overall ^= 1U;
    syndrome ^= pos;
  }

  Decoded out;
  if (overall == 0) {
    if (syndrome != 0) {
      out.corrupted = true;
      return out;
    }
  } else if (syndrome >= shape.code_bits) {
    out.corrupted = true;
    return out;
  } else {
    word[syndrome] ^= 1U;
  }

  out.corrected = (syndrome != 0 || overall != 0);
  out.data.resize(shape.data_bits, 0);
  for (uint32_t i = 0; i < shape.data_bits; ++i) {
    out.data[i] = word[shape.data_positions[i]];
  }
  return out;
}

uint64_t BlockCount(uint64_t raw_bytes, uint32_t data_bits) {
  if (data_bits == 0) return 0;
  return (raw_bytes * 8 + data_bits - 1) / data_bits;
}

uint64_t EncodedSize(uint64_t raw_bytes, uint32_t data_bits) {
  return BlockCount(raw_bytes, data_bits) * ShapeOf(data_bits).code_bytes;
}

Bytes EncodeStream(uint32_t data_bits, const Bytes& payload) {
  const Shape shape = ShapeOf(data_bits);
  Bits source = BitsOf(payload);
  const uint64_t blocks = BlockCount(payload.size(), data_bits);
  source.resize(blocks * data_bits, 0);

  Bytes out;
  out.reserve(static_cast<std::size_t>(blocks) * shape.code_bytes);
  for (uint64_t b = 0; b < blocks; ++b) {
    const Bits chunk(source.begin() + static_cast<std::ptrdiff_t>(b * data_bits),
                     source.begin() + static_cast<std::ptrdiff_t>((b + 1) * data_bits));
    const Bytes encoded = EncodeBlock(shape, chunk);
    out.insert(out.end(), encoded.begin(), encoded.end());
  }
  return out;
}

Bytes RawHeader(const Entry& entry) {
  Bytes raw;
  raw.reserve(kRawHeaderSize);
  PutLe(raw, kMagic, 4);
  PutLe(raw, entry.data_bits, 4);
  PutLe(raw, entry.name.size(), 4);
  PutLe(raw, EncodedSize(entry.name.size(), kHeaderDataBits), 4);
  PutLe(raw, entry.content.size(), 8);
  PutLe(raw, EncodedSize(entry.content.size(), entry.data_bits), 8);
  raw.resize(kRawHeaderSize, 0);
  return raw;
}

Bytes EncodeEntry(const Entry& entry) {
  Bytes out = EncodeStream(kHeaderDataBits, RawHeader(entry));
  const Bytes name(entry.name.begin(), entry.name.end());
  const Bytes encoded_name = EncodeStream(kHeaderDataBits, name);
  out.insert(out.end(), encoded_name.begin(), encoded_name.end());
  const Bytes encoded_data = EncodeStream(entry.data_bits, entry.content);
  out.insert(out.end(), encoded_data.begin(), encoded_data.end());
  return out;
}

Bytes EncodeArchive(const std::vector<Entry>& entries) {
  Bytes out;
  for (const Entry& entry : entries) {
    const Bytes encoded = EncodeEntry(entry);
    out.insert(out.end(), encoded.begin(), encoded.end());
  }
  return out;
}

}  // namespace ref
