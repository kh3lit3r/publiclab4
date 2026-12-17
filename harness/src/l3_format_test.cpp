// Слой L3: что именно лежит в файле архива. Байты, которые пишет лаба,
// сравниваются с байтами независимого эталона, а поля заголовка вычитываются
// обратно вручную — так видно, какое именно поле уехало.

#include <array>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "archiver.h"
#include "hamming_stream.h"
#include "support.h"

namespace {

// Читает сырые 32 байта заголовка и закодированное имя так же, как это делает
// лаба, но своим кодом.
struct Meta {
  uint32_t magic = 0;
  uint32_t data_bits = 0;
  uint32_t name_len = 0;
  uint32_t enc_name_size = 0;
  uint64_t original_size = 0;
  uint64_t enc_data_size = 0;
  std::string name;
  uint64_t meta_bytes = 0;
};

uint64_t LittleEndian(const ref::Bytes& raw, std::size_t offset, std::size_t width) {
  uint64_t value = 0;
  for (std::size_t i = 0; i < width; ++i) {
    value |= static_cast<uint64_t>(raw[offset + i]) << (8 * i);
  }
  return value;
}

ref::Bytes DecodeStreamBytes(const ref::Bytes& source, std::size_t offset, uint32_t data_bits,
                             uint64_t raw_size) {
  const ref::Shape shape = ref::ShapeOf(data_bits);
  ref::Bits bits;
  const uint64_t blocks = ref::BlockCount(raw_size, data_bits);
  for (uint64_t block = 0; block < blocks; ++block) {
    const std::size_t at = offset + static_cast<std::size_t>(block) * shape.code_bytes;
    const ref::Bytes code(source.begin() + static_cast<std::ptrdiff_t>(at),
                          source.begin() + static_cast<std::ptrdiff_t>(at + shape.code_bytes));
    const ref::Decoded decoded = ref::DecodeBlock(shape, code);
    bits.insert(bits.end(), decoded.data.begin(), decoded.data.end());
  }
  bits.resize(raw_size * 8, 0);
  return ref::BytesOf(bits);
}

Meta ReadMeta(const ref::Bytes& source, std::size_t offset) {
  Meta meta;
  const ref::Bytes raw = DecodeStreamBytes(source, offset, ref::kHeaderDataBits, ref::kRawHeaderSize);
  meta.magic = static_cast<uint32_t>(LittleEndian(raw, 0, 4));
  meta.data_bits = static_cast<uint32_t>(LittleEndian(raw, 4, 4));
  meta.name_len = static_cast<uint32_t>(LittleEndian(raw, 8, 4));
  meta.enc_name_size = static_cast<uint32_t>(LittleEndian(raw, 12, 4));
  meta.original_size = LittleEndian(raw, 16, 8);
  meta.enc_data_size = LittleEndian(raw, 24, 8);
  const uint64_t header_bytes = ref::EncodedSize(ref::kRawHeaderSize, ref::kHeaderDataBits);
  const ref::Bytes name = DecodeStreamBytes(source, offset + static_cast<std::size_t>(header_bytes),
                                            ref::kHeaderDataBits, meta.name_len);
  meta.name.assign(name.begin(), name.end());
  meta.meta_bytes = header_bytes + meta.enc_name_size;
  return meta;
}

class L3Format : public support::TempTest {};

}  // namespace

TEST_F(L3Format, SingleEntryArchiveMatchesReference) {
  for (uint32_t data_bits : {1u, 4u, 11u, 16u, 26u}) {
    for (uint64_t size : {uint64_t{0}, uint64_t{1}, uint64_t{11}, support::Scale(777, 55)}) {
      const ref::Bytes content = support::Pattern(size, static_cast<uint32_t>(size + data_bits));
      support::WriteFile("data.bin", content);
      hamarc::Archiver archiver;
      ASSERT_TRUE(archiver.Create("arc.haf", {"data.bin"}, data_bits))
          << "создание архива отказало при " << data_bits << " битах данных и " << size
          << " байтах содержимого";
      const ref::Entry entry{"data.bin", content, data_bits};
      ASSERT_TRUE(support::BytesEqual(support::ReadFile("arc.haf"), ref::EncodeEntry(entry)))
          << "файл архива разошёлся с эталоном при " << data_bits << " битах данных и " << size
          << " байтах содержимого";
    }
  }
}

TEST_F(L3Format, ManyEntriesGoBackToBack) {
  const std::vector<ref::Entry> entries = {
      {"a.txt", support::Pattern(10, 1), 11},
      {"b.bin", support::Pattern(0, 2), 11},
      {"длинное имя файла.dat", support::Pattern(300, 3), 11},
  };
  std::vector<std::string> names;
  for (const ref::Entry& entry : entries) {
    support::WriteFile(entry.name, entry.content);
    names.push_back(entry.name);
  }
  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("arc.haf", names, 11)) << "создание архива из трёх файлов отказало";
  EXPECT_TRUE(support::BytesEqual(support::ReadFile("arc.haf"), ref::EncodeArchive(entries)))
      << "записи в архиве лежат не подряд или не в том порядке";
}

