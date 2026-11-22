#include "archiver.h"
#include "hamming.h"
#include "hamming_stream.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <filesystem>
#include <ios>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace hamarc {

namespace {

constexpr uint32_t kMagic = 0x48414631;
constexpr std::size_t kHeaderDataBits = 11;
constexpr std::size_t kRawHeaderSize = 32;
constexpr std::size_t kBufferSize = 64 * 1024;

struct EntryHeader {
    uint32_t magic = kMagic;
    uint32_t data_bits = 11;
    uint32_t name_len = 0;
    uint32_t enc_name_size = 0;
    uint64_t original_size = 0;
    uint64_t enc_data_size = 0;
};

void WriteU32(char* dst, uint32_t value) {
    for (std::size_t i = 0; i < sizeof(value); ++i) {
        dst[i] = static_cast<char>((value >> i * 8) & 0xFF); 
    }
}

void WriteU64(char* dst, uint64_t value) {
    for (std::size_t i = 0; i < sizeof(value); ++i) {
        dst[i] = static_cast<char>((value >> i * 8) & 0xFF); 
    }
}

uint32_t ReadU32(const char* src) {
    uint32_t result = 0;
    for (std::size_t i = 0; i < sizeof(uint32_t); ++i) {
        uint8_t byte = static_cast<uint8_t>(src[i]);
        result |= static_cast<uint32_t>(byte) << (i * 8);
    }
    return result;
}

uint64_t ReadU64(const char* src) {
    uint64_t result = 0;
    for (std::size_t i = 0; i < sizeof(uint64_t); ++i) {
        uint8_t byte = static_cast<uint8_t>(src[i]);
        result |= static_cast<uint64_t>(byte) << (i * 8);
    }
    return result;
}

uint64_t EncodedSize(uint64_t raw_bytes, std::size_t data_bits) {
    HammingCodec codec(data_bits);
    uint64_t blocks = (raw_bytes * 8 + data_bits - 1) / data_bits;
    return blocks * codec.EncodedByteSize();
}

void WriteHeader(std::ostream& out, const EntryHeader& hdr) {
    std::array<char, kRawHeaderSize> raw{};
    WriteU32(raw.data() + 0, hdr.magic);
    WriteU32(raw.data() + 4, hdr.data_bits);
    WriteU32(raw.data() + 8, hdr.name_len);
    WriteU32(raw.data() + 12, hdr.enc_name_size);
    WriteU64(raw.data() + 16, hdr.original_size);
    WriteU64(raw.data() + 24, hdr.enc_data_size); 

    HammingEncoder hdr_enc(out, kHeaderDataBits);
    hdr_enc.WriteBytes(raw.data(), raw.size());
    hdr_enc.Finish();
}

bool WriteEntry(std::ostream& out, const std::string& file_path, std::size_t data_bits) {
    std::ifstream in(file_path, std::ios::binary);
    if (!in) return false;
    const std::string filename = fs::path(file_path).filename().string();
    const uint64_t original_size = fs::file_size(file_path);
    EntryHeader hdr;
    hdr.data_bits = static_cast<uint32_t>(data_bits);
    hdr.name_len = static_cast<uint32_t>(filename.size());
    hdr.enc_name_size = static_cast<uint32_t>(EncodedSize(filename.size(), kHeaderDataBits));
    hdr.original_size = original_size;
    hdr.enc_data_size = EncodedSize(original_size, data_bits);
    WriteHeader(out, hdr);
    HammingEncoder name_enc(out, kHeaderDataBits);
    name_enc.WriteBytes(filename.data(), filename.size());
    name_enc.Finish();
    HammingEncoder data_enc(out, data_bits);
    std::vector<char> buf(kBufferSize);
    while (in) {
        in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        const auto count = static_cast<std::size_t>(in.gcount());
        if (count > 0) data_enc.WriteBytes(buf.data(), count);
    }
    data_enc.Finish();
    return static_cast<bool>(out); 
}

int ReadEntryMeta(std::istream& in, EntryHeader& hdr, std::string& filename) {
    if (in.peek() == std::char_traits<char>::eof()) return 0;
    std::array<char, kRawHeaderSize> raw{};
    HammingDecoder hdr_dec(in, EncodedSize(kRawHeaderSize, kHeaderDataBits), kHeaderDataBits);
    if (!hdr_dec.ReadBytes(raw.data(), raw.size())) return -1;
    hdr.magic = ReadU32(raw.data() + 0);
    hdr.data_bits = ReadU32(raw.data() + 4);
    hdr.name_len = ReadU32(raw.data() + 8);
    hdr.enc_name_size = ReadU32(raw.data() + 12);
    hdr.original_size = ReadU64(raw.data() + 16);
    hdr.enc_data_size = ReadU64(raw.data() + 24);
    if (hdr.magic != kMagic || hdr.data_bits == 0) return -1;
    filename.assign(hdr.name_len, '\0');
    HammingDecoder name_dec(in, hdr.enc_name_size, kHeaderDataBits);
    if (!name_dec.ReadBytes(filename.data(), filename.size())) return -1;
    return 1;
}

uint64_t Min(uint64_t a, uint64_t b) {
    return (a < b) ? a : b;
}

bool Match(const std::string& name, const std::vector<std::string>& targets) {
    if (targets.empty()) return true;
    for (const auto& t : targets) {
        if (t == name || fs::path(t).filename().string() == name) return true;
    }
    return false;
}

bool CopyBytes(std::istream& in, std::ostream& out, uint64_t count) {
    std::vector<char> buf(kBufferSize);
    while (count > 0) {
        const std::size_t chunk = static_cast<std::size_t>(Min(count, buf.size()));
        in.read(buf.data(), static_cast<std::streamsize>(chunk));
        if (static_cast<std::size_t>(in.gcount()) != chunk) return false;
        out.write(buf.data(), static_cast<std::streamsize>(chunk));
        count -= chunk;
    }
    return static_cast<bool>(out);
}

}  // namespace

