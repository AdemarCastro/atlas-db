#include "atlasdb/database.hpp"

#include <array>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <system_error>
#include <vector>

namespace atlasdb {
namespace {

constexpr std::string_view kMagic = "ATLASDB1\n";
constexpr char kPut = 'P';
constexpr char kDelete = 'D';
constexpr std::uint64_t kMaxFieldSize = 64ULL * 1024ULL * 1024ULL;

std::runtime_error io_error(const std::string& message, const std::filesystem::path& path)
{
    return std::runtime_error(message + ": " + path.string());
}

void ensure_parent_directory(const std::filesystem::path& path)
{
    const auto parent = path.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent);
    }
}

void write_exact(std::ostream& output, const char* data, std::streamsize size)
{
    if (size == 0) {
        return;
    }

    output.write(data, size);
    if (!output) {
        throw std::runtime_error("failed to write database record");
    }
}

void read_exact(std::istream& input, char* data, std::streamsize size, const std::string& error)
{
    if (size == 0) {
        return;
    }

    input.read(data, size);
    if (input.gcount() != size) {
        throw std::runtime_error(error);
    }
}

void write_u32_le(std::ostream& output, std::uint32_t value)
{
    const std::array<char, 4> bytes{
        static_cast<char>(value & 0xffU),
        static_cast<char>((value >> 8U) & 0xffU),
        static_cast<char>((value >> 16U) & 0xffU),
        static_cast<char>((value >> 24U) & 0xffU),
    };
    write_exact(output, bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

std::uint32_t read_u32_le(std::istream& input, const std::string& error)
{
    std::array<unsigned char, 4> bytes{};
    read_exact(input, reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()), error);
    return static_cast<std::uint32_t>(bytes[0])
        | (static_cast<std::uint32_t>(bytes[1]) << 8U)
        | (static_cast<std::uint32_t>(bytes[2]) << 16U)
        | (static_cast<std::uint32_t>(bytes[3]) << 24U);
}

void validate_field_size(std::uint32_t size, const char* field_name)
{
    if (size > kMaxFieldSize) {
        throw std::runtime_error(std::string("database record ") + field_name + " is too large");
    }
}

void write_record(std::ostream& output, char op, std::string_view key, std::string_view value)
{
    if (key.size() > std::numeric_limits<std::uint32_t>::max()) {
        throw std::length_error("key is too large to persist");
    }
    if (value.size() > std::numeric_limits<std::uint32_t>::max()) {
        throw std::length_error("value is too large to persist");
    }
    if (key.size() > kMaxFieldSize) {
        throw std::length_error("key is too large to persist");
    }
    if (value.size() > kMaxFieldSize) {
        throw std::length_error("value is too large to persist");
    }

    write_exact(output, &op, 1);
    write_u32_le(output, static_cast<std::uint32_t>(key.size()));
    write_u32_le(output, static_cast<std::uint32_t>(value.size()));
    write_exact(output, key.data(), static_cast<std::streamsize>(key.size()));
    write_exact(output, value.data(), static_cast<std::streamsize>(value.size()));
}

} // namespace

Database::Database(const std::filesystem::path& file_path)
    : file_path_(file_path)
{
    if (file_path_.empty()) {
        throw std::invalid_argument("database path must not be empty");
    }

    ensure_parent_directory(file_path_);

    if (!std::filesystem::exists(file_path_)) {
        create_new_file();
    }

    replay();
    open_writer();
}

void Database::put(std::string key, std::string value)
{
    validate_key(key);
    append_record(kPut, key, value);
    index_[std::move(key)] = std::move(value);
}

std::optional<std::string> Database::get(std::string_view key) const
{
    validate_key(key);

    const auto it = index_.find(std::string(key));
    if (it == index_.end()) {
        return std::nullopt;
    }
    return it->second;
}

bool Database::erase(std::string_view key)
{
    validate_key(key);

    const auto it = index_.find(std::string(key));
    if (it == index_.end()) {
        return false;
    }

    append_record(kDelete, key, {});
    index_.erase(it);
    return true;
}

