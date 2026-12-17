// Слой L0 для lib/archiver.cpp: помощники формата архива по одному.
//
// Все они лежат в анонимном пространстве имён внутри namespace hamarc, снаружи
// не линкуются, поэтому файл лабы подключается прямо сюда директивой #include —
// после этого к ним можно обращаться как hamarc::WriteU32. Программа линкуется
// с библиотеками из hamming.cpp и hamming_stream.cpp, но не из archiver.cpp:
// иначе символы подключённого файла задвоились бы.

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "support.h"

#include "archiver.cpp"  // NOLINT

namespace {

ref::Bytes BytesOfText(const std::string& text) {
  return ref::Bytes(text.begin(), text.end());
}

std::string TextOfBytes(const ref::Bytes& bytes) {
  return std::string(bytes.begin(), bytes.end());
}

const std::vector<uint32_t>& WorkSizes() {
  static const std::vector<uint32_t> sizes = {1, 2, 3, 4, 5, 8, 11, 16, 26, 57};
  return sizes;
}

const std::vector<uint64_t>& Words32() {
  static const std::vector<uint64_t> values = {
      0, 1, 2, 0x7F, 0x80, 0xFF, 0x100, 0x1234, 0xFF00, 0xFFFF, 0x10000,
      0x48414631, 0x12345678, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFE, 0xFFFFFFFF};
  return values;
}

const std::vector<uint64_t>& Words64() {
  static const std::vector<uint64_t> values = {
      0, 1, 0xFF, 0x100, 0xFFFF, 0x10000, 0xFFFFFFFF, 0x100000000ULL,
      0x0123456789ABCDEFULL, 0x8000000000000000ULL, 0xFFFFFFFFFFFFFFFFULL};
  return values;
}

class L0Archiver_Files : public support::TempTest {};

}  // namespace

// --------------------------------------------------------------- константы

TEST(L0Archiver_Constants, KeepTheirValues) {
  EXPECT_EQ(hamarc::kMagic, 0x48414631u)
      << "константа kMagic — это 'HAF1' в little-endian; чужое значение сделает старые архивы "
         "нечитаемыми";
  EXPECT_EQ(hamarc::kRawHeaderSize, 32u)
      << "константа kRawHeaderSize должна быть 32: 4 поля по 4 байта и 2 по 8";
  EXPECT_EQ(hamarc::kHeaderDataBits, 11u)
      << "константа kHeaderDataBits должна быть 11: заголовок и имя кодируются именно так";
  EXPECT_EQ(hamarc::kBufferSize, 64u * 1024u) << "константа kBufferSize должна быть 64 КиБ";
  EXPECT_EQ(hamarc::Archiver::kDefaultDataBits, 11u)
      << "константа Archiver::kDefaultDataBits должна быть 11";
}

TEST(L0Archiver_Constants, HeaderFieldsFitTheRawBlock) {
  const hamarc::EntryHeader hdr;
  EXPECT_EQ(hdr.magic, hamarc::kMagic)
      << "поле magic в EntryHeader по умолчанию должно быть kMagic";
  EXPECT_EQ(hdr.data_bits, 11u) << "поле data_bits в EntryHeader по умолчанию должно быть 11";
  EXPECT_EQ(hdr.name_len, 0u) << "поле name_len в EntryHeader по умолчанию должно быть 0";
  EXPECT_EQ(hdr.enc_name_size, 0u) << "поле enc_name_size по умолчанию должно быть 0";
  EXPECT_EQ(hdr.original_size, 0u) << "поле original_size по умолчанию должно быть 0";
  EXPECT_EQ(hdr.enc_data_size, 0u) << "поле enc_data_size по умолчанию должно быть 0";
}

// ------------------------------------------------------------- WriteU32/64

