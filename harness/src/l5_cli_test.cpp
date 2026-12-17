// Слой L5: собранный бинарник лабы запускается отдельным процессом — ровно так,
// как его будут проверять руками. Эта программа не линкуется с кодом лабы
// вообще, поэтому ловит и то, что ломается только в bin/main.cpp.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "support.h"

#ifndef HAMARC_EXE
#error "HAMARC_EXE не задан: смотри target_compile_definitions в CMakeLists.txt"
#endif

namespace fs = std::filesystem;

namespace {

class L5Cli : public support::TempTest {
 protected:
  support::RunResult Hamarc(const std::vector<std::string>& args) {
    std::vector<std::string> command = {HAMARC_EXE};
    for (const std::string& arg : args) command.push_back(arg);
    return support::Run(command, dir_);
  }
};

}  // namespace

TEST_F(L5Cli, NoArgumentsIsAnError) {
  const support::RunResult result = Hamarc({});
  EXPECT_EQ(result.code, 1) << "запуск без аргументов обязан дать код 1";
  EXPECT_FALSE(result.err.empty()) << "запуск без аргументов обязан что-то написать в stderr";
  EXPECT_TRUE(result.out.empty()) << "запуск без аргументов не должен писать в stdout";
}

TEST_F(L5Cli, ModeWithoutArchiveIsAnError) {
  const support::RunResult no_archive = Hamarc({"-c", "file.txt"});
  EXPECT_EQ(no_archive.code, 1) << "режим без -f обязан дать код 1: архив некуда писать";
  EXPECT_FALSE(no_archive.err.empty())
      << "режим без -f — это неверные аргументы, программа обязана сказать об этом в stderr, а не "
         "молча пытаться работать с пустым именем архива";

  const support::RunResult no_mode = Hamarc({"-f", "arc.haf"});
  EXPECT_EQ(no_mode.code, 1) << "имя архива без режима обязано дать код 1";
  EXPECT_FALSE(no_mode.err.empty())
      << "имя архива без режима — это неверные аргументы, программа обязана сказать об этом в "
         "stderr";
}

TEST_F(L5Cli, ShortOptionsRoundTrip) {
  const ref::Bytes first = support::Pattern(support::Scale(4000, 200), 1);
  const ref::Bytes second = support::Pattern(9, 2);
  support::WriteFile(dir_ / "one.bin", first);
  support::WriteFile(dir_ / "two.bin", second);

  const support::RunResult created = Hamarc({"-c", "-f", "arc.haf", "one.bin", "two.bin"});
  ASSERT_EQ(created.code, 0) << "создание архива дало код " << created.code << ", stderr: "
                             << created.err;
  ASSERT_TRUE(fs::exists(dir_ / "arc.haf")) << "архив не появился";
  EXPECT_TRUE(support::BytesEqual(
      support::ReadFile(dir_ / "arc.haf"),
      ref::EncodeArchive({{"one.bin", first, 11}, {"two.bin", second, 11}})))
      << "файл архива, созданный через командную строку, разошёлся с эталоном";

  const support::RunResult listed = Hamarc({"-l", "-f", "arc.haf"});
  EXPECT_EQ(listed.code, 0) << "просмотр списка дал код " << listed.code;
  EXPECT_EQ(listed.out, "one.bin\ntwo.bin\n") << "в списке не те имена";

  fs::remove(dir_ / "one.bin");
  fs::remove(dir_ / "two.bin");
  const support::RunResult extracted = Hamarc({"-x", "-f", "arc.haf"});
  EXPECT_EQ(extracted.code, 0) << "распаковка дала код " << extracted.code;
  EXPECT_TRUE(support::BytesEqual(support::ReadFile(dir_ / "one.bin"), first))
      << "распакованный первый файл не совпал";
  EXPECT_TRUE(support::BytesEqual(support::ReadFile(dir_ / "two.bin"), second))
      << "распакованный второй файл не совпал";
}

