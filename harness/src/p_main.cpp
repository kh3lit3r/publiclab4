// Слой L0 для bin/main.cpp: разбор аргументов и диспетчер команд по отдельности.
//
// ParseArgs, RunCommand, Options и Mode лежат в анонимном пространстве имён,
// поэтому файл подключается сюда директивой #include. Заодно подменяется имя
// main: в файле лабы это точка входа программы, а здесь точка входа своя, с
// печатью подсказки «ищи баг здесь». Под именем LabMain ту же функцию можно
// вызывать прямо из теста и проверять коды возврата, не запуская процесс.

#include <cstddef>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "support.h"

#define main LabMain
#include "main.cpp"  // NOLINT
#undef main

namespace {

// ParseArgs принимает argc/argv, поэтому аргументы раскладываются в массив
// указателей; нулевой элемент — имя программы, его разбор обязан пропускать.
Options Parse(const std::vector<std::string>& args) {
  std::vector<std::string> storage;
  storage.push_back("hamarc");
  for (const std::string& arg : args) storage.push_back(arg);
  std::vector<char*> argv;
  for (std::string& item : storage) argv.push_back(item.data());
  return ParseArgs(static_cast<int>(argv.size()), argv.data());
}

int CallLabMain(const std::vector<std::string>& args) {
  std::vector<std::string> storage;
  storage.push_back("hamarc");
  for (const std::string& arg : args) storage.push_back(arg);
  std::vector<char*> argv;
  for (std::string& item : storage) argv.push_back(item.data());
  return LabMain(static_cast<int>(argv.size()), argv.data());
}

std::string ModeName(Mode mode) {
  switch (mode) {
    case Mode::kNone: return "kNone";
    case Mode::kCreate: return "kCreate";
    case Mode::kList: return "kList";
    case Mode::kExtract: return "kExtract";
    case Mode::kAppend: return "kAppend";
    case Mode::kDelete: return "kDelete";
    case Mode::kConcatenate: return "kConcatenate";
  }
  return "???";
}

// Подменяет cout и cerr на время жизни, чтобы ловить вывод функций лабы.
class Captured {
 public:
  Captured() : out_(std::cout.rdbuf(sink_out_.rdbuf())), err_(std::cerr.rdbuf(sink_err_.rdbuf())) {}
  ~Captured() {
    std::cout.rdbuf(out_);
    std::cerr.rdbuf(err_);
  }
  std::string out() { return sink_out_.str(); }
  std::string err() { return sink_err_.str(); }

 private:
  std::ostringstream sink_out_;
  std::ostringstream sink_err_;
  std::streambuf* out_;
  std::streambuf* err_;
};

class L0Main_Run : public support::TempTest {};

}  // namespace

// ------------------------------------------------------------- ParseArgs

TEST(L0Main_ParseArgs, DefaultsAreEmpty) {
  const Options opts = Parse({});
  EXPECT_EQ(ModeName(opts.mode), "kNone")
      << "функция ParseArgs без аргументов обязана оставить режим пустым";
  EXPECT_EQ(opts.archive_file, "") << "функция ParseArgs без аргументов придумала имя архива";
  EXPECT_TRUE(opts.files.empty()) << "функция ParseArgs без аргументов придумала файлы";
  EXPECT_EQ(opts.data_bits, 11u)
      << "функция ParseArgs должна брать число битов из Archiver::kDefaultDataBits, то есть 11";
}

TEST(L0Main_ParseArgs, EveryModeFlag) {
  const std::vector<std::pair<std::string, std::string>> cases = {
      {"-c", "kCreate"},  {"--create", "kCreate"},
      {"-l", "kList"},    {"--list", "kList"},
      {"-x", "kExtract"}, {"--extract", "kExtract"},
      {"-a", "kAppend"},  {"--append", "kAppend"},
      {"-d", "kDelete"},  {"--delete", "kDelete"},
      {"-A", "kConcatenate"}, {"--concatenate", "kConcatenate"}};
  for (const auto& [flag, expected] : cases) {
    const Options opts = Parse({flag});
    ASSERT_EQ(ModeName(opts.mode), expected)
        << "функция ParseArgs разобрала флаг " << flag << " как " << ModeName(opts.mode)
        << ", ожидалось " << expected;
    ASSERT_TRUE(opts.files.empty())
        << "функция ParseArgs положила флаг " << flag << " ещё и в список файлов";
  }
}

