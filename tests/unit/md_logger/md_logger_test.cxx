// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <json_config/nlohmann_json.h>

#include <catch2/catch_test_macros.hpp>
#include <cerrno>
#include <pthread.h>

import std;
import nom.services;
import nom.core;

using namespace std::chrono_literals;

// Force contention only on the producer thread; the real writer mutex stays untouched.
static thread_local unsigned busy_queue_attempts{};
static thread_local bool wait_for_queue_lock{};

// Fail one lifecycle lock on the calling thread, without disturbing the writer.
static thread_local unsigned failed_queue_locks{};

extern "C" int real_mutex_lock(pthread_mutex_t* mutex) asm("__real_pthread_mutex_lock");
extern "C" int wrap_mutex_lock(pthread_mutex_t* mutex) asm("__wrap_pthread_mutex_lock");
extern "C" int wrap_mutex_lock(pthread_mutex_t* mutex)
{
    if (failed_queue_locks != 0)
    {
        --failed_queue_locks;
        return EINVAL;
    }
    return real_mutex_lock(mutex);
}

extern "C" int real_mutex_trylock(pthread_mutex_t* mutex) asm("__real_pthread_mutex_trylock");
extern "C" int wrap_mutex_trylock(pthread_mutex_t* mutex) asm("__wrap_pthread_mutex_trylock");
extern "C" int wrap_mutex_trylock(pthread_mutex_t* mutex)
{
    if (busy_queue_attempts != 0)
    {
        --busy_queue_attempts;
        return EBUSY;
    }
    if (std::exchange(wait_for_queue_lock, false))
        return real_mutex_lock(mutex);
    return real_mutex_trylock(mutex);
}

namespace
{
    struct logger_fixture
    {
        logger_fixture()
        {
            nom::init_logger(nom::main_logger);
        }
    };

    struct temporary_directory
    {
        std::filesystem::path path = std::filesystem::temp_directory_path() /
                                     std::format("nom_md_logger_test_{}_{}",
                                                 std::chrono::steady_clock::now().time_since_epoch().count(),
                                                 std::random_device{}());
        ~temporary_directory()
        {
            std::filesystem::remove_all(path);
        }
    };

    // Control a plain filebuf's actual output without intercepting implementation-specific syscalls.
    struct capture_conversion : std::codecvt<char, char, std::mbstate_t>
    {
        mutable std::atomic<bool> entered{};
        std::atomic<bool> hold{};
        bool fail{};

        bool do_always_noconv() const noexcept override
        {
            return false;
        }

        result do_out(state_type&,
                      const char* begin,
                      const char* end,
                      const char*& from_next,
                      char* to,
                      char*,
                      char*& to_next) const override
        {
            from_next = begin;
            to_next = to;
            if (std::string_view(begin, end).starts_with("1234 "))
            {
                entered = true;
                hold.wait(true);
                if (fail)
                    return error;
            }
            return noconv;
        }
    };

    struct stream_fault
    {
        capture_conversion* conversion = new capture_conversion;
        std::locale previous = std::locale::global(std::locale(std::locale(), conversion));

        void release()
        {
            conversion->hold = false;
            conversion->hold.notify_all();
        }
        ~stream_fault()
        {
            release();
            std::locale::global(previous);
        }
    };

    nom::event::market_data event(std::string_view content)
    {
        return {nom::clock::from_ts(1234), content};
    }

    nom::md_session_store_config plain_store(const temporary_directory& temporary)
    {
        return {.folder_prefix{(temporary.path / "capture").string()}, .compression{false}};
    }

    std::filesystem::path datafile(const nom::md_logger& logger)
    {
        return logger.folder() / "19700101-00.dat";
    }

    // These tests wait for writer activity before stop. A producer-only pending record
    // needs a subsequent enqueue, so select the shared queue for the triggering call.
    bool log_to_shared_queue(nom::md_logger& logger, const nom::event::market_data& data)
    {
        wait_for_queue_lock = true;
        return logger.log(data);
    }

    std::string contents(const std::filesystem::path& file)
    {
        std::ifstream input(file, std::ios::binary);
        return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    }

