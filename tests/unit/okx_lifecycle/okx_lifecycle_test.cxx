// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <catch2/catch_test_macros.hpp>
#include <json_config/config.h>

#include "../../../apps/okx/okx_md_capture/md_subscriber.h"

import std;
import nom.app;
import nom.asio_comm;
import nom.core;
import nom.md;

using namespace std::chrono_literals;

namespace
{
    struct test_config
    {
        nom::cfg_defaulted<nom::app_control_config> app_control;
        nom::md_sink_config md_sink;
        okx::md_subscriber_config md_subscriber;

        std::expected<void, std::string> validate() const
        {
            if (const auto result = app_control->validate(); !result)
                return result;
            if (const auto result = md_sink.validate(); !result)
                return result;
            return md_subscriber.validate();
        }
    };

    NOM_JCONFIG(test_config, app_control, md_sink, md_subscriber)

    template <typename Traits> struct trailing_probe
    {
        struct context_mixin
        {
            unsigned starts{};
            unsigned stops{};
            unsigned checks{};
        };

        void on_request(nom::event::app_start event)
        {
            ++nom::ctx(this).starts;
            nom::relay<Traits>::pass_request(this, event);
        }

        void on_request(nom::event::app_stop event)
        {
            ++nom::ctx(this).stops;
            nom::relay<Traits>::pass_request(this, event);
        }

        void on_request(nom::event::app_health_check event)
        {
            ++nom::ctx(this).checks;
            nom::relay<Traits>::pass_request(this, event);
        }
    };

    template <typename Traits> struct timestamp_probe
    {
        struct context_mixin
        {
            nom::clock::time_point received_at{};
        };

        void on_response(const nom::event::market_data& event)
        {
            nom::ctx(this).received_at = event.recv_ts;
            nom::relay<Traits>::pass_response(this, event);
        }
    };

    struct test_assembly : nom::assembly<test_assembly,
                                         nom::config_owner,
                                         nom::asio_service,
                                         nom::app_control,
                                         nom::md_sink,
                                         timestamp_probe,
                                         okx::md_subscriber,
                                         trailing_probe>
    {
        using config = test_config;
        struct custom_traits : nom::event_suppressors
        {
            using suppressed_requests = nom::type_list<nom::event::app_start,
                                                       nom::event::app_stop,
                                                       nom::event::app_health_check,
                                                       nom::event::app_finished,
                                                       nom::event::app_failed>;
        };
    };

    struct session_directory
    {
        std::filesystem::path path = std::filesystem::temp_directory_path() /
                                     std::format("nom_capture_test_{}_{}", nom::clock::ts(), std::random_device{}());
        ~session_directory()
        {
            std::filesystem::remove_all(path);
        }
    };

    test_config make_config(const session_directory& directory)
    {
        test_config config;
        config.app_control->health_check_period_msec = {0};
        config.md_sink.md_logger.store.folder_prefix = (directory.path / "capture").string();
        config.md_sink.md_logger.store.compression = {false};
        config.md_subscriber.connection->endpoint = {"wss://127.0.0.1:1"};
        config.md_subscriber.subscription.symbols = {"BTC-USDT"};
        return config;
    }
} // namespace

TEST_CASE("Application events reach nodes after the capture sink and subscriber")
{
    nom::init_logger(nom::main_logger);
    const session_directory directory;
    const auto config = make_config(directory);
    nom::relay<test_assembly> app(config);
    app.request(nom::event::app_start{});
    app.request(nom::event::app_health_check{});
    // Cancel before running the I/O context: no live exchange is needed.
    app.request(nom::event::app_stop{});
    app.request(nom::event::app_stop{});
    app.ctx().get_io().run_for(500ms);
    CHECK(app.ctx().starts == 1);
    CHECK(app.ctx().checks == 1);
    CHECK(app.ctx().stops == 1);
    CHECK(app.ctx().status() == nom::app_status::success);
    CHECK(app.ctx().get_io().stopped());
}

TEST_CASE("A failed sink forwards health checks without generating repeated stops")
{
    nom::init_logger(nom::main_logger);
    const session_directory directory;
    const auto config = make_config(directory);
    nom::relay<test_assembly> app(config);
    app.request(nom::event::app_start{});
    const std::filesystem::directory_iterator session(directory.path);
    REQUIRE(session != std::filesystem::directory_iterator{});
    REQUIRE(std::filesystem::create_directory(session->path() / "19700101-00.dat"));
    app.respond(nom::event::market_data{nom::clock::time_point{}, R"({"price":"1"})"});
    // Draining the writer exposes the storage failure deterministically.
    app.request(nom::event::app_stop{});
    REQUIRE(app.ctx().status() == nom::app_status::failure);
    REQUIRE(app.ctx().stops == 1);
    app.request(nom::event::app_health_check{});
    CHECK(app.ctx().checks == 1);
    CHECK(app.ctx().stops == 1);
    CHECK(app.ctx().status() == nom::app_status::failure);
}

TEST_CASE("Capture restarts preserve WebSocket receive timestamps in separate sessions")
{
    nom::init_logger(nom::main_logger);
    const session_directory directory;
    const auto config = make_config(directory);
    {
        nom::relay<test_assembly> app(config);
        okx::md_subscriber<test_assembly>& subscriber = static_cast<test_assembly::body&>(app.ctx());
        nom::web_socket connection(app.ctx().get_io().get_executor(),
                                   nom::url(*config.md_subscriber.connection->endpoint));
        for (unsigned run = 1; run <= 2; ++run)
        {
            app.ctx().get_io().restart();
            app.request(nom::event::app_start{});
            app.request(nom::event::app_start{});
            const auto payload = std::format("{{\"run\":{}}}", run);
            const auto received_at = nom::clock::from_ts(run);
            subscriber(connection, nom::event::ws_data{.ts = received_at, .data = payload});
            CHECK(app.ctx().received_at == received_at);
            app.request(nom::event::app_health_check{});
            // Cancel connection work before running the context: no server is required.
            app.request(nom::event::app_stop{});
            app.request(nom::event::app_stop{});
            app.ctx().get_io().run_for(500ms);
            REQUIRE(app.ctx().status() == nom::app_status::success);
            CHECK(app.ctx().starts == run);
            CHECK(app.ctx().stops == run);
            CHECK(app.ctx().checks == run);
            CHECK(app.ctx().get_io().stopped());
        }
    }
    std::set<std::string> contents;
    for (const auto& session : std::filesystem::directory_iterator(directory.path))
    {
        std::ifstream input(session.path() / "19700101-00.dat");
        REQUIRE(input.is_open());
        contents.emplace(std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{});
    }
    CHECK(contents == std::set<std::string>{"1 {\"run\":1}\n", "2 {\"run\":2}\n"});
}