TEST(L0Main_ParseArgs, ShortFlagsAreCaseSensitive) {
  EXPECT_EQ(ModeName(Parse({"-A"}).mode), "kConcatenate")
      << "функция ParseArgs: -A это склейка архивов";
  EXPECT_EQ(ModeName(Parse({"-a"}).mode), "kAppend")
      << "функция ParseArgs: -a это добавление файлов, регистр флага различается";
}

TEST(L0Main_ParseArgs, ArchiveFileForms) {
  EXPECT_EQ(Parse({"-f", "arc.haf"}).archive_file, "arc.haf")
      << "функция ParseArgs не взяла имя архива из -f";
  EXPECT_EQ(Parse({"--file=arc.haf"}).archive_file, "arc.haf")
      << "функция ParseArgs не взяла имя архива из --file=";
  EXPECT_EQ(Parse({"--file="}).archive_file, "")
      << "функция ParseArgs должна отрезать ровно семь символов --file=";
  EXPECT_EQ(Parse({"--file=--bits=3"}).archive_file, "--bits=3")
      << "функция ParseArgs должна брать всё, что стоит после --file=, как имя";
  EXPECT_TRUE(Parse({"-f", "arc.haf"}).files.empty())
      << "функция ParseArgs положила имя архива ещё и в список файлов";
}

TEST(L0Main_ParseArgs, DataBitsForms) {
  EXPECT_EQ(Parse({"-b", "7"}).data_bits, 7u)
      << "функция ParseArgs не взяла число битов из -b";
  EXPECT_EQ(Parse({"--bits=7"}).data_bits, 7u)
      << "функция ParseArgs не взяла число битов из --bits=";
  EXPECT_EQ(Parse({"--bits=26"}).data_bits, 26u)
      << "функция ParseArgs не справилась с двузначным числом битов";
  EXPECT_TRUE(Parse({"-b", "7"}).files.empty())
      << "функция ParseArgs положила значение -b ещё и в список файлов";
}

TEST(L0Main_ParseArgs, PlainArgumentsBecomeFiles) {
  const Options opts = Parse({"-c", "-f", "arc.haf", "one.txt", "dir/two.bin", "-b", "11"});
  ASSERT_EQ(opts.files.size(), 2u)
      << "функция ParseArgs набрала " << opts.files.size() << " файлов, ожидалось 2";
  EXPECT_EQ(opts.files[0], "one.txt") << "функция ParseArgs перепутала порядок файлов";
  EXPECT_EQ(opts.files[1], "dir/two.bin") << "функция ParseArgs перепутала порядок файлов";
  EXPECT_EQ(opts.archive_file, "arc.haf") << "функция ParseArgs потеряла имя архива";
  EXPECT_EQ(ModeName(opts.mode), "kCreate") << "функция ParseArgs потеряла режим";
}

TEST(L0Main_ParseArgs, LastModeWins) {
  EXPECT_EQ(ModeName(Parse({"-c", "-l"}).mode), "kList")
      << "функция ParseArgs при двух режимах должна оставить последний";
}

TEST(L0Main_ParseArgs, ProgramNameIsSkipped) {
  std::string name = "-c";
  std::vector<char*> argv = {name.data()};
  const Options opts = ParseArgs(1, argv.data());
  EXPECT_EQ(ModeName(opts.mode), "kNone")
      << "функция ParseArgs обязана начинать с argv[1]: нулевой аргумент — имя программы";
}

