#include "hamming_stream.h"
#include "hamming.h"

#include <cstddef>
#include <cstdint>
#include <istream>
#include <ostream>

namespace hamarc {

HammingEncoder::HammingEncoder(std::ostream& out) : out_(out) {}

void HammingEncoder::WriteBytes(const char* data, std::size_t size) {
    if (data == nullptr || size == 0) return; 
    for (std::size_t i = 0; i < size; ++i) {
        const auto byte = static_cast<uint8_t>(data[i]);
        bit_buffer_ |= static_cast<uint32_t>(byte) << bit_count_;
        bit_count_ += 8;
        while (bit_count_ >= kDataBits) {
            const auto block = static_cast<uint16_t>(bit_buffer_ & 0x7FFu);
            bit_buffer_ >>= kDataBits;
            bit_count_ -= kDataBits;
            const uint16_t encoded = EncodeBlock(block);
            const char bytes[2] = {
                static_cast<char>(encoded & 0xFFu),
                static_cast<char>((encoded >> 8) & 0xFFu),
            };
            out_.write(bytes, 2);
            encoded_bytes_ += 2;
        }
    }
}

void HammingEncoder::Finish() {
    if (bit_count_ > 0) {
        const auto block = static_cast<uint16_t>(bit_buffer_ & 0x7FFu);
        const uint16_t encoded = EncodeBlock(block);
        const char bytes[2] = {
                static_cast<char>(encoded & 0xFFu),
                static_cast<char>((encoded >> 8) & 0xFFu),
        };
        out_.write(bytes, 2);
        encoded_bytes_ += 2;
        bit_buffer_ = 0;
        bit_count_ = 0;
    }
}

uint64_t HammingEncoder::GetEncodedBytes() const {
    return encoded_bytes_;
}

HammingDecoder::HammingDecoder(std::istream& in, uint64_t encoded_size)
    : in_(in), remaining_bytes_(encoded_size) {}
    
bool HammingDecoder::ReadBytes(char* buffer, std::size_t size) {
    if (size == 0) return true;
    if (buffer == nullptr) return false;
    std::size_t bytes_written = 0;
    while (bytes_written < size) {
        while (bit_count_ < 8) {
            if (remaining_bytes_ < 2) return false;
            char bytes[2];
            in_.read(bytes, 2);
            if (in_.gcount() != 2) return false;
            remaining_bytes_ -= 2;
            const auto low = static_cast<uint8_t>(bytes[0]);
            const auto high = static_cast<uint8_t>(bytes[1]);
            const uint16_t code = static_cast<uint16_t>(low) |
                                  (static_cast<uint16_t>(high) << 8);
            const DecodeResult decoded = DecodeBlock(code);
            if (decoded.is_corrupted_) return false;
            bit_buffer_ |= static_cast<uint32_t>(decoded.data_) << bit_count_;
            bit_count_ += kDataBits;
        }
        while (bit_count_ >= 8 && bytes_written < size) {
            buffer[bytes_written] = static_cast<char>(bit_buffer_ & 0xFFu);
            ++bytes_written;
            bit_buffer_ >>= 8;
            bit_count_ -= 8;
        }
    }
    return true;
}

}  // namespace hamarc