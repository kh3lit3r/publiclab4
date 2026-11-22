#include "archiver.h"

#include <cstddef>
#include <iostream>
#include <string>
#include <vector>

namespace {

enum class Mode { kNone, kCreate, kList, kExtract, kAppend, kDelete, kConcatenate };

struct Options {
    Mode mode = Mode::kNone;
    std::string archive_file;
    std::size_t data_bits = hamarc::Archiver::kDefaultDataBits;
    std::vector<std::string> files;
};

Options ParseArgs(int argc, char* argv[]) {
    Options opts;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "-c" || arg == "--create") {
            opts.mode = Mode::kCreate;
        } else if (arg == "-l" || arg == "--list") {
            opts.mode = Mode::kList;
        } else if (arg == "-x" || arg == "--extract") {
            opts.mode = Mode::kExtract;
        } else if (arg == "-a" || arg == "--append") {
            opts.mode = Mode::kAppend;
        } else if (arg == "-d" || arg == "--delete") {
            opts.mode = Mode::kDelete;
        } else if (arg == "-A" || arg == "--concatenate") {
            opts.mode = Mode::kConcatenate;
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
        case Mode::kCreate:
            return archiver.Create(opts.archive_file, opts.files, opts.data_bits);
        case Mode::kList:
            return archiver.List(opts.archive_file);
        case Mode::kExtract:
            return archiver.Extract(opts.archive_file, opts.files);
        case Mode::kAppend:
            return archiver.Append(opts.archive_file, opts.files, opts.data_bits);
        case Mode::kDelete:
            return archiver.Delete(opts.archive_file, opts.files);
        case Mode::kConcatenate:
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

    if (opts.mode == Mode::kNone || opts.archive_file.empty()) {
        std::cerr << "Invalid arguments\n";
        return 1;
    }

    return RunCommand(opts) ? 0 : 1;
}