TEST(L0Archiver_WriteU32, WritesFourBytesLowFirst) {
  for (uint64_t value : Words32()) {
    for (unsigned char background : {0x00, 0xFF}) {
      std::array<char, 8> buffer{};
      buffer.fill(static_cast<char>(background));
      hamarc::WriteU32(buffer.data() + 2, static_cast<uint32_t>(value));
      for (std::size_t i = 0; i < 4; ++i) {
        const unsigned char expected = static_cast<unsigned char>((value >> (8 * i)) & 0xFFU);
        ASSERT_EQ(static_cast<unsigned char>(buffer[2 + i]), expected)
            << "функция WriteU32 положила в байт " << i << " числа " << value << " значение "
            << support::Hex(static_cast<unsigned char>(buffer[2 + i])) << ", ожидалось "
            << support::Hex(expected) << " (порядок байтов — от младшего)";
      }
      for (std::size_t i : {0u, 1u, 6u, 7u}) {
        ASSERT_EQ(static_cast<unsigned char>(buffer[i]), background)
            << "функция WriteU32 вышла за свои 4 байта и задела байт " << i;
      }
    }
  }
}

TEST(L0Archiver_WriteU64, WritesEightBytesLowFirst) {
  for (uint64_t value : Words64()) {
    for (unsigned char background : {0x00, 0xFF}) {
      std::array<char, 12> buffer{};
      buffer.fill(static_cast<char>(background));
      hamarc::WriteU64(buffer.data() + 2, value);
      for (std::size_t i = 0; i < 8; ++i) {
        const unsigned char expected = static_cast<unsigned char>((value >> (8 * i)) & 0xFFU);
        ASSERT_EQ(static_cast<unsigned char>(buffer[2 + i]), expected)
            << "функция WriteU64 положила в байт " << i << " числа " << value << " значение "
            << support::Hex(static_cast<unsigned char>(buffer[2 + i])) << ", ожидалось "
            << support::Hex(expected);
      }
      for (std::size_t i : {0u, 1u, 10u, 11u}) {
        ASSERT_EQ(static_cast<unsigned char>(buffer[i]), background)
            << "функция WriteU64 вышла за свои 8 байт и задела байт " << i;
      }
    }
  }
}

// -------------------------------------------------------------- ReadU32/64

TEST(L0Archiver_ReadU32, ReadsFourBytesLowFirst) {
  const std::array<char, 6> buffer = {static_cast<char>(0x78), static_cast<char>(0x56),
                                      static_cast<char>(0x34), static_cast<char>(0x12),
                                      static_cast<char>(0xFF), static_cast<char>(0xFF)};
  EXPECT_EQ(hamarc::ReadU32(buffer.data()), 0x12345678u)
      << "функция ReadU32 собрала число не из тех байтов или не в том порядке";
  for (uint64_t value : Words32()) {
    std::array<char, 8> raw{};
    hamarc::WriteU32(raw.data(), static_cast<uint32_t>(value));
    ASSERT_EQ(hamarc::ReadU32(raw.data()), static_cast<uint32_t>(value))
        << "функция ReadU32 не вернула то, что записала WriteU32 (" << value << ")";
  }
}

TEST(L0Archiver_ReadU32, TreatsBytesAsUnsigned) {
  std::array<char, 4> raw{};
  raw.fill(static_cast<char>(0xFF));
  EXPECT_EQ(hamarc::ReadU32(raw.data()), 0xFFFFFFFFu)
      << "функция ReadU32 на байтах 0xFF должна дать 0xFFFFFFFF: байты беззнаковые, иначе знак "
         "размажется по старшим разрядам";
}

TEST(L0Archiver_ReadU64, ReadsEightBytesLowFirst) {
  for (uint64_t value : Words64()) {
    std::array<char, 12> raw{};
    hamarc::WriteU64(raw.data(), value);
    ASSERT_EQ(hamarc::ReadU64(raw.data()), value)
        << "функция ReadU64 не вернула то, что записала WriteU64 (" << value << ")";
  }
  std::array<char, 8> ones{};
  ones.fill(static_cast<char>(0xFF));
  EXPECT_EQ(hamarc::ReadU64(ones.data()), 0xFFFFFFFFFFFFFFFFull)
      << "функция ReadU64 на байтах 0xFF должна дать все единицы";
}

// ------------------------------------------------------------- EncodedSize

TEST(L0Archiver_EncodedSize, MatchesReference) {
  for (uint32_t data_bits : WorkSizes()) {
    for (uint64_t raw : support::Pick(600, 600, 24)) {
      ASSERT_EQ(hamarc::EncodedSize(raw, data_bits), ref::EncodedSize(raw, data_bits))
          << "функция EncodedSize(" << raw << ", " << data_bits << ") насчитала "
          << hamarc::EncodedSize(raw, data_bits) << ", ожидалось "
          << ref::EncodedSize(raw, data_bits)
          << " (число блоков округляется вверх, каждый занимает EncodedByteSize байт)";
    }
  }
}

