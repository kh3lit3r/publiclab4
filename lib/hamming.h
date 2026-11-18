#pragma once

#include <cstddef>
#include <cstdint>

namespace hamarc {

inline constexpr std::size_t kDataBits = 11;
inline constexpr std::size_t kCodeBits = 16;

struct DecodeResult {
    uint16_t data_ = 0;
    bool is_corrupted_ = false;
    bool was_corrected_ = false;
};

uint16_t EncodeBlock(uint16_t data);
DecodeResult DecodeBlock(uint16_t code);

}  // namespace hamarc