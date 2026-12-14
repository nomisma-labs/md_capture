// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#pragma once

#include <base/util/compiler_workarounds.h>
#include <json_config/nlohmann_json.h>
#include <spd_logger/logging.h>

#include "md_subscriber_config.h"

import std;
import nom.app;
import nom.asio_comm;
import nom.core;
import nom.md;

namespace lbank_perp
{
    template <typename Traits> class md_subscriber
    {
        using relay = nom::relay<Traits>;

    public:
        md_subscriber()
            : client_(nom::ctx(this).io.get_executor(), endpoint()), ping_timer_(nom::ctx(this).io.get_executor()),
              subscribe_timer_(nom::ctx(this).io.get_executor()), topics_(make_topics(cfg()))
        {
            auto params = client_.params();
            params.max_message_size = static_cast<unsigned>(*cfg().connection.max_message_size);
            client_.update_params(params);
        }

        void on_request(nom::event::app_start event)
        {
            client_.connect(nom::web_socket::ws_delegate{std::ref(*this)});
            relay::pass_request(this, event);
        }

        void on_request(nom::event::app_stop event)
        {
            ping_timer_.cancel();
            subscribe_timer_.cancel();
            client_.close();
            relay::pass_request(this, event);
        }

        void on_request(nom::event::app_health_check event)
        {
            relay::pass_request(this, event);
        }

        void operator()(nom::web_socket& connection, const nom::event::on_connected&)
        {
            LINFO("Connected: {}", connection.session_id());
            if (!connection.is_connected())
                return;
            start_ping_timer();
            subscribe(0);
        }

        void operator()(nom::web_socket& connection, const nom::event::ws_data& event)
        {
            const auto payload = event.sv_data();
            relay::pass_response(this, nom::event::market_data{event.ts, payload});
            if (!connection.is_connected())
                return;

            try
            {
                if (!payload.contains("\"ping\"") && !payload.contains("\"code\"") && !payload.contains("\"error\""))
                    return;
                const auto message = nlohmann::json::parse(payload);
                if (rejected(message) || (message.contains("data") && rejected(message.at("data"))))
                {
                    fail(payload);
                    return;
                }
                if (message.value("op", "") == "ping")
                {
                    const nlohmann::json reply = {{"op", "pong"}, {"ts", message.at("ts")}};
                    if (!connection.send(reply.dump()))
                        fail("Heartbeat reply send failed");
                }
            }
            catch (const std::exception& error)
            {
                fail(error.what());
            }
        }

        void operator()(nom::web_socket&, const nom::event::on_disconnected& event)
        {
            fail(event.reason);
        }

        void operator()(nom::web_socket&, const nom::event::network_error& event)
        {
            fail(event.message);
        }

    private:
        // GCC 16 warns about uninitialized storage if this constructor helper is const or inlined.
        NOM_GCC16_NOINLINE nom::url endpoint()
        {
            return nom::url(cfg().connection.endpoint);
        }

        const md_subscriber_config& cfg() const noexcept
        {
            return nom::ctx(this).cfg().md_subscriber;
        }

        static bool rejected(const nlohmann::json& message)
        {
            return (message.contains("code") && message.at("code") != 200) ||
                   (message.contains("error") && !message.at("error").is_null());
        }

        static std::vector<nlohmann::json> make_topics(const md_subscriber_config& config)
        {
            std::vector<nlohmann::json> topics;
            for (const auto& symbol : config.wire_symbols())
                for (const auto& channel : *config.subscription.channels)
                {
                    nlohmann::json topic = {
                        {"t", channel == "ticker" ? "tick" : channel}, {"ch", "linear"}, {"p", {{"pairs", {symbol}}}}};
                    if (channel == "depth")
                        topic["p"]["l"] = 25;
                    topics.push_back(std::move(topic));
                }
            return topics;
        }

        void subscribe(std::size_t index)
        {
            if (!client_.is_connected())
                return;
            const nlohmann::json request = {{"op", "sub"},
                                            {"tid", std::to_string(index + 1)},
                                            {"ts", nom::clock::unix_milliseconds()},
                                            {"tps", {topics_[index]}}};
            if (!client_.send(request.dump()))
            {
                fail("Subscription send failed");
                return;
            }
            if (index + 1 < topics_.size())
                subscribe_timer_.arm_after(std::chrono::milliseconds(200), [this, index] { subscribe(index + 1); });
        }

        void start_ping_timer()
        {
            const std::chrono::seconds period{static_cast<std::int64_t>(*cfg().connection.heartbeat_sec)};
            ping_timer_.arm_after(period,
                                  [this]
                                  {
                                      if (!client_.is_connected())
                                          return;
                                      const nlohmann::json ping = {{"op", "ping"},
                                                                   {"ts", nom::clock::unix_milliseconds()}};
                                      if (!client_.send(ping.dump()))
                                      {
                                          fail("Heartbeat send failed");
                                          return;
                                      }
                                      start_ping_timer();
                                  });
        }

        void fail(std::string_view reason)
        {
            LERROR("Feed failed: {}", reason);
            relay::pass_response(this, nom::event::app_failed{});
        }

        nom::web_socket client_;
        nom::timer ping_timer_;
        nom::timer subscribe_timer_;
        std::vector<nlohmann::json> topics_;
    };
} // namespace lbank_perp
