// Слой L4: операции архиватора через публичный интерфейс lib/archiver.h.
// Здесь же проверяется главное свойство формата: архив с одиночными ошибками
// распаковывается правильно, а с двойной ошибкой в блоке — честно отказывает.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "archiver.h"
#include "support.h"

namespace fs = std::filesystem;

namespace {

// Archiver::List печатает в std::cout, поэтому вывод приходится перехватывать.
std::string ListOf(const std::string& path, bool& ok) {
  std::ostringstream sink;
  std::streambuf* saved = std::cout.rdbuf(sink.rdbuf());
  hamarc::Archiver archiver;
  ok = archiver.List(path);
  std::cout.rdbuf(saved);
  return sink.str();
}

class L4Operations : public support::TempTest {};

}  // namespace

TEST_F(L4Operations, CreateListExtractRoundTrip) {
  const ref::Bytes big = support::Pattern(support::Scale(20000, 900), 1);
  const ref::Bytes small = support::Pattern(3, 2);
  support::WriteFile("big.bin", big);
  support::WriteFile("small.bin", small);
  support::WriteFile("empty.bin", ref::Bytes{});

  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("arc.haf", {"big.bin", "small.bin", "empty.bin"}, 11))
      << "Archiver::Create отказался создавать архив";

  bool ok = false;
  EXPECT_EQ(ListOf("arc.haf", ok), "big.bin\nsmall.bin\nempty.bin\n")
      << "Archiver::List напечатал не тот список";
  EXPECT_TRUE(ok) << "Archiver::List вернул false на исправном архиве";

  fs::remove("big.bin");
  fs::remove("small.bin");
  fs::remove("empty.bin");

  ASSERT_TRUE(archiver.Extract("arc.haf", {})) << "Archiver::Extract отказался распаковывать";
  EXPECT_TRUE(support::BytesEqual(support::ReadFile("big.bin"), big))
      << "Archiver::Extract испортил большой файл";
  EXPECT_TRUE(support::BytesEqual(support::ReadFile("small.bin"), small))
      << "Archiver::Extract испортил маленький файл";
  ASSERT_TRUE(fs::exists("empty.bin")) << "Archiver::Extract потерял пустой файл";
  EXPECT_EQ(fs::file_size("empty.bin"), 0u) << "Archiver::Extract дописал что-то в пустой файл";
}

TEST_F(L4Operations, ExtractTakesOnlyAskedFiles) {
  support::WriteText("one.txt", "первый");
  support::WriteText("two.txt", "второй");
  support::WriteText("three.txt", "третий");
  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("arc.haf", {"one.txt", "two.txt", "three.txt"}, 11));
  fs::remove("one.txt");
  fs::remove("two.txt");
  fs::remove("three.txt");

  ASSERT_TRUE(archiver.Extract("arc.haf", {"two.txt"}))
      << "Archiver::Extract отказался доставать один файл";
  EXPECT_TRUE(fs::exists("two.txt")) << "Archiver::Extract не достал запрошенный файл";
  EXPECT_FALSE(fs::exists("one.txt"))
      << "Archiver::Extract достал файл, о котором не просили (запись до нужной)";
  EXPECT_FALSE(fs::exists("three.txt"))
      << "Archiver::Extract достал файл, о котором не просили (запись после нужной)";
}

TEST_F(L4Operations, ExtractOverwritesExistingFile) {
  const ref::Bytes content = support::Pattern(17, 30);
  support::WriteFile("data.bin", content);
  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("arc.haf", {"data.bin"}, 11));
  support::WriteFile("data.bin", support::Pattern(500, 31));
  ASSERT_TRUE(archiver.Extract("arc.haf", {})) << "Archiver::Extract отказался распаковывать";
  EXPECT_TRUE(support::BytesEqual(support::ReadFile("data.bin"), content))
      << "Archiver::Extract обязан затирать файл, а не дописывать в конец существующего";
}

TEST_F(L4Operations, AppendReportsMissingFile) {
  support::WriteFile("a.bin", support::Pattern(20, 32));
  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("arc.haf", {"a.bin"}, 11));
  EXPECT_FALSE(archiver.Append("arc.haf", {"no-such.bin"}, 11))
      << "Archiver::Append обязан вернуть false, если дописываемого файла нет";
  EXPECT_FALSE(archiver.Append("arc.haf", {"a.bin", "no-such.bin"}, 11))
      << "Archiver::Append обязан вернуть false, если хотя бы одного файла из списка нет";
}