TEST(L0Archiver_EncodedSize, EmptyInputCostsNothing) {
  for (uint32_t data_bits : WorkSizes()) {
    ASSERT_EQ(hamarc::EncodedSize(0, data_bits), 0u)
        << "функция EncodedSize(0, " << data_bits << ") должна дать 0: кодировать нечего";
  }
}

TEST(L0Archiver_EncodedSize, KnownValues) {
  EXPECT_EQ(hamarc::EncodedSize(32, 11), 48u)
      << "функция EncodedSize(32, 11) должна дать 48: 32 байта это 256 битов, 24 блока по 11 "
         "битов, каждый блок занимает 2 байта";
  EXPECT_EQ(hamarc::EncodedSize(1, 11), 2u) << "функция EncodedSize(1, 11) должна дать 2";
  EXPECT_EQ(hamarc::EncodedSize(11, 8), 22u)
      << "функция EncodedSize(11, 8) должна дать 22: 11 блоков по 2 байта";
}

// ---------------------------------------------------------------------- Min

TEST(L0Archiver_Min, FullTable) {
  const std::vector<uint64_t> values = {0, 1, 2, 7, 64, 65535, 65536, 1000000,
                                        0xFFFFFFFFull, 0xFFFFFFFFFFFFFFFFull};
  for (uint64_t left : values) {
    for (uint64_t right : values) {
      const uint64_t expected = left < right ? left : right;
      ASSERT_EQ(hamarc::Min(left, right), expected)
          << "функция Min(" << left << ", " << right << ") вернула "
          << hamarc::Min(left, right) << ", ожидалось " << expected;
    }
  }
}

// -------------------------------------------------------------------- Match

TEST(L0Archiver_Match, EmptyTargetsMatchEverything) {
  const std::vector<std::string> nothing;
  for (const std::string& name : {"a.txt", "", "очень длинное имя.bin"}) {
    ASSERT_TRUE(hamarc::Match(name, nothing))
        << "функция Match с пустым списком должна соглашаться на любое имя (" << name
        << "): пустой список означает «все записи»";
  }
}

TEST(L0Archiver_Match, ComparesNameAndFileNameOfTarget) {
  const std::vector<std::string> targets = {"one.txt", "dir/two.txt"};
  EXPECT_TRUE(hamarc::Match("one.txt", targets))
      << "функция Match не узнала точное совпадение имени";
  EXPECT_TRUE(hamarc::Match("two.txt", targets))
      << "функция Match должна сравнивать и с последней частью пути: в архиве лежит только имя "
         "файла, а пользователь мог написать путь";
  EXPECT_FALSE(hamarc::Match("three.txt", targets))
      << "функция Match согласилась на имя, которого в списке нет";
  EXPECT_FALSE(hamarc::Match("dir", targets))
      << "функция Match согласилась на кусок пути";
  EXPECT_FALSE(hamarc::Match("ne.txt", targets))
      << "функция Match должна сравнивать имена целиком, а не по вхождению";
}

TEST(L0Archiver_Match, ExactPathAlsoMatches) {
  const std::vector<std::string> targets = {"dir/two.txt"};
  EXPECT_TRUE(hamarc::Match("dir/two.txt", targets))
      << "функция Match не узнала имя, совпадающее с целью дословно";
}

// ---------------------------------------------------------------- CopyBytes

