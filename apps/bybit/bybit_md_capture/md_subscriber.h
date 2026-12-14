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

namespace bybit
{
    template <typename Traits> class md_subscriber
    {
        using relay = nom::relay<Traits>;

    public:
        md_subscriber()
            : client_(nom::ctx(this).io.get_executor(), endpoint()), heartbeat_(nom::ctx(this).io.get_executor())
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
            const auto& config = cfg();
            std::vector<std::string> args;
            for (const auto& symbol : config.wire_symbols())
                for (const auto& channel : *config.subscription.channels)
                {
                    args.push_back(std::format("{}{}", config.topic_prefix(channel), symbol));
                    // Spot tickers omit best quotes. Linear tickers already include them.
                    if (config.is_spot() && channel == "ticker")
                        args.push_back("orderbook.1." + symbol);
                }
            const nlohmann::json request = {{"op", "subscribe"}, {"args", args}};
            if (!connection.send(request.dump()))
            {
                fail("Subscription send failed");
                return;
            }
            arm_heartbeat();
        }

        void operator()(nom::web_socket& connection, const nom::event::ws_data& event)
        {
            const auto payload = event.sv_data();
            relay::pass_response(this, nom::event::market_data{event.ts, payload});
            if (!connection.is_connected())
                return;

            try
            {
                if (!payload.contains("\"success\"") && !payload.contains("\"error\""))
                    return;
                const auto reply = nlohmann::json::parse(payload);
                if ((reply.contains("error") && !reply.at("error").is_null()) || !reply.value("success", true))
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

        void arm_heartbeat()
        {
            const std::chrono::seconds period{static_cast<std::int64_t>(*cfg().connection.heartbeat_sec)};
            heartbeat_.arm_after(period,
                                 [this]
                                 {
                                     if (!client_.is_connected())
                                         return;
                                     if (!client_.send(R"({"op":"ping"})"))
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
        nom::timer heartbeat_;
    };
} // namespace bybit
