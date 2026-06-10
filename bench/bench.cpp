#include "atlasdb/database.hpp"

#include <chrono>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
#include <vector>

namespace {

struct Config {
    std::filesystem::path db_path = std::filesystem::temp_directory_path() / "atlasdb-bench.db";
    std::size_t ops = 50000;
    std::size_t value_size = 64;
    std::uint64_t seed = 42;
};

void print_usage(std::ostream& output)
{
    output
        << "Usage: atlasdb_bench [--db <path>] [--ops <n>] [--value-size <n>] [--seed <n>]\n";
}

std::size_t parse_size(const std::string& value, const char* name)
{
    std::size_t consumed = 0;
    const auto parsed = std::stoull(value, &consumed);
    if (consumed != value.size()) {
        throw std::invalid_argument(std::string("invalid numeric value for ") + name);
    }
    return static_cast<std::size_t>(parsed);
}

std::uint64_t parse_u64(const std::string& value, const char* name)
{
    std::size_t consumed = 0;
    const auto parsed = std::stoull(value, &consumed);
    if (consumed != value.size()) {
        throw std::invalid_argument(std::string("invalid numeric value for ") + name);
    }
    return static_cast<std::uint64_t>(parsed);
}

Config parse_args(int argc, char* argv[])
{
    Config config;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            print_usage(std::cout);
            std::exit(0);
        }
        if (i + 1 >= argc) {
            throw std::invalid_argument("missing value for argument: " + arg);
        }

        const std::string value = argv[++i];
        if (arg == "--db") {
            config.db_path = value;
        } else if (arg == "--ops") {
            config.ops = parse_size(value, "--ops");
        } else if (arg == "--value-size") {
            config.value_size = parse_size(value, "--value-size");
        } else if (arg == "--seed") {
            config.seed = parse_u64(value, "--seed");
        } else {
            throw std::invalid_argument("unknown argument: " + arg);
        }
    }

    if (config.ops == 0) {
        throw std::invalid_argument("--ops must be greater than zero");
    }

    return config;
}

std::string make_value(std::mt19937_64& rng, std::size_t size)
{
    static constexpr char alphabet[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    std::uniform_int_distribution<std::size_t> dist(0, sizeof(alphabet) - 2);

    std::string value;
    value.reserve(size);
    for (std::size_t i = 0; i < size; ++i) {
        value.push_back(alphabet[dist(rng)]);
    }
    return value;
}

template <typename Fn>
std::chrono::duration<double> measure(Fn&& fn)
{
    const auto start = std::chrono::steady_clock::now();
    fn();
    return std::chrono::steady_clock::now() - start;
}

void print_phase(const char* name, std::size_t ops, std::chrono::duration<double> elapsed)
{
    const auto seconds = elapsed.count();
    const auto ops_per_second = seconds > 0.0 ? static_cast<double>(ops) / seconds : 0.0;
    std::cout << std::left << std::setw(8) << name
              << " ops=" << ops
              << " time_ms=" << std::fixed << std::setprecision(2) << seconds * 1000.0
              << " ops_per_sec=" << std::fixed << std::setprecision(0) << ops_per_second
              << '\n';
}

} // namespace

int main(int argc, char* argv[])
{
    try {
        const auto config = parse_args(argc, argv);

        std::error_code ec;
        std::filesystem::remove(config.db_path, ec);
        std::filesystem::remove(config.db_path.string() + ".compact.tmp", ec);
        std::filesystem::remove(config.db_path.string() + ".compact.bak", ec);

        atlasdb::Database db(config.db_path);
        std::mt19937_64 rng(config.seed);

        std::vector<std::string> keys;
        keys.reserve(config.ops);
        for (std::size_t i = 0; i < config.ops; ++i) {
            keys.push_back("key-" + std::to_string(i));
        }

        std::size_t hits = 0;
        const std::size_t delete_ops = config.ops / 2;

        const auto total_start = std::chrono::steady_clock::now();

        const auto put_time = measure([&] {
            for (const auto& key : keys) {
                db.put(key, make_value(rng, config.value_size));
            }
        });

        const auto get_time = measure([&] {
            for (const auto& key : keys) {
                if (db.get(key).has_value()) {
                    ++hits;
                }
            }
        });

        const auto delete_time = measure([&] {
            for (std::size_t i = 0; i < delete_ops; ++i) {
                db.erase(keys[i * 2]);
            }
        });

        const std::chrono::duration<double> total_time = std::chrono::steady_clock::now() - total_start;
        const auto total_ops = config.ops + config.ops + delete_ops;

        std::cout << "Atlas DB benchmark\n";
        std::cout << "db=" << config.db_path.string() << '\n';
        std::cout << "ops=" << config.ops << '\n';
        std::cout << "value_size=" << config.value_size << '\n';
        std::cout << "seed=" << config.seed << '\n';
        print_phase("put", config.ops, put_time);
        print_phase("get", config.ops, get_time);
        print_phase("delete", delete_ops, delete_time);
        print_phase("total", total_ops, total_time);
        std::cout << "hits=" << hits << '\n';
        std::cout << "file_size_bytes=" << std::filesystem::file_size(config.db_path) << '\n';
        std::cout << "final_keys=" << db.size() << '\n';
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "atlasdb_bench: " << ex.what() << '\n';
        print_usage(std::cerr);
        return 1;
    }
}

