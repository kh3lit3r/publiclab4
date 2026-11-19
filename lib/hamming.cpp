#include "hamming.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace hamarc {
namespace {

constexpr std::size_t kParityBits = 4;
constexpr std::array<std::size_t, kDataBits> kDataPositions = {
    3, 5, 6, 7, 9, 10, 11, 12, 13, 14, 15};

uint16_t CalcParity(uint16_t code, uint16_t p_pos, std::size_t start, std::size_t end) {
    uint16_t parity = 0;
    for (std::size_t pos = start; pos < end; ++pos) {
        if (p_pos == 0 || (pos & p_pos) != 0) parity ^= (code >> pos) & 1u;
    }
    return parity;
}

uint16_t SetDataBits(uint16_t data) {
    uint16_t code = 0;
    for (std::size_t pos = 0; pos < kDataBits; ++pos) {
        uint16_t bit = (data >> pos) & 1u;
        code |= static_cast<uint16_t>(bit << kDataPositions[pos]);
    }
    return code;
}

uint16_t CalcSyndrome(uint16_t code) {
    uint16_t syndrome = 0;
    for (std::size_t k = 0; k < kParityBits; ++k) {
        uint16_t p_pos = 1u << k;
        uint16_t parity = CalcParity(code, p_pos, 0, kCodeBits);
        syndrome |= static_cast<uint16_t>(parity << k);
    }
    return syndrome;
}

bool CheckAndCorrect(uint16_t& code, uint16_t syndrome, uint16_t overall_parity) {
    if (syndrome == 0 && overall_parity != 0) {
        return true;
    } else if (syndrome != 0 && overall_parity != 0) {
        code ^= static_cast<uint16_t>(1u << syndrome);
        return true;
    }
    return syndrome == 0;
}

uint16_t ExtractData(uint16_t code) {
    uint16_t data = 0;
    for (std::size_t pos = 0; pos < kDataBits; ++pos) {
        uint16_t bit = (code >> kDataPositions[pos]) & 1u;
        data |= static_cast<uint16_t>(bit << pos);
    }
    return data;
}

}  // namespace

BitBlock::BitBlock(std::size_t bit_size) : bit_size_(bit_size), bytes_((bit_size + 7) / 8, 0) {}

uint8_t BitBlock::GetBit(std::size_t pos) const {
    if (pos >= bit_size_) return 0;
    const std::size_t byte_idx = pos / 8;
    const uint8_t bit_offset = static_cast<uint8_t>(pos % 8);
    return static_cast<uint8_t>((bytes_[byte_idx] >> bit_offset) & 1u);
}

void BitBlock::SetBit(std::size_t pos, uint8_t bit) {
    if (pos >= bit_size_) return;
    const std::size_t byte_idx = pos / 8;
    const uint8_t bit_offset = static_cast<uint8_t>(pos % 8);
    const auto mask = static_cast<uint8_t>(1u << bit_offset);
    if ((bit & 1u) != 0) {
        bytes_[byte_idx] |= mask;
    } else {
        bytes_[byte_idx] &= static_cast<uint8_t>(~mask);
    }
}

void BitBlock::FlipBit(std::size_t pos) {
    if (pos >= bit_size_) return;
    const std::size_t byte_idx = pos / 8;
    const uint8_t bit_offset = static_cast<uint8_t>(pos % 8);
    const auto mask = static_cast<uint8_t>(1u << bit_offset);
    bytes_[byte_idx] ^= mask;
}

uint16_t EncodeBlock(uint16_t data) {
    uint16_t code = SetDataBits(data);
    
    for (std::size_t k = 0; k < kParityBits; ++k) {
        uint16_t p_pos = 1u << k;
        uint16_t parity = CalcParity(code, p_pos, 1, kCodeBits);
        code |= static_cast<uint16_t>(parity << p_pos);
    }

    uint16_t overall_parity = CalcParity(code, 0, 1, kCodeBits);
    code |= overall_parity;
    return code;
}

DecodeResult DecodeBlock(uint16_t code) {
    DecodeResult result;
    uint16_t syndrome = CalcSyndrome(code);
    uint16_t overall_parity = CalcParity(code, 0, 0, kCodeBits);

    if (!CheckAndCorrect(code, syndrome, overall_parity)) {
        result.is_corrupted_ = true;
        return result;
    }
    result.was_corrected_ = (syndrome != 0 || overall_parity != 0);

    result.data_ = ExtractData(code);
    return result;
}

}  // namespace hamarc
