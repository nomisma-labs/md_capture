// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <json_config/nlohmann_json.h>

#include <catch2/catch_test_macros.hpp>

import std;
import nom.services;
import nom.core;

namespace
{
    nlohmann::json read_index(const std::filesystem::path& folder)
    {
        return nlohmann::json::parse(std::ifstream(folder / "meta" / "index.json"));
    }

    struct temp_folder
    {
        std::filesystem::path path =
            std::filesystem::temp_directory_path() / std::format("nom_md_session_store_{}", nom::clock::ts());
        temp_folder()
        {
            REQUIRE(std::filesystem::create_directory(path));
        }
        ~temp_folder()
        {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    };
} // namespace

TEST_CASE("The folder prefix is required and the other store settings have defaults")
{
    const nlohmann::json input{{"folder_prefix", "data/okx-spot"}};
    const auto config = input.get<nom::md_session_store_config>();
    REQUIRE(config.validate().has_value());
    const nlohmann::json expected{{"folder_prefix", "data/okx-spot"}, {"datafile_prefix", ""}, {"compression", true}};
    CHECK(nlohmann::json(config) == expected);
    CHECK_THROWS(nlohmann::json::object().get<nom::md_session_store_config>());
    auto invalid = input;
    invalid["compression"] = "yes";
    CHECK_THROWS(invalid.get<nom::md_session_store_config>());
}

TEST_CASE("Folder collisions advance the UTC label across midnight without shifting record hours")
{
    using namespace std::chrono;
    using namespace std::chrono_literals;
    const temp_folder temp;
    const nom::md_session_store_config config{.folder_prefix{(temp.path / "data/okx-spot").string()}};
    const auto start = nom::clock::time_point{days{365} - 13us};
    const nom::md_session_store first(config, start);
    CHECK(first.folder() == temp.path / "data/okx-spot-19701231-235959-999");
    REQUIRE(std::filesystem::is_directory(first.folder()));
    CHECK(std::filesystem::is_regular_file(first.folder() / "meta" / "index.json"));

    const auto occupied = temp.path / "data/okx-spot-19710101-000000-000";
    REQUIRE(std::ofstream(occupied).is_open());
    nom::md_session_store next(config, start);
    CHECK(next.folder() == temp.path / "data/okx-spot-19710101-000000-001");
    next.write(start + 12us, "before midnight\n");
    next.write(start + 13us, "midnight\n");
    CHECK(std::filesystem::is_regular_file(next.folder() / "19701231-23.dat.gz"));
    CHECK(std::filesystem::is_regular_file(next.folder() / "19710101-00.dat.gz"));
}

TEST_CASE("Session folder creation tries at most 100 consecutive millisecond labels")
{
    const temp_folder temp;
    const nom::md_session_store_config config{.folder_prefix{(temp.path / "capture").string()}};
    const nom::clock::time_point start{};
    for (int i = 0; i < 99; ++i)
        REQUIRE(std::filesystem::create_directory(temp.path / std::format("capture-19700101-000000-{:03}", i)));

    const nom::md_session_store last(config, start);
    REQUIRE(last.folder() == temp.path / "capture-19700101-000000-099");
    CHECK_THROWS_AS((nom::md_session_store{config, start}), std::filesystem::filesystem_error);
    CHECK_FALSE(std::filesystem::exists(temp.path / "capture-19700101-000000-100"));
}

TEST_CASE("The index lives under meta and prefixed hourly files live at the session root")
{
    using namespace std::chrono_literals;
    const temp_folder temp;
    const nlohmann::json input{
        {"folder_prefix", (temp.path / "okx-spot").string()}, {"datafile_prefix", "trades"}, {"compression", false}};
    const auto received_at = nom::clock::parse_utc("2026-12-02 17:22:35.123456Z").value();
    const auto config = input.get<nom::md_session_store_config>();
    nom::md_session_store store(config, received_at);
    CHECK(store.folder().filename() == "okx-spot-20261202-172235-123");
    CHECK(store.meta_folder() == store.folder() / "meta");
    CHECK(read_index(store.folder()).at("files").empty());
    CHECK_FALSE(std::filesystem::exists(store.folder() / "index.json"));
    store.write(received_at, "first\n");
    store.write(received_at + 1h, "second\n");
    CHECK(std::filesystem::is_regular_file(store.folder() / "trades-20261202-17.dat"));
    CHECK(std::filesystem::is_regular_file(store.folder() / "trades-20261202-18.dat"));
}

TEST_CASE("Store settings reject directory components in filenames and empty folder prefixes")
{
    const temp_folder temp;
    nom::md_session_store_config config{.folder_prefix{(temp.path / "okx-spot").string()}};
    for (const auto* invalid : {".", "..", "/elsewhere", "data/feed", "data\\feed"})
    {
        *config.datafile_prefix = invalid;
        CHECK_FALSE(config.validate().has_value());
        config.datafile_prefix->clear();
    }
    for (const auto* invalid : {"", "data/", "data/.", "data/.."})
    {
        config.folder_prefix = std::string(invalid);
        CHECK_FALSE(config.validate().has_value());
        CHECK_THROWS_AS(nom::md_session_store{config}, std::invalid_argument);
    }
    CHECK(std::filesystem::is_empty(temp.path));
}

TEST_CASE("Hourly files advance in arrival order across flushes, clock corrections and idle hours")
{
    using namespace std::chrono_literals;
    const temp_folder temp;
    const auto boundary = nom::clock::time_point{2h};
    for (const bool compressed : {true, false})
    {
        const nom::md_session_store_config config{.folder_prefix{(temp.path / "capture").string()},
                                                  .compression{compressed}};
        std::filesystem::path folder;
        const std::string suffix = compressed ? ".dat.gz" : ".dat";
        {
            nom::md_session_store store(config, boundary - 10min);
            folder = store.folder();
            const auto write_record = [&](nom::clock::time_point received_at)
            { store.write(received_at, std::format("{} {{}}\n", nom::clock::ts(received_at))); };
            write_record(boundary - 1us);
            write_record(boundary);
            const auto at_roll = read_index(folder);
            REQUIRE(at_roll.size() == 1);
            const auto& files = at_roll.at("files");
            REQUIRE(files.size() == 2);
            const auto first_filename = "19700101-01" + suffix;
            CHECK(files[0] == nlohmann::json{{"path", first_filename},
                                             {"first_record_at", nom::clock::format_utc(boundary - 1us)},
                                             {"last_record_at", nom::clock::format_utc(boundary - 1us)},
                                             {"record_count", 1},
                                             {"size_bytes", std::string_view("7199999999 {}\n").size()}});
            CHECK(files[1] == nlohmann::json{{"path", "19700101-02" + suffix},
                                             {"first_record_at", nom::clock::format_utc(boundary)},
                                             {"last_record_at", nullptr},
                                             {"record_count", nullptr},
                                             {"size_bytes", nullptr}});
            const auto index_path = folder / "meta" / "index.json";
            const auto snapshot = index_path.parent_path() / "at-roll.json";
            std::filesystem::create_hard_link(index_path, snapshot);
            store.flush();
            store.write(boundary + 1h, "");
            CHECK_FALSE(std::filesystem::exists(folder / ("19700101-03" + suffix)));
            write_record(boundary - 2us);
            store.flush();
            CHECK(std::filesystem::equivalent(snapshot, index_path));
            write_record(boundary + 2h);
            CHECK_FALSE(std::filesystem::equivalent(snapshot, index_path));
            CHECK(nlohmann::json::parse(std::ifstream(snapshot)) == at_roll);
            write_record(boundary + 1h);
            write_record(boundary + 3h);
        }
        const auto final = read_index(folder);
        CHECK(final.size() == 1);
        const auto& closed = final.at("files");
        REQUIRE(closed.size() == 4);
        CHECK(closed[1].at("last_record_at") == nom::clock::format_utc(boundary - 2us));
        CHECK(closed[1].at("record_count") == 2);
        CHECK(closed[2].at("last_record_at") == nom::clock::format_utc(boundary + 1h));
        CHECK(closed[2].at("record_count") == 2);
        CHECK(closed[3].at("record_count") == 1);
        const auto read = [](const std::filesystem::path& path)
        {
            nom::read_fstream input(path);
            return std::string(std::istreambuf_iterator<char>(input.stream()), std::istreambuf_iterator<char>());
        };
        for (const auto& file : closed)
            CHECK(file.at("size_bytes") == read(folder / file.at("path").get<std::string>()).size());
        CHECK(read(folder / ("19700101-01" + suffix)) == "7199999999 {}\n");
        CHECK(read(folder / ("19700101-02" + suffix)) == "7200000000 {}\n7199999998 {}\n");
        CHECK_FALSE(std::filesystem::exists(folder / ("19700101-03" + suffix)));
        CHECK(read(folder / ("19700101-04" + suffix)) == "14400000000 {}\n10800000000 {}\n");
        CHECK(read(folder / ("19700101-05" + suffix)) == "18000000000 {}\n");
    }
}

TEST_CASE("An index publication failure preserves the previous snapshot")
{
    const temp_folder temp;
    const nom::md_session_store_config config{.folder_prefix{(temp.path / "capture").string()}};
    std::filesystem::path folder;
    nlohmann::json active;
    {
        nom::md_session_store store(config);
        store.write(nom::clock::now(), "record\n");
        folder = store.folder();
        active = read_index(folder);
        REQUIRE(std::filesystem::create_directory(folder / "meta" / ".index.tmp"));
    }
    CHECK(read_index(folder) == active);
}

TEST_CASE("The store finalizes the active file during stack unwinding")
{
    const temp_folder temp;
    const nom::md_session_store_config config{.folder_prefix{(temp.path / "capture").string()}};
    std::filesystem::path folder;
    const auto write = [&]
    {
        nom::md_session_store store(config);
        folder = store.folder();
        store.write(nom::clock::now(), "record\n");
        throw std::runtime_error("capture interrupted");
    };
    REQUIRE_THROWS_AS(write(), std::runtime_error);
    const auto file_index = read_index(folder);
    CHECK(file_index.at("files").back().at("record_count") == 1);
}
