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

namespace coinbase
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
            const auto request = config.is_spot() ? spot_subscription(config) : perp_subscription(config);
            if (!connection.send(request))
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
                if (cfg().is_spot())
                {
                    if (payload.contains("\"error\"") && nlohmann::json::parse(payload).value("type", "") == "error")
                        fail(payload);
                    return;
                }
                if (!payload.contains("\"id\"") && !payload.contains("\"error\""))
                    return;
                const auto reply = nlohmann::json::parse(payload);
                if (reply.contains("error"))
                    fail(reply.at("error").dump());
                else if (reply.value("id", 0) == 1 &&
                         !std::ranges::is_permutation(perp_topics_, reply.at("result").get<std::vector<std::string>>()))
                    fail("Exchange acknowledged an incomplete subscription");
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

        static std::string spot_subscription(const md_subscriber_config& config)
        {
            std::vector<std::string> channels{"heartbeat"};
            for (const auto& channel : *config.subscription.channels)
                channels.emplace_back(channel == "depth" ? "level2_batch" : channel == "trade" ? "matches" : "ticker");
            const nlohmann::json request = {
                {"type", "subscribe"}, {"product_ids", config.wire_symbols()}, {"channels", channels}};
            return request.dump();
        }

        std::string perp_subscription(const md_subscriber_config& config)
        {
            perp_topics_.clear();
            for (const auto& symbol : config.wire_symbols())
                for (const auto& channel : *config.subscription.channels)
                {
                    const auto wire = channel == "depth" ? "book" : channel == "trade" ? "trades" : "ticker";
                    perp_topics_.push_back(std::format("{}.{}.100ms", wire, symbol));
                }
            const nlohmann::json request = {{"jsonrpc", "2.0"},
                                            {"id", 1},
                                            {"method", "public/subscribe"},
                                            {"params", {{"channels", perp_topics_}}}};
            return request.dump();
        }

        void fail(std::string_view reason)
        {
            LERROR("Feed failed: {}", reason);
            relay::pass_response(this, nom::event::app_failed{});
        }

        nom::web_socket client_;
        std::vector<std::string> perp_topics_;
    };
} // namespace coinbase
