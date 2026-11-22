#include "archiver.h"

#include <cstddef>
#include <iostream>
#include <string>
#include <vector>

namespace {

enum class Mode { None, Create, List, Extract, Append, Delete, Concatenate };

struct Options {
    Mode mode = Mode::None;
    std::string archive_file;
    std::size_t data_bits = hamarc::Archiver::kDefaultDataBits;
    std::vector<std::string> files;
};

Options ParseArgs(int argc, char* argv[]) {
    Options opts;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "-c" || arg == "--create") {
            opts.mode = Mode::Create;
        } else if (arg == "-l" || arg == "--list") {
            opts.mode = Mode::List;
        } else if (arg == "-x" || arg == "--extract") {
            opts.mode = Mode::Extract;
        } else if (arg == "-a" || arg == "--append") {
            opts.mode = Mode::Append;
        } else if (arg == "-d" || arg == "--delete") {
            opts.mode = Mode::Delete;
        } else if (arg == "-A" || arg == "--concatenate") {
            opts.mode = Mode::Concatenate;
        } else if (arg == "-f" && i + 1 < argc) {
            opts.archive_file = argv[++i];
        } else if (arg.rfind("--file=", 0) == 0) {
            opts.archive_file = arg.substr(7);
        } else if (arg == "-b" && i + 1 < argc) {
            opts.data_bits = static_cast<std::size_t>(std::stoul(argv[++i]));
        } else if (arg.rfind("--bits=", 0) == 0) {
            opts.data_bits = static_cast<std::size_t>(std::stoul(arg.substr(7)));
        } else {
            opts.files.push_back(arg);
        }
    }

    return opts;
}

bool RunCommand(const Options& opts) {
    hamarc::Archiver archiver;
    switch (opts.mode) {
        case Mode::Create:
            return archiver.Create(opts.archive_file, opts.files, opts.data_bits);
        case Mode::List:
            return archiver.List(opts.archive_file);
        case Mode::Extract:
            return archiver.Extract(opts.archive_file, opts.files);
        case Mode::Append:
            return archiver.Append(opts.archive_file, opts.files, opts.data_bits);
        case Mode::Delete:
            return archiver.Delete(opts.archive_file, opts.files);
        case Mode::Concatenate:
            if (opts.files.size() != 2) {
                std::cerr << "Concatenate requires 2 input archives\n";
                return false;
            }
            return archiver.Concatenate(opts.archive_file, opts.files[0], opts.files[1]);
        default:
            return false;
    }
}

}  // namespace

int main(int argc, char* argv[]) {
    const Options opts = ParseArgs(argc, argv);

    if (opts.mode == Mode::None || opts.archive_file.empty()) {
        std::cerr << "Invalid arguments\n";
        return 1;
    }

    return RunCommand(opts) ? 0 : 1;
}