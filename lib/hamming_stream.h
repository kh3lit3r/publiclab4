#pragma once

#include <cstddef>
#include <cstdint>
#include <iosfwd>

namespace hamarc {

class HammingEncoder {
public:
    explicit HammingEncoder(std::ostream& out);
    ~HammingEncoder() = default;
    void WriteBytes(const char* data, std::size_t size);
    void Finish();
    uint64_t GetEncodedBytes() const;

private:
    std::ostream& out_;
    uint32_t bit_buffer_ = 0;
    std::size_t bit_count_ = 0;
    uint64_t encoded_bytes_ = 0;
};

class HammingDecoder {
public:
    HammingDecoder(std::istream& in, uint64_t encoded_size);
    ~HammingDecoder() = default;
    bool ReadBytes(char* buffer, std::size_t size);

private:
    std::istream& in_;
    uint32_t bit_buffer_ = 0;
    std::size_t bit_count_ = 0;
    uint64_t remaining_bytes_ = 0;
};

}  // namespace hamarc