    template <typename Predicate> bool wait_until(Predicate predicate)
    {
        const auto deadline = std::chrono::steady_clock::now() + 3s;
        while (!predicate() && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(1ms);
        return predicate();
    }
} // namespace

TEST_CASE_METHOD(logger_fixture, "Logger owns payloads and writes the agreed textual format")
{
    temporary_directory temporary;
    const nom::md_logger_config config{.store = plain_store(temporary), .flush_ms = {60000}};
    nom::md_logger logger(config);
    const auto path = datafile(logger);
    std::string payload = "{\r\n\"symbol\":\"BTC\",\"note\":\"line\\nnext\"\n}";
    REQUIRE(logger.log(event(payload)));
    payload = "changed";
    REQUIRE(logger.log(event(R"({ "symbol":"ETH", "price":1.2300e+02 })")));
    REQUIRE(logger.stop());
    REQUIRE(logger.stop());
    CHECK(logger.stats().queued_messages == 2);
    CHECK_FALSE(logger.log(event("{}")));
    const auto expected = "1234 {  \"symbol\":\"BTC\",\"note\":\"line\\nnext\" }\n"
                          "1234 { \"symbol\":\"ETH\", \"price\":1.2300e+02 }\n";
    CHECK(contents(path) == expected);
    CHECK(logger.stats().flushed_messages == 2);
    CHECK(logger.stats().flushed_bytes == std::string_view(expected).size());
    CHECK(logger.folder().parent_path() == temporary.path);
    CHECK(std::distance(std::filesystem::directory_iterator(path.parent_path()),
                        std::filesystem::directory_iterator{}) == 2);
}

TEST_CASE_METHOD(logger_fixture, "An empty run creates a session and destruction drains accepted messages")
{
    temporary_directory temporary;
    const nom::md_logger_config config{.store = plain_store(temporary), .flush_ms = {60000}};
    nom::md_logger empty(config);
    const auto metadata = empty.folder() / "meta";
    REQUIRE(empty.meta_folder() == metadata);
    const auto index_path = metadata / "index.json";
    const nlohmann::json empty_index{{"files", nlohmann::json::array()}};
    CHECK(nlohmann::json::parse(contents(index_path)) == empty_index);
    REQUIRE(empty.stop());
    CHECK(empty.meta_folder() == metadata);
    CHECK(nlohmann::json::parse(contents(index_path)) == empty_index);
    std::filesystem::path path;
    {
        nom::md_logger logger(config);
        path = datafile(logger);
        CHECK(logger.folder() != empty.folder());
        REQUIRE(logger.log(event("{}")));
    }
    CHECK(contents(path) == "1234 {}\n");
}

TEST_CASE_METHOD(logger_fixture, "A batch crossing an hour boundary preserves arrival order when timestamps go back")
{
    temporary_directory temporary;
    const nom::md_logger_config config{.store = {.folder_prefix{(temporary.path / "capture").string()}},
                                       .flush_ms = {60000}};
    nom::md_logger logger(config);
    const nom::clock::time_point boundary{1h};
    REQUIRE(logger.log({boundary - 1us, "first"}));
    REQUIRE(logger.log({boundary, "second"}));
    REQUIRE(logger.log({boundary - 2us, "late"}));
    REQUIRE(logger.stop());
    const auto read = [&](const char* name)
    {
        nom::read_fstream input(logger.folder() / name);
        return std::string(std::istreambuf_iterator<char>(input.stream()), {});
    };
    CHECK(read("19700101-00.dat.gz") == "3599999999 first\n");
    CHECK(read("19700101-01.dat.gz") == "3600000000 second\n3599999998 late\n");
}

TEST_CASE_METHOD(logger_fixture, "Destruction requests stop and joins when ordinary shutdown throws")
{
    temporary_directory temporary;
    std::filesystem::path path;
    const auto diagnostic_path = temporary.path / "app.log";
    nom::init_logger(nom::main_logger, nom::log_config{.file = nom::logfile_config{.path = diagnostic_path.string()}});
    const nom::md_logger_config config{.store = plain_store(temporary), .flush_ms = {60000}};
    const auto started = std::chrono::steady_clock::now();
    {
        nom::md_logger logger(config);
        path = datafile(logger);
        REQUIRE(log_to_shared_queue(logger, event("{}")));
        busy_queue_attempts = 1;
        REQUIRE(logger.log(event("pending")));
        failed_queue_locks = 1;
    }
    const auto unused_failures = std::exchange(failed_queue_locks, 0);
    CHECK(unused_failures == 0);
    CHECK(std::chrono::steady_clock::now() - started < 3s);
    CHECK(contents(path) == "1234 {}\n");
    const auto file_index = nlohmann::json::parse(contents(path.parent_path() / "meta" / "index.json"));
    CHECK(file_index.at("files").at(0).at("record_count") == 1);
    nom::flush_logger(nom::main_logger);
    CHECK(contents(diagnostic_path).find("MD logger cleanup failed; pending data may be lost") != std::string::npos);
    nom::init_logger(nom::main_logger);
}

TEST_CASE_METHOD(logger_fixture, "Destruction drains a final pending buffer after the shared queue")
{
    temporary_directory temporary;
    std::filesystem::path path;
    const nom::md_logger_config config{.store = plain_store(temporary), .flush_ms = {60000}};
    {
        nom::md_logger logger(config);
        path = datafile(logger);
        REQUIRE(logger.log(event("first")));
        busy_queue_attempts = 1;
        const bool accepted = logger.log(event("second"));
        const auto unused_attempts = std::exchange(busy_queue_attempts, 0);
        REQUIRE(unused_attempts == 0);
        REQUIRE(accepted);
    }
    CHECK(contents(path) == "1234 first\n1234 second\n");
}

TEST_CASE_METHOD(logger_fixture, "Flush threshold and timer both make progress before stop")
{
    temporary_directory temporary;
    SECTION("record threshold")
    {
        const nom::md_logger_config config{.store = plain_store(temporary), .flush_records = {2}, .flush_ms = {60000}};
        nom::md_logger logger(config);
        REQUIRE(log_to_shared_queue(logger, event("{}")));
        REQUIRE(log_to_shared_queue(logger, event("{}")));
        REQUIRE(wait_until([&] { return logger.stats().flushed_messages == 2; }));
        REQUIRE(logger.stop());
    }
    SECTION("idle timer")
    {
        const nom::md_logger_config config{.store = plain_store(temporary), .flush_ms = {10}};
        nom::md_logger logger(config);
        REQUIRE(log_to_shared_queue(logger, event("{}")));
        REQUIRE(wait_until([&] { return logger.stats().flushed_messages == 1; }));
        REQUIRE(logger.stop());
    }
}

TEST_CASE_METHOD(logger_fixture, "Successive batches use the same open data file")
{
    temporary_directory temporary;
    for (const bool compressed : {false, true})
    {
        const nom::md_logger_config config{
            .store = {.folder_prefix{(temporary.path / "capture").string()}, .compression{compressed}},
            .flush_records = {1}};
        nom::md_logger logger(config);
        REQUIRE(log_to_shared_queue(logger, event("first")));
        REQUIRE(wait_until([&] { return logger.stats().flushed_messages == 1; }));

        // A retained descriptor follows the rename. Reopening by name would create a second file.
        const auto original = logger.folder() / (compressed ? "19700101-00.dat.gz" : "19700101-00.dat");
        const auto moved = temporary.path / original.filename();
        std::filesystem::rename(original, moved);
        REQUIRE(log_to_shared_queue(logger, event("second")));
        REQUIRE(wait_until([&] { return logger.stats().flushed_messages == 2; }));
        CHECK_FALSE(std::filesystem::exists(original));
        std::filesystem::rename(moved, original);
        REQUIRE(logger.stop());
        nom::read_fstream input(original);
        const std::string records{std::istreambuf_iterator<char>{input.stream()}, {}};
        CHECK(records == "1234 first\n1234 second\n");
    }
}

TEST_CASE_METHOD(logger_fixture, "The producer makes progress while filesystem writes are blocked")
{
    temporary_directory temporary;
    const nom::md_logger_config config{.store = plain_store(temporary), .flush_records = {1}};
    nom::md_logger logger(config);
    stream_fault fault;
    fault.conversion->hold = true;
    REQUIRE(log_to_shared_queue(logger, event(R"({"n":1})")));
    REQUIRE(wait_until([&] { return fault.conversion->entered.load(); }));
    // Use a separate producer so a lock regression fails with a deadline rather than hanging the test.
    std::atomic<bool> accepted{};
    std::thread producer([&] { accepted = logger.log(event(R"({"n":2})")); });
    const bool progressed = wait_until([&] { return accepted.load(); });
    fault.release();
    producer.join();
    REQUIRE(progressed);
    REQUIRE(logger.stop());
    CHECK(contents(datafile(logger)) == "1234 {\"n\":1}\n1234 {\"n\":2}\n");
}

TEST_CASE_METHOD(logger_fixture, "A busy queue uses the pending buffer and preserves acceptance order")
{
    temporary_directory temporary;
    const nom::md_logger_config config{.store = plain_store(temporary), .flush_ms = {60000}};
    nom::md_logger logger(config);
    REQUIRE(log_to_shared_queue(logger, event("first")));
    const auto queued_before_contention = logger.stats().queued_messages;
    busy_queue_attempts = 2;
    const bool second = logger.log(event("second"));
    const bool third = logger.log(event("third"));
    const auto unused_attempts = std::exchange(busy_queue_attempts, 0);
    REQUIRE(unused_attempts == 0);
    REQUIRE(second);
    REQUIRE(third);
    CHECK(logger.stats().queued_messages == queued_before_contention);

    std::string expected = "1234 first\n1234 second\n1234 third\n";
    std::uint64_t expected_messages = 3;
    SECTION("the next successful enqueue transfers the pending buffer first")
    {
        REQUIRE(log_to_shared_queue(logger, event("fourth")));
        expected += "1234 fourth\n";
        ++expected_messages;
    }
    SECTION("stop transfers the pending buffer without another enqueue")
    {
    }
    REQUIRE(logger.stop());
    REQUIRE(logger.stop());
    CHECK_FALSE(logger.log(event("after stop")));
    CHECK(contents(datafile(logger)) == expected);
    CHECK(logger.stats().queued_messages == expected_messages);
    CHECK(logger.stats().flushed_messages == expected_messages);
}

TEST_CASE_METHOD(logger_fixture, "A reported output stream failure stops capture")
{
    temporary_directory temporary;
    const nom::md_logger_config config{.store = plain_store(temporary), .flush_records = {1}};
    nom::md_logger logger(config);
    stream_fault fault;
    fault.conversion->fail = true;
    REQUIRE(log_to_shared_queue(logger, event("payload")));
    REQUIRE(wait_until([&] { return logger.error().has_value(); }));
    CHECK(fault.conversion->entered.load());
    CHECK_FALSE(logger.stop());
    CHECK_FALSE(logger.log(event("{}")));
    CHECK(logger.stats().queued_messages == 1);
    CHECK(logger.stats().flushed_messages == 0);
}

TEST_CASE_METHOD(logger_fixture, "A colliding hourly file is preserved and reported during feed silence")
{
    temporary_directory temporary;
    const nom::md_logger_config config{.store = {.folder_prefix{(temporary.path / "capture").string()}},
                                       .flush_records = {1}};
    nom::md_logger logger(config);
    const auto folder = logger.folder();
    const auto collision = folder / "19700101-01.dat.gz";
    std::ofstream(collision) << "existing data";
    REQUIRE(log_to_shared_queue(logger, event("first")));
    REQUIRE(log_to_shared_queue(logger, {nom::clock::time_point{1h}, "second"}));
    REQUIRE(wait_until([&] { return logger.error().has_value(); }));
    CHECK_FALSE(logger.stop());
    CHECK(logger.error()->find("MD data file already exists") != std::string::npos);
    const auto file_index = nlohmann::json::parse(contents(folder / "meta" / "index.json"));
    const auto& files = file_index.at("files");
    REQUIRE(files.size() == 1);
    const auto previous_file = folder / "19700101-00.dat.gz";
    constexpr std::string_view expected = "1234 first\n";
    CHECK(files.front().at("record_count") == 1);
    CHECK(files.front().at("last_record_at") == nom::clock::format_utc(nom::clock::from_ts(1234)));
    CHECK(files.front().at("size_bytes") == expected.size());
    CHECK(logger.folder() == folder);
    CHECK(contents(collision) == "existing data");
    nom::read_fstream previous(previous_file);
    CHECK(std::string(std::istreambuf_iterator<char>(previous.stream()), {}) == expected);
}

TEST_CASE_METHOD(logger_fixture, "Invalid file and flush settings fail before creating output")
{
    temporary_directory temporary;
    const nom::md_logger_config missing_store{};
    const nom::md_logger_config zero_records{.store = plain_store(temporary), .flush_records = {0}};
    const nom::md_logger_config zero_period{.store = plain_store(temporary), .flush_ms = {0}};
    CHECK_THROWS_AS(nom::md_logger{missing_store}, std::invalid_argument);
    CHECK_THROWS_AS(nom::md_logger{zero_records}, std::invalid_argument);
    CHECK_THROWS_AS(nom::md_logger{zero_period}, std::invalid_argument);
    CHECK_FALSE(std::filesystem::exists(temporary.path));
}

TEST_CASE_METHOD(logger_fixture, "MD logger exports its JSON config mapping", "[md_logger]")
{
    const nlohmann::json partial{
        {"store", {{"folder_prefix", "data/capture"}}}, {"flush_records", 8}, {"flush_ms", nullptr}};
    const auto config = partial.get<nom::md_logger_config>();
    const nlohmann::json expected_store{
        {"folder_prefix", "data/capture"}, {"datafile_prefix", ""}, {"compression", true}};
    const nlohmann::json expected{{"store", expected_store}, {"flush_records", 8}, {"flush_ms", 2000}};
    REQUIRE(nlohmann::json(config) == expected);
    REQUIRE(config.validate().has_value());
}
