#pragma once

#include "hamming.h"

#include <cstddef>
#include <cstdint>
#include <iosfwd>

namespace hamarc {

class HammingEncoder {
public:
    explicit HammingEncoder(std::ostream& out, std::size_t data_bits);
    ~HammingEncoder() = default;
    void WriteBytes(const char* data, std::size_t size);
    void Finish();
    uint64_t GetEncodedBytes() const { return encoded_bytes_; }

private:
    void WriteEncodedBlock(const BitBlock& encoded);
    void EncodeAvailableBlock();
    void AppendByte(uint8_t byte);
    HammingCodec codec_;
    std::ostream& out_;
    BitBlock data_block_;
    std::size_t bit_count_ = 0;
    uint64_t encoded_bytes_ = 0;
};

class HammingDecoder {
public:
    HammingDecoder(std::istream& in, uint64_t encoded_size, std::size_t data_bits);
    ~HammingDecoder() = default;
    bool ReadBytes(char* buffer, std::size_t size);

private:
    bool ReadEncodedBlock(BitBlock& code);
    bool DecodeAndAppendBlock();
    HammingCodec codec_;
    std::istream& in_;
    BitBlock decoded_block_;
    std::size_t bit_pos_ = 0;
    uint64_t remaining_bytes_ = 0;
};

}  // namespace hamarc