TEST_F(L5Cli, LongOptionsWorkTheSame) {
  const ref::Bytes content = support::Pattern(64, 3);
  support::WriteFile(dir_ / "data.bin", content);
  ASSERT_EQ(Hamarc({"--create", "--file=arc.haf", "data.bin"}).code, 0)
      << "длинные опции --create и --file= не сработали";
  EXPECT_EQ(Hamarc({"--list", "--file=arc.haf"}).out, "data.bin\n")
      << "длинная опция --list напечатала не то";
  fs::remove(dir_ / "data.bin");
  ASSERT_EQ(Hamarc({"--extract", "--file=arc.haf"}).code, 0) << "длинная опция --extract не сработала";
  EXPECT_TRUE(support::BytesEqual(support::ReadFile(dir_ / "data.bin"), content))
      << "распаковка длинными опциями испортила данные";
}

TEST_F(L5Cli, BitsOptionChangesStoredFormat) {
  const ref::Bytes content = support::Pattern(200, 4);
  support::WriteFile(dir_ / "data.bin", content);
  ASSERT_EQ(Hamarc({"-c", "-f", "short.haf", "-b", "4", "data.bin"}).code, 0)
      << "опция -b 4 не сработала";
  ASSERT_EQ(Hamarc({"-c", "-f", "wide.haf", "--bits=26", "data.bin"}).code, 0)
      << "опция --bits=26 не сработала";

  EXPECT_TRUE(support::BytesEqual(support::ReadFile(dir_ / "short.haf"),
                                  ref::EncodeArchive({{"data.bin", content, 4}})))
      << "архив с -b 4 разошёлся с эталоном";
  EXPECT_TRUE(support::BytesEqual(support::ReadFile(dir_ / "wide.haf"),
                                  ref::EncodeArchive({{"data.bin", content, 26}})))
      << "архив с --bits=26 разошёлся с эталоном";
  EXPECT_GT(fs::file_size(dir_ / "short.haf"), fs::file_size(dir_ / "wide.haf"))
      << "чем меньше битов данных на блок, тем больше накладные расходы: архив с -b 4 обязан быть "
         "толще архива с --bits=26";

  fs::remove(dir_ / "data.bin");
  ASSERT_EQ(Hamarc({"-x", "-f", "short.haf"}).code, 0) << "архив с -b 4 не распаковался";
  EXPECT_TRUE(support::BytesEqual(support::ReadFile(dir_ / "data.bin"), content))
      << "архив с -b 4 распаковался неверно";
}

TEST_F(L5Cli, AppendAndDeleteFromCommandLine) {
  support::WriteFile(dir_ / "a.bin", support::Pattern(30, 5));
  support::WriteFile(dir_ / "b.bin", support::Pattern(40, 6));
  ASSERT_EQ(Hamarc({"-c", "-f", "arc.haf", "a.bin"}).code, 0);
  ASSERT_EQ(Hamarc({"-a", "-f", "arc.haf", "b.bin"}).code, 0) << "опция -a не сработала";
  EXPECT_EQ(Hamarc({"-l", "-f", "arc.haf"}).out, "a.bin\nb.bin\n")
      << "после -a в архиве не те записи";
  ASSERT_EQ(Hamarc({"-d", "-f", "arc.haf", "a.bin"}).code, 0) << "опция -d не сработала";
  EXPECT_EQ(Hamarc({"-l", "-f", "arc.haf"}).out, "b.bin\n") << "после -d в архиве не те записи";
}

TEST_F(L5Cli, ConcatenateFromCommandLine) {
  support::WriteFile(dir_ / "a.bin", support::Pattern(30, 7));
  support::WriteFile(dir_ / "b.bin", support::Pattern(40, 8));
  ASSERT_EQ(Hamarc({"-c", "-f", "first.haf", "a.bin"}).code, 0);
  ASSERT_EQ(Hamarc({"-c", "-f", "second.haf", "b.bin"}).code, 0);

  const support::RunResult one_input = Hamarc({"-A", "-f", "both.haf", "first.haf"});
  EXPECT_EQ(one_input.code, 1) << "склейка одного архива обязана дать код 1";
  EXPECT_FALSE(one_input.err.empty()) << "склейка одного архива обязана объяснить причину в stderr";

  ASSERT_EQ(Hamarc({"-A", "-f", "both.haf", "first.haf", "second.haf"}).code, 0)
      << "склейка двух архивов не сработала";
  EXPECT_EQ(Hamarc({"-l", "-f", "both.haf"}).out, "a.bin\nb.bin\n")
      << "в склеенном архиве не те записи";
}

