#pragma once

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace atlasdb {

class Database {
public:
    explicit Database(const std::filesystem::path& file_path);

    void put(std::string key, std::string value);
    std::optional<std::string> get(std::string_view key) const;
    bool erase(std::string_view key);
    void compact();

    std::size_t size() const noexcept;

private:
    std::filesystem::path file_path_;
    std::unordered_map<std::string, std::string> index_;
    std::ofstream writer_;

    void create_new_file();
    void replay();
    void open_writer();
    void append_record(char op, std::string_view key, std::string_view value);

    static void validate_key(std::string_view key);
};

} // namespace atlasdb

