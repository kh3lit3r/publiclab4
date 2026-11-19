#include "hamming.h"

#include <vector>
#include <cstddef>
#include <cstdint>

namespace hamarc {

BitBlock::BitBlock(std::size_t bit_size) : bit_size_(bit_size), bytes_((bit_size + 7) / 8, 0) {}

uint8_t BitBlock::GetBit(std::size_t pos) const {
    if (pos >= bit_size_) return 0;
    const std::size_t byte_idx = pos / 8;
    const uint8_t bit_offset = static_cast<uint8_t>(pos % 8);
    return static_cast<uint8_t>((bytes_[byte_idx] >> bit_offset) & std::size_t{1});
}

void BitBlock::SetBit(std::size_t pos, uint8_t bit) {
    if (pos >= bit_size_) return;
    const std::size_t byte_idx = pos / 8;
    const uint8_t bit_offset = static_cast<uint8_t>(pos % 8);
    const auto mask = static_cast<uint8_t>(std::size_t{1} << bit_offset);
    if ((bit & std::size_t{1}) != 0) {
        bytes_[byte_idx] |= mask;
    } else {
        bytes_[byte_idx] &= static_cast<uint8_t>(~mask);
    }
}

void BitBlock::FlipBit(std::size_t pos) {
    if (pos >= bit_size_) return;
    const std::size_t byte_idx = pos / 8;
    const uint8_t bit_offset = static_cast<uint8_t>(pos % 8);
    const auto mask = static_cast<uint8_t>(std::size_t{1} << bit_offset);
    bytes_[byte_idx] ^= mask;
}

HammingCodec::HammingCodec(std::size_t data_bits) : data_bits_(data_bits) {
    if (data_bits == 0) return;
    while ((std::size_t{1} << parity_bits_) < data_bits_ + parity_bits_ + 1) {
        ++parity_bits_;
    }
    code_bits_ = data_bits_ + parity_bits_ + 1;
    data_positions_.reserve(data_bits_);
    for (std::size_t pos = 1; pos < code_bits_; ++pos) {
        if ((pos & (pos - 1)) != 0) data_positions_.push_back(pos);
    }
}

uint8_t HammingCodec::CalcParity(const BitBlock& code, std::size_t p_pos, std::size_t start, std::size_t end) const {
    uint8_t parity = 0;
    for (std::size_t pos = start; pos < end; ++pos) {
        if (p_pos == 0 || (pos & p_pos) != 0) parity ^= code.GetBit(pos);
    }
    return parity;
}

BitBlock HammingCodec::SetDataBits(const BitBlock& data) const {
    BitBlock code(code_bits_);
    for (std::size_t pos = 0; pos < data_bits_; ++pos) {
        code.SetBit(data_positions_[pos], data.GetBit(pos));
    }
    return code;
}

std::size_t HammingCodec::CalcSyndrome(const BitBlock& code) const {
    std::size_t syndrome = 0;
    for (std::size_t k = 0; k < parity_bits_; ++k) {
        std::size_t p_pos = std::size_t{1} << k;
        uint8_t parity = CalcParity(code, p_pos, 0, code_bits_);
        syndrome |= (std::size_t{parity} << k);
    }
    return syndrome;
}

bool HammingCodec::SECDED(BitBlock& code, std::size_t syndrome, uint8_t overall_parity) const {
    if (syndrome == 0 && overall_parity != 0) {
        code.FlipBit(0);
        return true;
    } else if (syndrome != 0 && overall_parity != 0) {
        if (syndrome >= code_bits_) return false;
        code.FlipBit(syndrome);
        return true;
    }
    return syndrome == 0;
}

BitBlock HammingCodec::ExtractData(const BitBlock& code) const {
    BitBlock data(data_bits_);
    for (std::size_t pos = 0; pos < data_bits_; ++pos) {
        data.SetBit(pos, code.GetBit(data_positions_[pos]));
    }
    return data;
}

BitBlock HammingCodec::EncodeBlock(const BitBlock& data) const {
    BitBlock code = SetDataBits(data);
    
    for (std::size_t k = 0; k < parity_bits_; ++k) {
        std::size_t p_pos = std::size_t{1} << k;
        uint8_t parity = CalcParity(code, p_pos, 1, code_bits_);
        code.SetBit(p_pos, parity);
    }

    uint8_t overall_parity = CalcParity(code, 0, 1, code_bits_);
    code.SetBit(0, overall_parity);
    return code;
}

DecodeResult HammingCodec::DecodeBlock(BitBlock code) const{
    DecodeResult result;
    std::size_t syndrome = CalcSyndrome(code);
    uint8_t overall_parity = CalcParity(code, 0, 0, code_bits_);

    if (!SECDED(code, syndrome, overall_parity)) {
        result.is_corrupted_ = true;
        return result;
    }
    result.was_corrected_ = (syndrome != 0 || overall_parity != 0);

    result.data_ = ExtractData(code);
    return result;
}

}  // namespace hamarc