TEST_F(L5Cli, ExtractsOnlyNamedFile) {
  support::WriteText(dir_ / "one.txt", "один");
  support::WriteText(dir_ / "two.txt", "два");
  ASSERT_EQ(Hamarc({"-c", "-f", "arc.haf", "one.txt", "two.txt"}).code, 0);
  fs::remove(dir_ / "one.txt");
  fs::remove(dir_ / "two.txt");
  ASSERT_EQ(Hamarc({"-x", "-f", "arc.haf", "two.txt"}).code, 0) << "выборочная распаковка не сработала";
  EXPECT_TRUE(fs::exists(dir_ / "two.txt")) << "запрошенный файл не распакован";
  EXPECT_FALSE(fs::exists(dir_ / "one.txt")) << "распакован файл, о котором не просили";
}

TEST_F(L5Cli, MissingArchiveIsAnError) {
  EXPECT_EQ(Hamarc({"-l", "-f", "no-such.haf"}).code, 1)
      << "просмотр несуществующего архива обязан дать код 1";
  EXPECT_EQ(Hamarc({"-x", "-f", "no-such.haf"}).code, 1)
      << "распаковка несуществующего архива обязана дать код 1";
  EXPECT_EQ(Hamarc({"-c", "-f", "arc.haf", "no-such-input.bin"}).code, 1)
      << "упаковка несуществующего файла обязана дать код 1";
}

TEST_F(L5Cli, OneBitErrorPerBlockIsRepaired) {
  const ref::Bytes content = support::Pattern(support::Scale(2000, 250), 9);
  support::WriteFile(dir_ / "data.bin", content);
  ASSERT_EQ(Hamarc({"-c", "-f", "clean.haf", "data.bin"}).code, 0);
  const ref::Bytes clean = support::ReadFile(dir_ / "clean.haf");
  fs::remove(dir_ / "data.bin");

  for (uint64_t offset : support::Sweep(16, 3)) {
    ref::Bytes broken = clean;
    for (std::size_t block = 0; block * 2 < broken.size(); ++block) {
      support::FlipBit(broken, block * 16 + offset);
    }
    support::WriteFile(dir_ / "broken.haf", broken);
    const support::RunResult result = Hamarc({"-x", "-f", "broken.haf"});
    ASSERT_EQ(result.code, 0) << "архив с одиночной ошибкой в каждом блоке (бит " << offset
                              << ") обязан распаковаться, а получился код " << result.code;
    ASSERT_TRUE(support::BytesEqual(support::ReadFile(dir_ / "data.bin"), content))
        << "данные после исправления одиночных ошибок (бит " << offset << ") не совпали";
    fs::remove(dir_ / "data.bin");
  }
}

TEST_F(L5Cli, TwoBitErrorsAreRefused) {
  support::WriteFile(dir_ / "data.bin", support::Pattern(support::Scale(600, 120), 10));
  ASSERT_EQ(Hamarc({"-c", "-f", "clean.haf", "data.bin"}).code, 0);
  ref::Bytes broken = support::ReadFile(dir_ / "clean.haf");
  const std::size_t last_block = broken.size() / 2 - 1;
  support::FlipBit(broken, last_block * 16 + 0);
  support::FlipBit(broken, last_block * 16 + 7);
  support::WriteFile(dir_ / "broken.haf", broken);
  fs::remove(dir_ / "data.bin");
  EXPECT_EQ(Hamarc({"-x", "-f", "broken.haf"}).code, 1)
      << "архив с двойной ошибкой в блоке обязан дать код 1, а не тихо отдать испорченные данные";
}

TEST_F(L5Cli, UnknownOptionBecomesFileName) {
  const support::RunResult result = Hamarc({"-c", "-f", "arc.haf", "--no-such-option"});
  EXPECT_EQ(result.code, 1)
      << "незнакомая опция попадает в список файлов, такого файла нет, значит код 1";
}
