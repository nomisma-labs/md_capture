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

namespace upbit
{
    template <typename Traits> class md_subscriber
    {
        using relay = nom::relay<Traits>;

    public:
        md_subscriber() : client_(nom::ctx(this).get_io().get_executor(), endpoint())
        {
            auto params = client_.params();
            params.max_message_size = static_cast<unsigned>(*cfg().connection.max_message_size);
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
            if (!connection.send(subscription(cfg())))
                fail("Subscription send failed");
        }

        void operator()(nom::web_socket& connection, const nom::event::ws_data& event)
        {
            // Upbit sends UTF-8 JSON in a binary WebSocket frame.
            const auto payload = event.sv_data();
            relay::pass_response(this, nom::event::market_data{event.ts, payload});
            if (!connection.is_connected())
                return;
            if (!payload.contains("\"error\""))
                return;
            try
            {
                const auto reply = nlohmann::json::parse(payload);
                if (reply.contains("error") && !reply.at("error").is_null())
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

        static std::string subscription(const md_subscriber_config& config)
        {
            const auto symbols = config.wire_symbols();
            auto request = nlohmann::json::array();
            request.push_back({{"ticket", "nomisma-md"}});
            for (const auto& channel : *config.subscription.channels)
                request.push_back({{"type", channel == "depth" ? "orderbook" : channel}, {"codes", symbols}});
            request.push_back({{"format", "DEFAULT"}});
            return request.dump();
        }

        void fail(std::string_view reason)
        {
            LERROR("Feed failed: {}", reason);
            relay::pass_response(this, nom::event::app_failed{});
        }

        nom::web_socket client_;
    };
} // namespace upbit
