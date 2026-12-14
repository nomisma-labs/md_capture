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

namespace kucoin
{
    template <typename Traits> class md_subscriber
    {
        using relay = nom::relay<Traits>;

    public:
        md_subscriber()
            : client_(nom::ctx(this).io.get_executor(), endpoint()), subscribe_timer_(nom::ctx(this).io.get_executor()),
              heartbeat_(nom::ctx(this).io.get_executor())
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
            subscribe_timer_.cancel();
            heartbeat_.cancel();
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
            requests_ = subscriptions(cfg());
            next_request_ = 0;
            arm_heartbeat();
            subscribe();
        }

        void operator()(nom::web_socket& connection, const nom::event::ws_data& event)
        {
            const auto payload = event.sv_data();
            relay::pass_response(this, nom::event::market_data{event.ts, payload});
            if (!connection.is_connected())
                return;
            if (!payload.contains("\"error\"") && !payload.contains("\"result\""))
                return;
            try
            {
                const auto reply = nlohmann::json::parse(payload);
                if ((reply.contains("error") && !reply.at("error").is_null()) ||
                    (reply.contains("result") && (reply.at("result") == false || reply.at("result") == "false")))
                    fail(payload);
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

        static std::vector<std::string> subscriptions(const md_subscriber_config& config)
        {
            std::vector<std::string> requests;
            const auto add = [&](const std::string& symbol, std::string_view channel, std::string_view depth)
            {
                nlohmann::json request = {{"id", std::to_string(requests.size() + 1)},
                                          {"action", "SUBSCRIBE"},
                                          {"tradeType", config.is_spot() ? "SPOT" : "FUTURES"},
                                          {"channel", channel},
                                          {"symbol", symbol}};
                if (!depth.empty())
                    request["depth"] = depth;
                requests.push_back(request.dump());
            };
            for (const auto& symbol : config.wire_symbols())
                for (const auto& channel : *config.subscription.channels)
                {
                    if (channel == "depth")
                        add(symbol, "obu", "50");
                    else
                        add(symbol, channel, "");
                    // The ticker updates on trades. Also request best quotes from the one-level book.
                    if (channel == "ticker")
                        add(symbol, "obu", "1");
                }
            return requests;
        }

        void subscribe()
        {
            if (!client_.is_connected())
                return;
            if (!client_.send(requests_[next_request_++]))
            {
                fail("Subscription send failed");
                return;
            }
            if (next_request_ < requests_.size())
                subscribe_timer_.arm_after(std::chrono::milliseconds(200), [this] { subscribe(); });
        }

        void arm_heartbeat()
        {
            const std::chrono::seconds period{static_cast<std::int64_t>(*cfg().connection.heartbeat_sec)};
            heartbeat_.arm_after(period,
                                 [this]
                                 {
                                     if (!client_.is_connected())
                                         return;
                                     if (!client_.send(R"({"op":"ping","id":"keepalive"})"))
                                     {
                                         fail("Application ping send failed");
                                         return;
                                     }
                                     arm_heartbeat();
                                 });
        }

        void fail(std::string_view reason)
        {
            LERROR("Feed failed: {}", reason);
            relay::pass_response(this, nom::event::app_failed{});
        }

        nom::web_socket client_;
        nom::timer subscribe_timer_;
        std::vector<std::string> requests_;
        std::size_t next_request_{};
        nom::timer heartbeat_;
    };
} // namespace kucoin