TEST(L0Main_ParseArgs, DanglingValueFlagsBecomeFiles) {
  const Options trailing_f = Parse({"-f"});
  EXPECT_EQ(trailing_f.archive_file, "")
      << "функция ParseArgs не должна читать значение за концом списка аргументов";
  ASSERT_EQ(trailing_f.files.size(), 1u)
      << "функция ParseArgs потеряла последний -f: без значения он уходит в список файлов";
  EXPECT_EQ(trailing_f.files[0], "-f");

  const Options trailing_b = Parse({"-b"});
  EXPECT_EQ(trailing_b.data_bits, 11u)
      << "функция ParseArgs не должна читать значение за концом списка аргументов";
  ASSERT_EQ(trailing_b.files.size(), 1u) << "функция ParseArgs потеряла последний -b";
  EXPECT_EQ(trailing_b.files[0], "-b");
}

// ------------------------------------------------------------ RunCommand

TEST_F(L0Main_Run, CreateThenListThenExtract) {
  const ref::Bytes first = support::Pattern(1234, 1);
  const ref::Bytes second = support::Pattern(7, 2);
  support::WriteFile("one.txt", first);
  support::WriteFile("two.txt", second);

  Options create;
  create.mode = Mode::kCreate;
  create.archive_file = "arc.haf";
  create.files = {"one.txt", "two.txt"};
  EXPECT_TRUE(RunCommand(create))
      << "функция RunCommand в режиме kCreate должна звать Archiver::Create и вернуть true";
  EXPECT_TRUE(std::filesystem::exists("arc.haf"))
      << "функция RunCommand в режиме kCreate не создала архив";

  Options list;
  list.mode = Mode::kList;
  list.archive_file = "arc.haf";
  std::string printed;
  {
    Captured capture;
    EXPECT_TRUE(RunCommand(list)) << "функция RunCommand в режиме kList вернула false";
    printed = capture.out();
  }
  EXPECT_EQ(printed, "one.txt\ntwo.txt\n")
      << "функция RunCommand в режиме kList напечатала не те имена или не в том порядке";

  std::filesystem::remove("one.txt");
  std::filesystem::remove("two.txt");

  Options extract;
  extract.mode = Mode::kExtract;
  extract.archive_file = "arc.haf";
  EXPECT_TRUE(RunCommand(extract)) << "функция RunCommand в режиме kExtract вернула false";
  ASSERT_TRUE(std::filesystem::exists("one.txt") && std::filesystem::exists("two.txt"))
      << "функция RunCommand в режиме kExtract достала не все файлы";
  EXPECT_TRUE(support::BytesEqual(support::ReadFile("one.txt"), first))
      << "функция RunCommand в режиме kExtract вернула не то содержимое первого файла";
  EXPECT_TRUE(support::BytesEqual(support::ReadFile("two.txt"), second))
      << "функция RunCommand в режиме kExtract вернула не то содержимое второго файла";
}

TEST_F(L0Main_Run, AppendAndDelete) {
  support::WriteText("one.txt", "один");
  support::WriteText("two.txt", "два");

  Options create;
  create.mode = Mode::kCreate;
  create.archive_file = "arc.haf";
  create.files = {"one.txt"};
  ASSERT_TRUE(RunCommand(create));

  Options append;
  append.mode = Mode::kAppend;
  append.archive_file = "arc.haf";
  append.files = {"two.txt"};
  EXPECT_TRUE(RunCommand(append))
      << "функция RunCommand в режиме kAppend должна звать Archiver::Append";

  Options list;
  list.mode = Mode::kList;
  list.archive_file = "arc.haf";
  {
    Captured capture;
    ASSERT_TRUE(RunCommand(list));
    EXPECT_EQ(capture.out(), "one.txt\ntwo.txt\n")
        << "после kAppend в архиве должны быть обе записи";
  }

  Options remove;
  remove.mode = Mode::kDelete;
  remove.archive_file = "arc.haf";
  remove.files = {"one.txt"};
  EXPECT_TRUE(RunCommand(remove))
      << "функция RunCommand в режиме kDelete должна звать Archiver::Delete";
  {
    Captured capture;
    ASSERT_TRUE(RunCommand(list));
    EXPECT_EQ(capture.out(), "two.txt\n") << "после kDelete должна остаться одна запись";
  }
}

