#pragma once

#include <cstddef>
#include <string>
#include <vector>


namespace hamarc {

class Archiver {
public:
    static constexpr std::size_t kDefaultDataBits = 11;
    bool Create(const std::string& path, const std::vector<std::string>& files, std::size_t data_bits);
    bool Append(const std::string& path, const std::vector<std::string>& files, std::size_t data_bits);
    bool List(const std::string& path);
    bool Extract(const std::string& path, const std::vector<std::string>& files);
    bool Delete(const std::string& path, const std::vector<std::string>& files);
    bool Concatenate(const std::string& out_path, const std::string& path1, const std::string& path2);
};

}  // namespace hamarc