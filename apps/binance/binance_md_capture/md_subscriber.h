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

namespace binance
{
    template <typename Traits> class md_subscriber
    {
        using relay = nom::relay<Traits>;

    public:
        md_subscriber() : client_(nom::ctx(this).get_io().get_executor(), endpoint())
        {
            if (cfg().is_spot())
                return;
            auto params = client_.params();
            params.active_ping = nom::ws_params::client_ping_probe{};
            client_.update_params(params);
        }

        void on_request(nom::event::app_start event)
        {
            client_.connect(nom::web_socket::ws_delegate{std::ref(*this)});
            relay::pass_request(this, event);
        }

        void on_request(nom::event::app_stop event)
        {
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
            std::vector<std::string> streams;
            for (const auto& symbol : config.wire_symbols())
                for (const auto& channel : *config.subscription.channels)
                {
                    const auto stream = channel == "depth"   ? "depth@100ms"
                                        : channel == "trade" ? "trade"
                                                             : "bookTicker";
                    streams.push_back(std::format("{}@{}", symbol, stream));
                }
            const nlohmann::json request = {{"method", "SUBSCRIBE"}, {"params", streams}, {"id", 1}};
            if (!connection.send(request.dump()))
                fail("Subscription send failed");
        }

        void operator()(nom::web_socket& connection, const nom::event::ws_data& event)
        {
            const auto payload = event.sv_data();
            relay::pass_response(this, nom::event::market_data{event.ts, payload});
            if (!connection.is_connected())
                return;

            try
            {
                if (!payload.contains("\"code\"") && !payload.contains("\"error\"") && !payload.contains("\"id\""))
                    return;
                const auto reply = nlohmann::json::parse(payload);
                if (reply.contains("code") || reply.contains("error") ||
                    (reply.contains("id") && (reply.at("id") != 1 || !reply.at("result").is_null())))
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

        void fail(std::string_view reason)
        {
            LERROR("Feed failed: {}", reason);
            relay::pass_response(this, nom::event::app_failed{});
        }

        nom::web_socket client_;
    };
} // namespace binance