TEST_F(L4Operations, AppendKeepsOldEntries) {
  support::WriteFile("one.bin", support::Pattern(100, 3));
  support::WriteFile("two.bin", support::Pattern(50, 4));
  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("arc.haf", {"one.bin"}, 11));
  ASSERT_TRUE(archiver.Append("arc.haf", {"two.bin"}, 26))
      << "Archiver::Append отказался дописывать запись";

  bool ok = false;
  EXPECT_EQ(ListOf("arc.haf", ok), "one.bin\ntwo.bin\n")
      << "Archiver::Append потерял или переставил записи";

  const ref::Bytes one = support::ReadFile("one.bin");
  const ref::Bytes two = support::ReadFile("two.bin");
  fs::remove("one.bin");
  fs::remove("two.bin");
  ASSERT_TRUE(archiver.Extract("arc.haf", {}));
  EXPECT_TRUE(support::BytesEqual(support::ReadFile("one.bin"), one))
      << "после Append первая запись перестала читаться правильно";
  EXPECT_TRUE(support::BytesEqual(support::ReadFile("two.bin"), two))
      << "дописанная запись читается неправильно (у неё своё число битов данных)";
}

TEST_F(L4Operations, DeleteRemovesOnlyAskedEntries) {
  const ref::Bytes first = support::Pattern(200, 5);
  const ref::Bytes second = support::Pattern(77, 6);
  const ref::Bytes third = support::Pattern(1, 7);
  support::WriteFile("a.bin", first);
  support::WriteFile("b.bin", second);
  support::WriteFile("c.bin", third);
  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("arc.haf", {"a.bin", "b.bin", "c.bin"}, 11));

  ASSERT_TRUE(archiver.Delete("arc.haf", {"b.bin"})) << "Archiver::Delete отказался удалять запись";
  bool ok = false;
  EXPECT_EQ(ListOf("arc.haf", ok), "a.bin\nc.bin\n")
      << "Archiver::Delete удалил не ту запись или испортил список";

  fs::remove("a.bin");
  fs::remove("b.bin");
  fs::remove("c.bin");
  ASSERT_TRUE(archiver.Extract("arc.haf", {})) << "после Archiver::Delete архив перестал читаться";
  EXPECT_TRUE(support::BytesEqual(support::ReadFile("a.bin"), first))
      << "Archiver::Delete испортил запись до удалённой";
  EXPECT_TRUE(support::BytesEqual(support::ReadFile("c.bin"), third))
      << "Archiver::Delete испортил запись после удалённой";
  EXPECT_FALSE(fs::exists("b.bin")) << "Archiver::Delete на самом деле не удалил запись";
}

TEST_F(L4Operations, DeleteWithoutNamesChangesNothing) {
  support::WriteFile("a.bin", support::Pattern(20, 8));
  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("arc.haf", {"a.bin"}, 11));
  const ref::Bytes before = support::ReadFile("arc.haf");
  EXPECT_TRUE(archiver.Delete("arc.haf", {}))
      << "Archiver::Delete с пустым списком должен просто ничего не делать";
  EXPECT_TRUE(support::BytesEqual(support::ReadFile("arc.haf"), before))
      << "Archiver::Delete с пустым списком изменил архив";
  EXPECT_FALSE(fs::exists("arc.haf.tmp"))
      << "Archiver::Delete оставил за собой временный файл";
}

TEST_F(L4Operations, DeleteLeavesNoTemporaryFile) {
  support::WriteFile("a.bin", support::Pattern(20, 9));
  support::WriteFile("b.bin", support::Pattern(20, 10));
  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("arc.haf", {"a.bin", "b.bin"}, 11));
  ASSERT_TRUE(archiver.Delete("arc.haf", {"a.bin"}));
  EXPECT_FALSE(fs::exists("arc.haf.tmp"))
      << "Archiver::Delete оставил за собой временный файл arc.haf.tmp";
}

TEST_F(L4Operations, ConcatenateJoinsArchives) {
  support::WriteFile("a.bin", support::Pattern(120, 11));
  support::WriteFile("b.bin", support::Pattern(13, 12));
  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("first.haf", {"a.bin"}, 11));
  ASSERT_TRUE(archiver.Create("second.haf", {"b.bin"}, 26));
  ASSERT_TRUE(archiver.Concatenate("both.haf", "first.haf", "second.haf"))
      << "Archiver::Concatenate отказался склеивать архивы";

  bool ok = false;
  EXPECT_EQ(ListOf("both.haf", ok), "a.bin\nb.bin\n")
      << "в склеенном архиве оказались не те записи";
  const ref::Bytes a = support::ReadFile("a.bin");
  const ref::Bytes b = support::ReadFile("b.bin");
  fs::remove("a.bin");
  fs::remove("b.bin");
  ASSERT_TRUE(archiver.Extract("both.haf", {})) << "склеенный архив не распаковывается";
  EXPECT_TRUE(support::BytesEqual(support::ReadFile("a.bin"), a))
      << "первая часть склеенного архива читается неправильно";
  EXPECT_TRUE(support::BytesEqual(support::ReadFile("b.bin"), b))
      << "вторая часть склеенного архива читается неправильно";
}

