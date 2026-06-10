#include "atlasdb/database.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

std::filesystem::path make_temp_db(const std::string& name)
{
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto dir = std::filesystem::temp_directory_path() / ("atlasdb-tests-" + std::to_string(suffix));
    std::filesystem::create_directories(dir);
    return dir / (name + ".db");
}

void write_bytes(const std::filesystem::path& path, const std::string& bytes)
{
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

} // namespace

TEST_CASE("put followed by get returns the stored value")
{
    atlasdb::Database db(make_temp_db("put-get"));

    db.put("language", "cpp");

    REQUIRE(db.get("language") == "cpp");
    REQUIRE(db.size() == 1);
}

TEST_CASE("put overwrites existing keys")
{
    atlasdb::Database db(make_temp_db("overwrite"));

    db.put("answer", "41");
    db.put("answer", "42");

    REQUIRE(db.get("answer") == "42");
    REQUIRE(db.size() == 1);
}

TEST_CASE("erase removes existing keys and reports missing keys")
{
    atlasdb::Database db(make_temp_db("erase"));

    db.put("session", "active");

    REQUIRE(db.erase("session"));
    REQUIRE_FALSE(db.erase("session"));
    REQUIRE_FALSE(db.get("session").has_value());
    REQUIRE(db.size() == 0);
}

TEST_CASE("get returns nullopt for missing keys")
{
    atlasdb::Database db(make_temp_db("missing"));

    REQUIRE_FALSE(db.get("missing").has_value());
}

TEST_CASE("data persists after reopening the database")
{
    const auto path = make_temp_db("persist");

    {
        atlasdb::Database db(path);
        db.put("project", "atlas-db");
        db.put("status", "ready");
        db.erase("status");
    }

    atlasdb::Database reopened(path);
    REQUIRE(reopened.get("project") == "atlas-db");
    REQUIRE_FALSE(reopened.get("status").has_value());
    REQUIRE(reopened.size() == 1);
}

TEST_CASE("empty values are allowed")
{
    atlasdb::Database db(make_temp_db("empty-value"));

    db.put("empty", "");

    REQUIRE(db.get("empty").has_value());
    REQUIRE(db.get("empty")->empty());
}

TEST_CASE("empty keys are rejected")
{
    atlasdb::Database db(make_temp_db("empty-key"));

    REQUIRE_THROWS_AS(db.put("", "value"), std::invalid_argument);
    REQUIRE_THROWS_AS(db.get(""), std::invalid_argument);
    REQUIRE_THROWS_AS(db.erase(""), std::invalid_argument);
}

TEST_CASE("keys and values can contain spaces and newlines through the API")
{
    atlasdb::Database db(make_temp_db("text"));

    db.put("user name\n1", "Ada Lovelace\nC++ user");

    REQUIRE(db.get("user name\n1") == "Ada Lovelace\nC++ user");
}

TEST_CASE("invalid database header fails clearly")
{
    const auto path = make_temp_db("bad-header");
    write_bytes(path, "BROKEN\n");

    REQUIRE_THROWS_WITH(atlasdb::Database(path), Catch::Matchers::ContainsSubstring("invalid database header"));
}

TEST_CASE("truncated database records fail clearly")
{
    const auto path = make_temp_db("truncated");
    write_bytes(path, std::string("ATLASDB1\nP", 10));

    REQUIRE_THROWS_WITH(atlasdb::Database(path), Catch::Matchers::ContainsSubstring("truncated database record"));
}

TEST_CASE("compact preserves live data and removes old records")
{
    const auto path = make_temp_db("compact");
    atlasdb::Database db(path);

    db.put("a", "1");
    db.put("a", "2");
    db.put("b", "3");
    db.erase("b");

    const auto before = std::filesystem::file_size(path);
    db.compact();
    const auto after = std::filesystem::file_size(path);

    REQUIRE(after < before);
    REQUIRE(db.get("a") == "2");
    REQUIRE_FALSE(db.get("b").has_value());
    REQUIRE(db.size() == 1);

    atlasdb::Database reopened(path);
    REQUIRE(reopened.get("a") == "2");
    REQUIRE_FALSE(reopened.get("b").has_value());
}