bool Archiver::Create(const std::string &path, const std::vector<std::string> &files, std::size_t data_bits) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    for (const auto& file : files) {
        if (!WriteEntry(out, file, data_bits)) return false;
    }
    return true;
}

bool Archiver::Append(const std::string &path, const std::vector<std::string> &files, std::size_t data_bits) {
    std::ofstream out(path, std::ios::binary | std::ios::app);
    if (!out) return false;
    for (const auto& f : files) {
        if (!WriteEntry(out, f, data_bits)) return false;
    }
    return true;
}

bool Archiver::List(const std::string &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    EntryHeader hdr;
    std::string filename;
    while (true) {
        const int st = ReadEntryMeta(in, hdr, filename);
        if (st == 0) break;
        if (st < 0) return false;
        std::cout << filename << "\n";
        in.seekg(static_cast<std::streamoff>(hdr.enc_data_size), std::ios::cur);
    }
    return true;
}

bool Archiver::Extract(const std::string &path, const std::vector<std::string> &files) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;

    EntryHeader hdr;
    std::string filename;
    std::vector<char> buf(kBufferSize);

    while (true) {
        const int st = ReadEntryMeta(in, hdr, filename);
        if (st == 0) break;
        if (st < 0) return false;

        if (!Match(filename, files)) {
            in.seekg(static_cast<std::streamoff>(hdr.enc_data_size), std::ios::cur);
            continue;
        }

        std::ofstream out(filename, std::ios::binary | std::ios::trunc);
        if (!out) return false;

        HammingDecoder dec(in, hdr.enc_data_size, hdr.data_bits);
        uint64_t remaining = hdr.original_size;
        while (remaining > 0) {
            const std::size_t chunk = static_cast<std::size_t>(Min(remaining, buf.size()));
            if (!dec.ReadBytes(buf.data(), chunk)) return false;
            out.write(buf.data(), static_cast<std::streamsize>(chunk));
            remaining -= chunk;
        }
    }
    return true;
}

bool Archiver::Delete(const std::string& path, const std::vector<std::string>& files) {
    if (files.empty()) return true;
    const std::string tmp_path = path + ".tmp";
    bool ok = true;
    {
        std::ifstream in(path, std::ios::binary);
        std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
        ok = static_cast<bool>(in && out);
        EntryHeader hdr;
        std::string filename;
        while (ok) {
            const std::streampos start = in.tellg();
            const int st = ReadEntryMeta(in, hdr, filename);
            if (st <= 0) {
                ok = (st == 0);
                break;
            }
            if (Match(filename, files)) {
                in.seekg(static_cast<std::streamoff>(hdr.enc_data_size), std::ios::cur);
            } else {
                const uint64_t total = static_cast<uint64_t>(in.tellg() - start) + hdr.enc_data_size;
                in.seekg(start);
                ok = CopyBytes(in, out, total);
            }
        }
    }
    if (ok) fs::rename(tmp_path, path);
    else fs::remove(tmp_path);
    return ok;
}

bool Archiver::Concatenate(const std::string &out_path, const std::string &path1, const std::string &path2) {
    std::ofstream out(out_path, std::ios::binary);
    std::ifstream in1(path1, std::ios::binary);
    std::ifstream in2(path2, std::ios::binary);
    if (!out || !in1 || !in2) return false;
    out << in1.rdbuf() << in2.rdbuf();
    return static_cast<bool>(out);
}

}  // namespace hamarc