#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace hamarc {

class BitBlock {
public:
    explicit BitBlock(std::size_t bit_size = 0);
    uint8_t GetBit(std::size_t pos) const;
    void SetBit(std::size_t pos, uint8_t bit);
    void FlipBit(std::size_t pos);
    std::size_t BitSize() const { return bit_size_; }
    const std::vector<uint8_t>& RawBytes() const { return bytes_; }
    std::vector<uint8_t>& RawBytes() { return bytes_; }

private:
    std::size_t bit_size_ = 0;
    std::vector<uint8_t> bytes_;
    
};

struct DecodeResult {
    BitBlock data_;
    bool is_corrupted_ = false;
    bool was_corrected_ = false;
};

class HammingCodec {
public:
    explicit HammingCodec(std::size_t data_bits);
    BitBlock EncodeBlock(const BitBlock& data) const;
    DecodeResult DecodeBlock(BitBlock code) const;
    std::size_t CodeBits() const { return code_bits_; };
    std::size_t DataBits() const { return data_bits_; };
    std::size_t EncodedByteSize() const { return (code_bits_ + 7) / 8; };

private:
    uint8_t CalcParity(const BitBlock& code, std::size_t p_pos, std::size_t start, std::size_t end) const;
    BitBlock SetDataBits(const BitBlock& data) const;
    std::size_t CalcSyndrome(const BitBlock& code) const;
    bool SECDED(BitBlock& code, std::size_t syndrome, uint8_t overall_parity) const;
    BitBlock ExtractData(const BitBlock& code) const;
    std::size_t code_bits_ = 0;
    std::size_t data_bits_ = 0;
    std::size_t parity_bits_ = 0;
    std::vector<std::size_t> data_positions_;

};

}  // namespace hamarc