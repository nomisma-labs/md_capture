// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <json_config/nlohmann_json.h>

#include <catch2/catch_test_macros.hpp>

import std;
import nom.core;
import nom.md;
import nom.md_capture;

using namespace std::string_literals;

namespace
{
    struct logger_fixture
    {
        std::filesystem::path path = std::filesystem::temp_directory_path() /
                                     std::format("nom_bin_md_logger_{}_{}", nom::clock::ts(), std::random_device{}());

        logger_fixture()
        {
            nom::init_logger(nom::main_logger);
            REQUIRE(std::filesystem::create_directory(path));
        }

        ~logger_fixture()
        {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }

        nom::md_logger_config config(bool compressed) const
        {
            return {.store = {.folder_prefix{(path / "capture").string()}, .compression{compressed}},
                    .flush_ms = {60000}};
        }
    };

    std::string contents(const std::filesystem::path& file)
    {
        nom::read_fstream input(file);
        return {std::istreambuf_iterator<char>(input.stream()), std::istreambuf_iterator<char>()};
    }
} // namespace

TEST_CASE_METHOD(logger_fixture, "Binary records roll at the UTC hour and preserve signed Unix microseconds")
{
    const auto cfg = config(true);
    nom::bin_md_logger logger(cfg);
    const auto first = nom::clock::from_ts(-2);
    const auto second = nom::clock::from_ts(0);
    REQUIRE(logger.log({first, "\0 \r\n\xff"s}));
    REQUIRE(logger.log({second, {}}));
    REQUIRE(logger.stop());

    // Compare the decompressed bytes directly, independently of the writer's endian conversion.
    const auto before = "NMD1\xfe\xff\xff\xff\xff\xff\xff\xff\x05\0\0\0\0 \r\n\xff"s;
    const auto after = "NMD1\0\0\0\0\0\0\0\0\0\0\0\0"s;
    CHECK(contents(logger.folder() / "19691231-23.dat.gz") == before);
    CHECK(contents(logger.folder() / "19700101-00.dat.gz") == after);

    const auto index = nlohmann::json::parse(std::ifstream(logger.meta_folder() / "index.json"));
    const auto& files = index.at("files");
    REQUIRE(files.size() == 2);
    CHECK(files[0] == nlohmann::json{{"path", "19691231-23.dat.gz"},
                                     {"first_record_at", "1969-12-31 23:59:59.999998Z"},
                                     {"last_record_at", "1969-12-31 23:59:59.999998Z"},
                                     {"record_count", 1},
                                     {"size_bytes", before.size()}});
    CHECK(files[1] == nlohmann::json{{"path", "19700101-00.dat.gz"},
                                     {"first_record_at", "1970-01-01 00:00:00.000000Z"},
                                     {"last_record_at", "1970-01-01 00:00:00.000000Z"},
                                     {"record_count", 1},
                                     {"size_bytes", after.size()}});
}

TEST_CASE_METHOD(logger_fixture, "Stopping a binary logger drains owned payloads in order and rejects later records")
{
    const auto cfg = config(false);
    nom::bin_md_logger logger(cfg);
    const auto ts = nom::clock::from_ts(0x01020304);
    std::string payload(258, 'x');
    REQUIRE(logger.log({ts, payload}));
    payload.assign("NMD1");
    REQUIRE(logger.log({ts, payload}));
    REQUIRE(logger.stop());
    CHECK(logger.stop());
    CHECK_FALSE(logger.log({ts, "late"}));
    CHECK_FALSE(logger.error().has_value());

    const auto expected = "NMD1\x04\x03\x02\x01\0\0\0\0\x02\x01\0\0"s + std::string(258, 'x') +
                          "NMD1\x04\x03\x02\x01\0\0\0\0\x04\0\0\0NMD1"s;
    CHECK(contents(logger.folder() / "19700101-00.dat") == expected);
    const auto counts = logger.stats();
    CHECK(counts.queued_messages == 2);
    CHECK(counts.flushed_messages == 2);
    CHECK(counts.flushed_bytes == expected.size());
}

TEST_CASE_METHOD(logger_fixture, "A binary writer reports an occupied hourly path without overwriting the file")
{
    const auto cfg = config(false);
    nom::bin_md_logger logger(cfg);
    const auto occupied = logger.folder() / "19700101-00.dat";
    {
        std::ofstream output(occupied, std::ios::binary);
        output << "keep";
        output.close();
        REQUIRE(output.good());
    }

    REQUIRE(logger.log({nom::clock::from_ts(1), "data"}));
    CHECK_FALSE(logger.stop());
    REQUIRE(logger.error().has_value());
    CHECK(logger.error()->contains("already exists"));
    CHECK(logger.stats().flushed_messages == 0);
    CHECK(contents(occupied) == "keep");
}
