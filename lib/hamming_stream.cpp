#include "hamming_stream.h"
#include "hamming.h"

#include <cstddef>
#include <cstdint>
#include <ios>
#include <istream>
#include <ostream>

namespace hamarc {

HammingEncoder::HammingEncoder(std::ostream& out, std::size_t data_bits)
    : codec_(data_bits), out_(out), data_block_(codec_.DataBits()) {}

void HammingEncoder::WriteEncodedBlock(const BitBlock& encoded) {
    const auto& bytes = encoded.RawBytes();
    out_.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    encoded_bytes_ += bytes.size();
}

void HammingEncoder::EncodeAvailableBlock() {
    WriteEncodedBlock(codec_.EncodeBlock(data_block_));
    data_block_ = BitBlock(codec_.DataBits());
    bit_count_ = 0;
}

void HammingEncoder::AppendByte(uint8_t byte) {
    for (std::size_t idx = 0; idx < 8; ++idx) {
        data_block_.SetBit(bit_count_++, static_cast<uint8_t>((byte >> idx) & std::size_t{1}));
        if (bit_count_ == codec_.DataBits()) EncodeAvailableBlock();
    }
}

void HammingEncoder::WriteBytes(const char* data, std::size_t size) {
    if (data == nullptr || size == 0) return; 
    for (std::size_t i = 0; i < size; ++i) {
        const auto byte = static_cast<uint8_t>(data[i]);
        AppendByte(byte);
    }
}

void HammingEncoder::Finish() {
    if (bit_count_ > 0) EncodeAvailableBlock();
}

HammingDecoder::HammingDecoder(std::istream& in, uint64_t encoded_size, std::size_t data_bits)
    : codec_(data_bits), in_(in), remaining_bytes_(encoded_size) {}
    
bool HammingDecoder::ReadEncodedBlock(BitBlock& code) {
    const std::size_t block_bytes = codec_.EncodedByteSize();
    if (remaining_bytes_ < block_bytes) return false;
    code = BitBlock(codec_.CodeBits());
    auto& bytes = code.RawBytes();
    in_.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(block_bytes));
    if (in_.gcount() != static_cast<std::streamsize>(block_bytes)) return false;
    remaining_bytes_ -= block_bytes;
    return true;
}

bool HammingDecoder::DecodeAndAppendBlock() {
    BitBlock code;
    if (!ReadEncodedBlock(code)) return false;
    const DecodeResult decoded = codec_.DecodeBlock(code);
    if (decoded.is_corrupted_) return false;
    decoded_block_ = decoded.data_;
    bit_pos_ = 0;
    return true;
}

bool HammingDecoder::ReadBytes(char* buffer, std::size_t size) {
    if (size == 0) return true;
    if (buffer == nullptr) return false;
    for (std::size_t i = 0; i < size; ++i) {
        uint8_t byte = 0;
        for (std::size_t idx = 0; idx < 8; ++idx) {
            if (bit_pos_ == decoded_block_.BitSize()) {
                if (!DecodeAndAppendBlock()) return false;
            }
            byte |= static_cast<uint8_t>(decoded_block_.GetBit(bit_pos_++) << idx);
        }
        buffer[i] = static_cast<char>(byte);
    }
    return true;
}

}  // namespace hamarc