TEST(L0Archiver_CopyBytes, CopiesExactlyCountBytes) {
  const ref::Bytes source = support::Pattern(500, 21);
  for (uint64_t count : {uint64_t{0}, uint64_t{1}, uint64_t{499}, uint64_t{500}}) {
    std::istringstream in(TextOfBytes(source));
    std::ostringstream out;
    ASSERT_TRUE(hamarc::CopyBytes(in, out, count))
        << "функция CopyBytes отказалась скопировать " << count << " байт из 500";
    ASSERT_TRUE(support::BytesEqual(BytesOfText(out.str()),
                                    ref::Bytes(source.begin(), source.begin() + count)))
        << "функция CopyBytes скопировала не те " << count << " байт";
    std::string rest((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    ASSERT_EQ(rest.size(), source.size() - count)
        << "функция CopyBytes прочитала из источника не ровно " << count << " байт";
  }
}

TEST(L0Archiver_CopyBytes, WorksAcrossBufferBoundary) {
  const uint64_t size = hamarc::kBufferSize + 777;
  const ref::Bytes source = support::Pattern(size, 22);
  std::istringstream in(TextOfBytes(source));
  std::ostringstream out;
  ASSERT_TRUE(hamarc::CopyBytes(in, out, size))
      << "функция CopyBytes не справилась с данными длиннее одного буфера";
  EXPECT_TRUE(support::BytesEqual(BytesOfText(out.str()), source))
      << "функция CopyBytes потеряла или переставила данные на границе буфера (" << size
      << " байт при буфере " << hamarc::kBufferSize << ")";
}

TEST(L0Archiver_CopyBytes, RefusesWhenSourceIsShort) {
  const ref::Bytes source = support::Pattern(10, 23);
  std::istringstream in(TextOfBytes(source));
  std::ostringstream out;
  EXPECT_FALSE(hamarc::CopyBytes(in, out, 11))
      << "функция CopyBytes обязана заметить, что в источнике меньше байтов, чем просят";
}

// --------------------------------------------------------------- WriteHeader

TEST(L0Archiver_WriteHeader, MatchesReferenceBytes) {
  hamarc::EntryHeader hdr;
  hdr.data_bits = 26;
  hdr.name_len = 7;
  hdr.enc_name_size = 12;
  hdr.original_size = 0x0123456789ABULL;
  hdr.enc_data_size = 0xFEDCBA9876ULL;

  std::ostringstream out;
  hamarc::WriteHeader(out, hdr);
  const ref::Bytes written = BytesOfText(out.str());

  ref::Bytes raw(32, 0);
  for (std::size_t i = 0; i < 4; ++i) raw[i] = static_cast<unsigned char>(hamarc::kMagic >> (8 * i));
  for (std::size_t i = 0; i < 4; ++i) raw[4 + i] = static_cast<unsigned char>(hdr.data_bits >> (8 * i));
  for (std::size_t i = 0; i < 4; ++i) raw[8 + i] = static_cast<unsigned char>(hdr.name_len >> (8 * i));
  for (std::size_t i = 0; i < 4; ++i) {
    raw[12 + i] = static_cast<unsigned char>(hdr.enc_name_size >> (8 * i));
  }
  for (std::size_t i = 0; i < 8; ++i) {
    raw[16 + i] = static_cast<unsigned char>(hdr.original_size >> (8 * i));
  }
  for (std::size_t i = 0; i < 8; ++i) {
    raw[24 + i] = static_cast<unsigned char>(hdr.enc_data_size >> (8 * i));
  }

  EXPECT_EQ(written.size(), 48u)
      << "функция WriteHeader записала " << written.size()
      << " байт, а закодированный заголовок занимает ровно 48";
  EXPECT_TRUE(support::BytesEqual(written, ref::EncodeStream(11, raw)))
      << "функция WriteHeader разошлась с эталоном: сдвинуто поле заголовка или заголовок "
         "кодируется не 11 битами на блок";
}

TEST(L0Archiver_WriteHeader, FieldsComeBackThroughReadEntryMeta) {
  hamarc::EntryHeader hdr;
  hdr.data_bits = 13;
  hdr.name_len = 5;
  hdr.enc_name_size = static_cast<uint32_t>(hamarc::EncodedSize(5, 11));
  hdr.original_size = 123456;
  hdr.enc_data_size = hamarc::EncodedSize(123456, 13);

  std::ostringstream out;
  hamarc::WriteHeader(out, hdr);
  hamarc::HammingEncoder name_enc(out, 11);
  name_enc.WriteBytes("hello", 5);
  name_enc.Finish();

  std::istringstream in(out.str());
  hamarc::EntryHeader back;
  std::string name;
  ASSERT_EQ(hamarc::ReadEntryMeta(in, back, name), 1)
      << "функция ReadEntryMeta не разобрала заголовок, который только что написала WriteHeader";
  EXPECT_EQ(back.data_bits, hdr.data_bits) << "поле data_bits пережило запись и чтение неверно";
  EXPECT_EQ(back.name_len, hdr.name_len) << "поле name_len пережило запись и чтение неверно";
  EXPECT_EQ(back.enc_name_size, hdr.enc_name_size) << "поле enc_name_size потерялось";
  EXPECT_EQ(back.original_size, hdr.original_size) << "поле original_size потерялось";
  EXPECT_EQ(back.enc_data_size, hdr.enc_data_size) << "поле enc_data_size потерялось";
  EXPECT_EQ(name, "hello") << "функция ReadEntryMeta вернула не то имя файла";
}

// ------------------------------------------------------------ ReadEntryMeta

TEST(L0Archiver_ReadEntryMeta, ZeroAtEndOfStream) {
  std::istringstream in("");
  hamarc::EntryHeader hdr;
  std::string name;
  EXPECT_EQ(hamarc::ReadEntryMeta(in, hdr, name), 0)
      << "функция ReadEntryMeta на пустом потоке обязана вернуть 0: записи кончились, это не "
         "ошибка";
}

TEST(L0Archiver_ReadEntryMeta, MinusOneOnWrongMagic) {
  hamarc::EntryHeader hdr;
  hdr.magic = 0x31464148;
  std::ostringstream out;
  hamarc::WriteHeader(out, hdr);
  std::istringstream in(out.str());
  hamarc::EntryHeader back;
  std::string name;
  EXPECT_EQ(hamarc::ReadEntryMeta(in, back, name), -1)
      << "функция ReadEntryMeta обязана отвергнуть запись с чужой сигнатурой";
}

TEST(L0Archiver_ReadEntryMeta, MinusOneOnZeroDataBits) {
  hamarc::EntryHeader hdr;
  hdr.data_bits = 0;
  std::ostringstream out;
  hamarc::WriteHeader(out, hdr);
  std::istringstream in(out.str());
  hamarc::EntryHeader back;
  std::string name;
  EXPECT_EQ(hamarc::ReadEntryMeta(in, back, name), -1)
      << "функция ReadEntryMeta обязана отвергнуть запись с нулевым числом битов данных: на ней "
         "дальше случилось бы деление на ноль";
}

TEST(L0Archiver_ReadEntryMeta, MinusOneOnTruncatedHeader) {
  hamarc::EntryHeader hdr;
  std::ostringstream out;
  hamarc::WriteHeader(out, hdr);
  std::istringstream in(out.str().substr(0, 20));
  hamarc::EntryHeader back;
  std::string name;
  EXPECT_EQ(hamarc::ReadEntryMeta(in, back, name), -1)
      << "функция ReadEntryMeta обязана отвергнуть обрезанный заголовок";
}

TEST(L0Archiver_ReadEntryMeta, StopsRightAfterName) {
  hamarc::EntryHeader hdr;
  hdr.name_len = 4;
  hdr.enc_name_size = static_cast<uint32_t>(hamarc::EncodedSize(4, 11));
  std::ostringstream out;
  hamarc::WriteHeader(out, hdr);
  hamarc::HammingEncoder name_enc(out, 11);
  name_enc.WriteBytes("abcd", 4);
  name_enc.Finish();
  out << "ХВОСТ";

  std::istringstream in(out.str());
  hamarc::EntryHeader back;
  std::string name;
  ASSERT_EQ(hamarc::ReadEntryMeta(in, back, name), 1) << "функция ReadEntryMeta не разобрала запись";
  std::string rest((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  EXPECT_EQ(rest, "ХВОСТ")
      << "функция ReadEntryMeta оставила поток не сразу за именем: данные записи начнутся не с "
         "того места";
}

TEST(L0Archiver_ReadEntryMeta, SurvivesOneBitErrorInHeader) {
  hamarc::EntryHeader hdr;
  hdr.data_bits = 11;
  hdr.name_len = 3;
  hdr.enc_name_size = static_cast<uint32_t>(hamarc::EncodedSize(3, 11));
  hdr.original_size = 4242;
  hdr.enc_data_size = hamarc::EncodedSize(4242, 11);
  std::ostringstream out;
  hamarc::WriteHeader(out, hdr);
  hamarc::HammingEncoder name_enc(out, 11);
  name_enc.WriteBytes("abc", 3);
  name_enc.Finish();
  const ref::Bytes clean = BytesOfText(out.str());

  for (uint64_t bit : support::Sweep(clean.size() * 8, 16)) {
    ref::Bytes broken = clean;
    support::FlipBit(broken, bit);
    std::istringstream in(TextOfBytes(broken));
    hamarc::EntryHeader back;
    std::string name;
    ASSERT_EQ(hamarc::ReadEntryMeta(in, back, name), 1)
        << "функция ReadEntryMeta не восстановилась после одиночной ошибки в бите " << bit
        << " заголовка — ради этого заголовок и кодируется Хэммингом";
    ASSERT_EQ(back.original_size, hdr.original_size)
        << "функция ReadEntryMeta после ошибки в бите " << bit << " вернула не тот размер";
    ASSERT_EQ(name, "abc") << "функция ReadEntryMeta после ошибки в бите " << bit
                           << " вернула не то имя";
  }
}

// ----------------------------------------------------------------- WriteEntry

TEST_F(L0Archiver_Files, WriteEntryMatchesReference) {
  for (uint32_t data_bits : WorkSizes()) {
    for (uint64_t size : {uint64_t{0}, uint64_t{1}, uint64_t{13}, support::Scale(1000, 60)}) {
      const ref::Bytes content = support::Pattern(size, static_cast<uint32_t>(size + data_bits));
      support::WriteFile("payload.bin", content);
      std::ostringstream out;
      ASSERT_TRUE(hamarc::WriteEntry(out, "payload.bin", data_bits))
          << "функция WriteEntry не записала запись (" << data_bits << " битов данных, " << size
          << " байт)";
      const ref::Entry entry{"payload.bin", content, data_bits};
      ASSERT_TRUE(support::BytesEqual(BytesOfText(out.str()), ref::EncodeEntry(entry)))
          << "функция WriteEntry разошлась с эталоном (" << data_bits << " битов данных, " << size
          << " байт): проверь порядок «заголовок, имя, данные» и число битов на блок";
    }
  }
}

TEST_F(L0Archiver_Files, WriteEntryStoresOnlyFileName) {
  std::filesystem::create_directories("sub/deep");
  support::WriteText("sub/deep/name.txt", "data");
  std::ostringstream out;
  ASSERT_TRUE(hamarc::WriteEntry(out, "sub/deep/name.txt", 11))
      << "функция WriteEntry не записала файл из подкаталога";
  std::istringstream in(out.str());
  hamarc::EntryHeader hdr;
  std::string name;
  ASSERT_EQ(hamarc::ReadEntryMeta(in, hdr, name), 1) << "запись не разобралась обратно";
  EXPECT_EQ(name, "name.txt")
      << "функция WriteEntry должна класть в архив только имя файла, без пути";
  EXPECT_EQ(hdr.original_size, 4u) << "функция WriteEntry записала не тот исходный размер";
}

TEST_F(L0Archiver_Files, WriteEntryRefusesMissingFile) {
  std::ostringstream out;
  EXPECT_FALSE(hamarc::WriteEntry(out, "no-such-file.bin", 11))
      << "функция WriteEntry обязана вернуть false, если файла нет";
  EXPECT_TRUE(out.str().empty())
      << "функция WriteEntry не должна писать заголовок, если открыть файл не удалось";
}

TEST_F(L0Archiver_Files, WriteEntrySizesAgreeWithHeader) {
  const ref::Bytes content = support::Pattern(support::Scale(5000, 300), 31);
  support::WriteFile("big.bin", content);
  std::ostringstream out;
  ASSERT_TRUE(hamarc::WriteEntry(out, "big.bin", 26)) << "функция WriteEntry не записала запись";
  std::istringstream in(out.str());
  hamarc::EntryHeader hdr;
  std::string name;
  ASSERT_EQ(hamarc::ReadEntryMeta(in, hdr, name), 1) << "запись не разобралась обратно";
  const std::streampos after_meta = in.tellg();
  EXPECT_EQ(hdr.enc_data_size, out.str().size() - static_cast<std::size_t>(after_meta))
      << "функция WriteEntry записала enc_data_size, не сходящийся с реальным объёмом данных: "
         "чтение следующей записи промахнётся";
  EXPECT_EQ(hdr.original_size, content.size())
      << "функция WriteEntry записала не тот исходный размер";
  EXPECT_EQ(hdr.data_bits, 26u) << "функция WriteEntry записала не то число битов данных";
}
