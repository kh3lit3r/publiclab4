#include "hamming.h"
#include "hamming_stream.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <ios>
#include <sstream>
#include <string>
#include <vector>

using namespace hamarc;

TEST(BitBlockTest, BasicAndReference) {
    BitBlock b(16);
    b.SetBit(0, 1);
    b.SetBit(15, 1);
    EXPECT_EQ(b.GetBit(0), 1);
    EXPECT_EQ(b.GetBit(15), 1);
    EXPECT_EQ(b.GetBit(7), 0);

    b.FlipBit(0);
    EXPECT_EQ(b.GetBit(0), 0);

    b.RawBytes()[0] = 0xAA;
    EXPECT_EQ(b.RawBytes()[0], 0xAA);
    EXPECT_EQ(b.GetBit(0), 0);
    EXPECT_EQ(b.GetBit(1), 1);
}

TEST(HammingCodecTest, SingleAndDoubleErrors) {
    for (std::size_t k : {4, 11, 64}) {
        HammingCodec codec(k);
        BitBlock data(k);
        for (std::size_t i = 0; i < k; ++i) {
            data.SetBit(i, static_cast<uint8_t>((i * 3 + 1) % 2));
        }

        BitBlock encoded = codec.EncodeBlock(data);

        DecodeResult clean = codec.DecodeBlock(encoded);
        ASSERT_FALSE(clean.is_corrupted_);
        EXPECT_FALSE(clean.was_corrected_);
        for (std::size_t i = 0; i < k; ++i) {
            EXPECT_EQ(clean.data_.GetBit(i), data.GetBit(i));
        }

        for (std::size_t bit = 0; bit < codec.CodeBits(); ++bit) {
            BitBlock corrupted = encoded;
            corrupted.FlipBit(bit);

            DecodeResult res = codec.DecodeBlock(corrupted);
            ASSERT_FALSE(res.is_corrupted_) << "k=" << k << " bit=" << bit;
            EXPECT_TRUE(res.was_corrected_) << "k=" << k << " bit=" << bit;
            for (std::size_t i = 0; i < k; ++i) {
                EXPECT_EQ(res.data_.GetBit(i), data.GetBit(i));
            }
        }

        BitBlock double_err = encoded;
        double_err.FlipBit(0);
        double_err.FlipBit(1);
        DecodeResult res2 = codec.DecodeBlock(double_err);
        EXPECT_TRUE(res2.is_corrupted_) << "k=" << k;
    }
}

TEST(HammingStreamTest, RoundTripAllSizes) {
    const std::string payload = "Hamming SECDED stream test 1234567890!@#";

    for (std::size_t k : {4, 11, 64}) {
        std::stringstream ss(std::ios::in | std::ios::out | std::ios::binary);

        HammingEncoder enc(ss, k);
        enc.WriteBytes(payload.data(), payload.size());
        enc.Finish();

        const uint64_t encoded_bytes = enc.GetEncodedBytes();
        ASSERT_GT(encoded_bytes, payload.size());

        std::string restored(payload.size(), '\0');
        HammingDecoder dec(ss, encoded_bytes, k);
        ASSERT_TRUE(dec.ReadBytes(restored.data(), restored.size()));
        EXPECT_EQ(restored, payload);
    }
}

TEST(HammingStreamTest, LargeStreamNoUint16Overflow) {
    const std::size_t size = 70000;
    const std::size_t data_bits = 64;

    std::vector<char> input(size);
    for (std::size_t i = 0; i < size; ++i) {
        input[i] = static_cast<char>(i % 251);
    }

    std::stringstream ss(std::ios::in | std::ios::out | std::ios::binary);

    HammingEncoder enc(ss, data_bits);
    enc.WriteBytes(input.data(), input.size());
    enc.Finish();

    const uint64_t encoded_bytes = enc.GetEncodedBytes();
    ASSERT_GT(encoded_bytes, 65535u);

    std::vector<char> output(size, 0);
    HammingDecoder dec(ss, encoded_bytes, data_bits);
    ASSERT_TRUE(dec.ReadBytes(output.data(), output.size()));
    EXPECT_EQ(output, input);
}

TEST(HammingDecoderTest, EmptyReadReturnsTrue) {
    std::stringstream ss;
    HammingDecoder dec(ss, 0, 11);
    bool test = dec.ReadBytes(nullptr, 0);
    EXPECT_TRUE(test);
}

TEST(HammingDecoderTest, TruncatedStreamReturnsFalse) {
    std::stringstream ss("x");
    HammingDecoder dec(ss, 1, 11);
    char out = 0;
    bool test = dec.ReadBytes(&out, 1);
    EXPECT_FALSE(test);
}

TEST(BitBlockTest, ClearBitPreservesNeighbors) {

}

TEST(BitBlockTest, OutOfBoundsIsSafe) {
    BitBlock b(8);
    b.SetBit(8, 1);
    b.FlipBit(8);
    EXPECT_EQ(b.GetBit(8), 0);
}

TEST(HammingStreamTest, ChunkedWriteAndRead) {
}

TEST(HammingDecoderTest, SingleAndDoubleErrorsInStream) {
}

TEST(HammingDecoderTest, RejectsNullBufferAndOverread) {
    std::stringstream ss(std::ios::in | std::ios::out | std::ios::binary);
    HammingEncoder enc(ss, 11);
    const char data[2] = {'A', 'B'};
    enc.WriteBytes(data, 2);
    enc.Finish();

    HammingDecoder dec(ss, enc.GetEncodedBytes(), 11);
    char out[10];
    bool test1 = dec.ReadBytes(nullptr, 5);
    bool test2 = dec.ReadBytes(out, 10);
    EXPECT_FALSE(test1);
    EXPECT_FALSE(test2);
}