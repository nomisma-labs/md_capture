// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <json_config/nlohmann_json.h>

#include <catch2/catch_test_macros.hpp>

import std;
import nom.services;
import nom.core;

namespace
{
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
    const nlohmann::json input{{"folder", "data/okx-spot"}};
    const auto config = input.get<nom::md_session_store_config>();
    REQUIRE(config.validate().has_value());
    const nlohmann::json expected{
        {"folder", "data/okx-spot"}, {"metafile", "manifest.json"}, {"datafile", ""}, {"compression", true}};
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
    const nom::md_session_store_config config{.folder{(temp.path / "data/okx-spot").string()}};
    const auto start = nom::clock::time_point{days{365} - 13us};
    const nom::md_session_store first(config, start);
    CHECK(first.folder() == temp.path / "data/okx-spot-19701231-235959-999");
    REQUIRE(std::filesystem::is_directory(first.folder()));
    CHECK(first.metafile() == first.folder() / "manifest.json");
    CHECK(first.datafile(start) == first.folder() / "19701231-23.dat.gz");

    const auto occupied = temp.path / "data/okx-spot-19710101-000000-000";
    REQUIRE(std::ofstream(occupied).is_open());
    const nom::md_session_store next(config, start);
    CHECK(next.folder() == temp.path / "data/okx-spot-19710101-000000-001");
    CHECK(next.datafile(start + 12us).filename() == "19701231-23.dat.gz");
    CHECK(next.datafile(start + 13us).filename() == "19710101-00.dat.gz");
}

TEST_CASE("A custom metadata filename and a plain prefixed hourly filename stay inside the session")
{
    using namespace std::chrono_literals;
    const temp_folder temp;
    const nlohmann::json input{{"folder", (temp.path / "okx-spot").string()},
                               {"metafile", "index.json"},
                               {"datafile", "trades"},
                               {"compression", false}};
    const auto received_at = nom::clock::parse_utc("2026-12-02 17:22:35.123456Z").value();
    const nom::md_session_store store(input.get<nom::md_session_store_config>(), received_at);
    CHECK(store.folder().filename() == "okx-spot-20261202-172235-123");
    CHECK(store.metafile() == store.folder() / "index.json");
    CHECK(store.datafile(received_at) == store.folder() / "trades-20261202-17.dat");
    CHECK(store.datafile(received_at + 1h) == store.folder() / "trades-20261202-18.dat");
}

TEST_CASE("Store settings reject directory components in filenames and empty folder prefixes")
{
    nom::md_session_store_config config{.folder{"okx-spot"}};
    for (const auto* invalid : {".", "..", "/elsewhere", "data/feed", "data\\feed"})
    {
        *config.metafile = invalid;
        CHECK_FALSE(config.validate().has_value());
        *config.metafile = "index.json";
        *config.datafile = invalid;
        CHECK_FALSE(config.validate().has_value());
        config.datafile->clear();
    }
    config.metafile->clear();
    CHECK_FALSE(config.validate().has_value());
    *config.metafile = "index.json";
    for (const auto* invalid : {"", "data/", "data/.", "data/.."})
    {
        config.folder = std::string(invalid);
        CHECK_FALSE(config.validate().has_value());
    }
}

TEST_CASE("Each hourly file contains its UTC microsecond range, including late records")
{
    using namespace std::chrono_literals;
    const temp_folder temp;
    const auto boundary = nom::clock::time_point{2h};
    for (const bool compressed : {true, false})
    {
        const nom::md_session_store_config config{.folder{(temp.path / "capture").string()}, .compression{compressed}};
        nom::md_session_store store(config, boundary - 10min);
        const auto write_record = [&](nom::clock::time_point received_at)
        { store.write(received_at, std::format("{} {{}}\n", nom::clock::ts(received_at))); };
        write_record(boundary - 1us);
        write_record(boundary);
        store.write(boundary + 1h, "");
        CHECK_FALSE(std::filesystem::exists(store.datafile(boundary + 1h)));
        write_record(boundary - 2us);
        store.close();

        const auto read = [](const std::filesystem::path& path)
        {
            nom::read_fstream input(path);
            return std::string(std::istreambuf_iterator<char>(input.stream()), std::istreambuf_iterator<char>());
        };
        const std::string suffix = compressed ? ".dat.gz" : ".dat";
        CHECK(read(store.folder() / ("19700101-01" + suffix)) == "7199999999 {}\n7199999998 {}\n");
        CHECK(read(store.folder() / ("19700101-02" + suffix)) == "7200000000 {}\n");
    }
}

TEST_CASE("An hourly write cannot overwrite the configured metadata file")
{
    const temp_folder temp;
    const nom::md_session_store_config config{.folder{(temp.path / "capture").string()},
                                              .metafile{"19700101-00.dat.gz"}};
    const auto time = nom::clock::time_point{};
    nom::md_session_store store(config, time);
    std::ofstream(store.metafile()) << "{}";
    REQUIRE_THROWS_AS(store.write(time, "record\n"), std::invalid_argument);
    CHECK(std::filesystem::file_size(store.metafile()) == 2);
}
