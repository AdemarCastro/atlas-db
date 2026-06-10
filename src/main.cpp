#include "atlasdb/database.hpp"

#include <exception>
#include <filesystem>
#include <iostream>
#include <string>

namespace {

constexpr int kSuccess = 0;
constexpr int kFailure = 1;
constexpr int kNotFound = 2;

void print_usage(std::ostream& output)
{
    output
        << "Usage:\n"
        << "  atlasdb --db <path> put <key> <value>\n"
        << "  atlasdb --db <path> get <key>\n"
        << "  atlasdb --db <path> delete <key>\n"
        << "  atlasdb --db <path> compact\n";
}

bool is_help(int argc, char* argv[])
{
    return argc == 2 && (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h");
}

} // namespace

int main(int argc, char* argv[])
{
    if (is_help(argc, argv)) {
        print_usage(std::cout);
        return kSuccess;
    }

    if (argc < 4 || std::string(argv[1]) != "--db") {
        print_usage(std::cerr);
        return kFailure;
    }

    const std::filesystem::path db_path = argv[2];
    const std::string command = argv[3];

    try {
        atlasdb::Database db(db_path);

        if (command == "put") {
            if (argc != 6) {
                print_usage(std::cerr);
                return kFailure;
            }
            db.put(argv[4], argv[5]);
            return kSuccess;
        }

        if (command == "get") {
            if (argc != 5) {
                print_usage(std::cerr);
                return kFailure;
            }
            const auto value = db.get(argv[4]);
            if (!value.has_value()) {
                std::cerr << "key not found: " << argv[4] << '\n';
                return kNotFound;
            }
            std::cout << *value << '\n';
            return kSuccess;
        }

        if (command == "delete") {
            if (argc != 5) {
                print_usage(std::cerr);
                return kFailure;
            }
            if (!db.erase(argv[4])) {
                std::cerr << "key not found: " << argv[4] << '\n';
                return kNotFound;
            }
            return kSuccess;
        }

        if (command == "compact") {
            if (argc != 4) {
                print_usage(std::cerr);
                return kFailure;
            }
            db.compact();
            return kSuccess;
        }

        print_usage(std::cerr);
        return kFailure;
    } catch (const std::exception& ex) {
        std::cerr << "atlasdb: " << ex.what() << '\n';
        return kFailure;
    }
}