void Database::compact()
{
    ensure_parent_directory(file_path_);

    const auto temp_path = file_path_.string() + ".compact.tmp";
    const auto backup_path = file_path_.string() + ".compact.bak";

    {
        std::ofstream output(temp_path, std::ios::binary | std::ios::trunc);
        if (!output) {
            throw io_error("failed to create compacted database file", temp_path);
        }

        write_exact(output, kMagic.data(), static_cast<std::streamsize>(kMagic.size()));
        for (const auto& [key, value] : index_) {
            write_record(output, kPut, key, value);
        }
        output.flush();
        if (!output) {
            throw io_error("failed to flush compacted database file", temp_path);
        }
    }

    writer_.close();

    try {
        std::error_code ec;
        std::filesystem::remove(backup_path, ec);

        std::filesystem::rename(file_path_, backup_path);
        std::filesystem::rename(temp_path, file_path_);
        std::filesystem::remove(backup_path, ec);
    } catch (...) {
        std::error_code ec;
        if (!std::filesystem::exists(file_path_) && std::filesystem::exists(backup_path)) {
            std::filesystem::rename(backup_path, file_path_, ec);
        }
        std::filesystem::remove(temp_path, ec);
        open_writer();
        throw;
    }

    open_writer();
}

std::size_t Database::size() const noexcept
{
    return index_.size();
}

void Database::create_new_file()
{
    std::ofstream output(file_path_, std::ios::binary | std::ios::trunc);
    if (!output) {
        throw io_error("failed to create database file", file_path_);
    }

    write_exact(output, kMagic.data(), static_cast<std::streamsize>(kMagic.size()));
    output.flush();
    if (!output) {
        throw io_error("failed to initialize database file", file_path_);
    }
}

void Database::replay()
{
    index_.clear();

    std::ifstream input(file_path_, std::ios::binary);
    if (!input) {
        throw io_error("failed to open database file", file_path_);
    }

    std::string header(kMagic.size(), '\0');
    input.read(header.data(), static_cast<std::streamsize>(header.size()));
    if (input.gcount() != static_cast<std::streamsize>(header.size()) || header != kMagic) {
        throw io_error("invalid database header", file_path_);
    }

    while (true) {
        char op = '\0';
        input.read(&op, 1);

        if (input.eof() && input.gcount() == 0) {
            break;
        }
        if (input.gcount() != 1) {
            throw io_error("truncated database record", file_path_);
        }

        const auto key_size = read_u32_le(input, "truncated database record key size");
        const auto value_size = read_u32_le(input, "truncated database record value size");
        validate_field_size(key_size, "key");
        validate_field_size(value_size, "value");

        if (key_size == 0) {
            throw io_error("database record contains an empty key", file_path_);
        }
        if (op == kDelete && value_size != 0) {
            throw io_error("delete record contains a value", file_path_);
        }
        if (op != kPut && op != kDelete) {
            throw io_error("database record contains an unknown operation", file_path_);
        }

        std::string key(key_size, '\0');
        std::string value(value_size, '\0');
        read_exact(input, key.data(), static_cast<std::streamsize>(key.size()), "truncated database record key");
        read_exact(input, value.data(), static_cast<std::streamsize>(value.size()), "truncated database record value");

        if (op == kPut) {
            index_[std::move(key)] = std::move(value);
        } else {
            index_.erase(key);
        }
    }
}

void Database::open_writer()
{
    writer_.open(file_path_, std::ios::binary | std::ios::app);
    if (!writer_) {
        throw io_error("failed to open database file for append", file_path_);
    }
}

void Database::append_record(char op, std::string_view key, std::string_view value)
{
    write_record(writer_, op, key, value);
    writer_.flush();
    if (!writer_) {
        throw io_error("failed to append database record", file_path_);
    }
}

void Database::validate_key(std::string_view key)
{
    if (key.empty()) {
        throw std::invalid_argument("key must not be empty");
    }
}

} // namespace atlasdb
