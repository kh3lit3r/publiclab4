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
    std::vector<uint8_t>& MutableRawBytes() { return bytes_; }

private:
    std::size_t bit_size_ = 0;
    std::vector<uint8_t> bytes_;
    
};

struct DecodeResult {
    uint16_t data_ = 0;
    bool is_corrupted_ = false;
    bool was_corrected_ = false;
};

uint16_t EncodeBlock(uint16_t data);
DecodeResult DecodeBlock(uint16_t code);

}  // namespace hamarc