TEST_F(L0Main_Run, ConcatenateNeedsExactlyTwoArchives) {
  support::WriteText("one.txt", "один");
  Options create;
  create.mode = Mode::kCreate;
  create.archive_file = "a.haf";
  create.files = {"one.txt"};
  ASSERT_TRUE(RunCommand(create));
  create.archive_file = "b.haf";
  ASSERT_TRUE(RunCommand(create));

  Options join;
  join.mode = Mode::kConcatenate;
  join.archive_file = "both.haf";
  join.files = {"a.haf"};
  {
    Captured capture;
    EXPECT_FALSE(RunCommand(join))
        << "функция RunCommand в режиме kConcatenate обязана отказаться, если входных архивов не "
           "два";
    EXPECT_NE(capture.err().find("2"), std::string::npos)
        << "функция RunCommand должна объяснить в stderr, что нужны два архива";
  }

  join.files = {"a.haf", "b.haf"};
  EXPECT_TRUE(RunCommand(join)) << "функция RunCommand не склеила два архива";

  Options list;
  list.mode = Mode::kList;
  list.archive_file = "both.haf";
  {
    Captured capture;
    ASSERT_TRUE(RunCommand(list));
    EXPECT_EQ(capture.out(), "one.txt\none.txt\n")
        << "в склеенном архиве должны лежать записи обоих входных архивов";
  }
}

TEST_F(L0Main_Run, NoModeIsFalse) {
  Options opts;
  opts.archive_file = "arc.haf";
  EXPECT_FALSE(RunCommand(opts))
      << "функция RunCommand без режима обязана вернуть false, а не делать что-то наугад";
}

TEST_F(L0Main_Run, FailuresAreReported) {
  Options list;
  list.mode = Mode::kList;
  list.archive_file = "no-such.haf";
  Captured capture;
  EXPECT_FALSE(RunCommand(list))
      << "функция RunCommand в режиме kList на несуществующем архиве обязана вернуть false";

  Options create;
  create.mode = Mode::kCreate;
  create.archive_file = "arc.haf";
  create.files = {"no-such-input.txt"};
  EXPECT_FALSE(RunCommand(create))
      << "функция RunCommand в режиме kCreate с несуществующим файлом обязана вернуть false";
}

// ----------------------------------------------------------------- main

TEST_F(L0Main_Run, MainRejectsIncompleteArguments) {
  {
    Captured capture;
    EXPECT_EQ(CallLabMain({}), 1) << "функция main без аргументов обязана вернуть 1";
    EXPECT_FALSE(capture.err().empty()) << "функция main обязана сказать в stderr, что не так";
  }
  {
    Captured capture;
    EXPECT_EQ(CallLabMain({"-c", "x.txt"}), 1)
        << "функция main без имени архива обязана вернуть 1";
    EXPECT_FALSE(capture.err().empty())
        << "функция main обязана ругнуться в stderr на режим без имени архива, а не пытаться "
           "работать с пустым именем";
  }
  {
    Captured capture;
    EXPECT_EQ(CallLabMain({"-f", "arc.haf"}), 1) << "функция main без режима обязана вернуть 1";
    EXPECT_FALSE(capture.err().empty())
        << "функция main обязана ругнуться в stderr на имя архива без режима";
  }
}

TEST_F(L0Main_Run, MainReturnsZeroOnSuccess) {
  support::WriteText("one.txt", "данные");
  Captured capture;
  EXPECT_EQ(CallLabMain({"-c", "-f", "arc.haf", "one.txt"}), 0)
      << "функция main при удачной команде обязана вернуть 0";
  EXPECT_EQ(CallLabMain({"-l", "-f", "arc.haf"}), 0)
      << "функция main при удачном списке обязана вернуть 0";
  EXPECT_EQ(CallLabMain({"-c", "-f", "arc.haf", "no-such.txt"}), 1)
      << "функция main при неудачной команде обязана вернуть 1";
}
