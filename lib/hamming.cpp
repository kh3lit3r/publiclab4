#include "hamming.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace hamarc {
namespace {

constexpr std::size_t kParityBits = 4;
constexpr std::array<std::size_t, kDataBits> kDataPositions = {
    3, 5, 6, 7, 9, 10, 11, 12, 13, 14, 15};

}  // namespace

uint16_t EncodeBlock(uint16_t data) {
    uint16_t code = 0;
    for (std::size_t pos = 0; pos < kDataBits; ++pos) {
        uint16_t bit = (data >> pos) & 1u;
        code |= static_cast<uint16_t>(bit << kDataPositions[pos]);
    }

    for (std::size_t k = 0; k < kParityBits; ++k) {
        uint16_t p_pos = 1u << k;
        uint16_t parity = 0;
        for (std::size_t pos = 1; pos < kCodeBits; ++pos) {
            if ((pos & p_pos) != 0) parity ^= (code >> pos) & 1u;
        }
        code |= static_cast<uint16_t>(parity << p_pos);
    }

    uint16_t overall_parity = 0;
    for (std::size_t pos = 1; pos < kCodeBits; ++pos) {
        overall_parity ^= (code >> pos) & 1u;
    }
    code |= overall_parity;
    return code;
}

DecodeResult DecodeBlock(uint16_t code) {
    DecodeResult result;
    uint16_t syndrome = 0;

    for (std::size_t k = 0; k < kParityBits; ++k) {
        uint16_t p_pos = 1u << k;
        uint16_t parity = 0;
        for (std::size_t pos = 0; pos < kCodeBits; ++pos) {
            if ((pos & p_pos) != 0) parity ^= (code >> pos) & 1u;
        }
        syndrome |= static_cast<uint16_t>(parity << k);
    }

    uint16_t overall_parity = 0;
    for (std::size_t pos = 0; pos < kCodeBits; ++pos) {
        overall_parity ^= (code >> pos) & 1u;
    }

    if (syndrome == 0 && overall_parity != 0) {
        result.was_corrected_ = true;
    } else if (syndrome != 0 && overall_parity != 0) {
        code ^= static_cast<uint16_t>(1u << syndrome);
        result.was_corrected_ = true;
    } else if (syndrome != 0 && overall_parity == 0) {
        result.is_corrupted_ = true;
        return result;
    }
    for (std::size_t pos = 0; pos < kDataBits; ++pos) {
        uint16_t bit = (code >> kDataPositions[pos]) & 1u;
        result.data_ |= static_cast<uint16_t>(bit << pos);
    }
    return result;
}

}  // namespace hamarc