TEST_F(L3Format, HeaderFieldsAreWhereExpected) {
  const ref::Bytes content = support::Pattern(1000, 9);
  support::WriteFile("data.bin", content);
  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("arc.haf", {"data.bin"}, 26)) << "создание архива отказало";
  const ref::Bytes archive = support::ReadFile("arc.haf");
  const Meta meta = ReadMeta(archive, 0);

  EXPECT_EQ(meta.magic, ref::kMagic)
      << "в начале заголовка должна стоять сигнатура " << ref::kMagic << ", а стоит " << meta.magic;
  EXPECT_EQ(meta.data_bits, 26u)
      << "поле data_bits (смещение 4) должно хранить число битов данных, с которым создавали архив";
  EXPECT_EQ(meta.name_len, 8u)
      << "поле name_len (смещение 8) должно хранить длину имени data.bin, то есть 8";
  EXPECT_EQ(meta.enc_name_size, ref::EncodedSize(8, 11))
      << "поле enc_name_size (смещение 12) должно хранить размер закодированного имени";
  EXPECT_EQ(meta.original_size, content.size())
      << "поле original_size (смещение 16) должно хранить исходный размер файла";
  EXPECT_EQ(meta.enc_data_size, ref::EncodedSize(content.size(), 26))
      << "поле enc_data_size (смещение 24) должно хранить размер закодированных данных";
  EXPECT_EQ(meta.name, "data.bin") << "имя файла хранится сразу за заголовком";
  EXPECT_EQ(archive.size(), meta.meta_bytes + meta.enc_data_size)
      << "длина файла архива не сходится с тем, что обещает заголовок";
}

TEST_F(L3Format, NameIsStoredWithoutDirectory) {
  std::filesystem::create_directories("some/dir");
  support::WriteText("some/dir/inner.txt", "привет");
  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("arc.haf", {"some/dir/inner.txt"}, 11))
      << "создание архива из файла в подкаталоге отказало";
  const Meta meta = ReadMeta(support::ReadFile("arc.haf"), 0);
  EXPECT_EQ(meta.name, "inner.txt")
      << "в архив должно попадать только имя файла, без каталогов: иначе распаковка полезет не "
         "туда";
  EXPECT_EQ(meta.name_len, 9u) << "поле name_len должно совпадать с длиной сохранённого имени";
}

TEST_F(L3Format, HeaderIsAlwaysEncodedWithElevenBits) {
  support::WriteText("data.bin", "содержимое");
  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("arc.haf", {"data.bin"}, 57))
      << "создание архива с 57 битами данных отказало";
  const ref::Bytes archive = support::ReadFile("arc.haf");
  EXPECT_GE(archive.size(), ref::EncodedSize(32, 11))
      << "архив короче закодированного заголовка";
  const ref::Bytes header(archive.begin(),
                          archive.begin() + static_cast<std::ptrdiff_t>(ref::EncodedSize(32, 11)));
  const ref::Bytes raw = DecodeStreamBytes(archive, 0, 11, 32);
  EXPECT_TRUE(support::BytesEqual(header, ref::EncodeStream(11, raw)))
      << "заголовок записи обязан кодироваться 11 битами данных на блок независимо от того, с "
         "каким -b создавали архив: иначе его нечем будет прочитать";
}

TEST_F(L3Format, AppendAddsEntryWithoutTouchingTheFirst) {
  const ref::Entry first{"one.txt", support::Pattern(64, 11), 11};
  const ref::Entry second{"two.txt", support::Pattern(31, 12), 16};
  support::WriteFile(first.name, first.content);
  support::WriteFile(second.name, second.content);

  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("arc.haf", {first.name}, first.data_bits));
  const ref::Bytes after_create = support::ReadFile("arc.haf");
  ASSERT_TRUE(archiver.Append("arc.haf", {second.name}, second.data_bits))
      << "добавление записи отказало";
  const ref::Bytes after_append = support::ReadFile("arc.haf");

  ASSERT_GE(after_append.size(), after_create.size()) << "добавление записи укоротило архив";
  EXPECT_TRUE(support::BytesEqual(ref::Bytes(after_append.begin(),
                                             after_append.begin() +
                                                 static_cast<std::ptrdiff_t>(after_create.size())),
                                  after_create))
      << "добавление записи переписало начало архива: Append обязан дописывать в конец";
  EXPECT_TRUE(support::BytesEqual(after_append, ref::EncodeArchive({first, second})))
      << "архив после добавления разошёлся с эталоном";
}

TEST_F(L3Format, DataBitsFromHeaderIsUsedOnReading) {
  const ref::Bytes content = support::Pattern(200, 13);
  support::WriteFile("data.bin", content);
  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("arc.haf", {"data.bin"}, 26))
      << "создание архива с 26 битами данных отказало";
  std::filesystem::remove("data.bin");
  ASSERT_TRUE(archiver.Extract("arc.haf", {}))
      << "распаковка архива, созданного не с 11 битами, отказала: число битов берётся из "
         "заголовка записи, а не из умолчания";
  EXPECT_TRUE(support::BytesEqual(support::ReadFile("data.bin"), content))
      << "распакованные данные не совпали с исходными";
}