TEST_F(L4Operations, MissingFilesAreReported) {
  hamarc::Archiver archiver;
  EXPECT_FALSE(archiver.Create("arc.haf", {"no-such.bin"}, 11))
      << "Archiver::Create обязан вернуть false, если входного файла нет";
  bool ok = true;
  ListOf("no-such.haf", ok);
  EXPECT_FALSE(ok) << "Archiver::List обязан вернуть false, если архива нет";
  EXPECT_FALSE(archiver.Extract("no-such.haf", {}))
      << "Archiver::Extract обязан вернуть false, если архива нет";
  EXPECT_FALSE(archiver.Concatenate("out.haf", "no-such.haf", "no-such-2.haf"))
      << "Archiver::Concatenate обязан вернуть false, если входных архивов нет";
}

TEST_F(L4Operations, GarbageInsteadOfArchiveIsReported) {
  support::WriteText("arc.haf", "это не архив, а просто текст подлиннее заголовка записи");
  bool ok = true;
  ListOf("arc.haf", ok);
  EXPECT_FALSE(ok)
      << "Archiver::List обязан отличить чужой файл от архива: сигнатура записи не совпадёт";
  hamarc::Archiver archiver;
  EXPECT_FALSE(archiver.Extract("arc.haf", {}))
      << "Archiver::Extract обязан отказаться читать чужой файл";
}

TEST_F(L4Operations, OneBitErrorPerBlockSurvivesExtraction) {
  const ref::Bytes content = support::Pattern(support::Scale(3000, 300), 13);
  support::WriteFile("data.bin", content);
  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("clean.haf", {"data.bin"}, 11));
  const ref::Bytes clean = support::ReadFile("clean.haf");
  fs::remove("data.bin");

  for (uint64_t offset : support::Sweep(16, 4)) {
    ref::Bytes broken = clean;
    for (std::size_t block = 0; block * 2 < broken.size(); ++block) {
      support::FlipBit(broken, block * 16 + offset);
    }
    support::WriteFile("broken.haf", broken);
    ASSERT_TRUE(archiver.Extract("broken.haf", {}))
        << "архив с одной ошибкой в каждом блоке (бит " << offset
        << " блока) обязан распаковываться: ради этого всё и кодируется Хэммингом";
    ASSERT_TRUE(support::BytesEqual(support::ReadFile("data.bin"), content))
        << "данные после исправления одиночных ошибок (бит " << offset << " блока) не совпали";
    fs::remove("data.bin");
  }
}

TEST_F(L4Operations, TwoBitErrorsInDataBlockAreRefused) {
  const ref::Bytes content = support::Pattern(support::Scale(600, 120), 14);
  support::WriteFile("data.bin", content);
  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("clean.haf", {"data.bin"}, 11));
  const ref::Bytes clean = support::ReadFile("clean.haf");
  const std::size_t first_data_block = (48 + ref::EncodedSize(8, 11)) / 2;

  for (uint64_t block : support::Sweep(clean.size() / 2 - first_data_block, 4)) {
    ref::Bytes broken = clean;
    support::FlipBit(broken, (first_data_block + block) * 16 + 1);
    support::FlipBit(broken, (first_data_block + block) * 16 + 6);
    support::WriteFile("broken.haf", broken);
    fs::remove("data.bin");
    ASSERT_FALSE(archiver.Extract("broken.haf", {}))
        << "две ошибки в блоке данных номер " << block
        << " обязаны кончиться отказом, а не тихо испорченным файлом";
  }
}

TEST_F(L4Operations, TwoBitErrorsInHeaderAreRefused) {
  support::WriteFile("data.bin", support::Pattern(100, 15));
  hamarc::Archiver archiver;
  ASSERT_TRUE(archiver.Create("clean.haf", {"data.bin"}, 11));
  const ref::Bytes clean = support::ReadFile("clean.haf");
  for (uint64_t block : support::Sweep(24, 4)) {
    ref::Bytes broken = clean;
    support::FlipBit(broken, block * 16 + 3);
    support::FlipBit(broken, block * 16 + 11);
    support::WriteFile("broken.haf", broken);
    bool ok = true;
    ListOf("broken.haf", ok);
    ASSERT_FALSE(ok) << "две ошибки в блоке " << block
                     << " заголовка обязаны кончиться отказом, а не выдумыванием полей";
  }
}
