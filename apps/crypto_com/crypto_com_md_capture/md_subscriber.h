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

namespace crypto_com
{
    template <typename Traits> class md_subscriber
    {
        using relay = nom::relay<Traits>;

    public:
        md_subscriber()
            : client_(nom::ctx(this).get_io().get_executor(), endpoint()),
              subscribe_timer_(nom::ctx(this).create_timer("crypto_com.subscribe"))
        {
            subscribe_timer_.set_callback([this] { subscribe(); });
        }

        void on_request(nom::event::app_start event)
        {
            client_.connect(nom::web_socket::ws_delegate{std::ref(*this)});
            relay::pass_request(this, event);
        }

        void on_request(nom::event::app_stop event)
        {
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
            // Crypto.com asks clients to wait one second before subscribing.
            subscribe_timer_.arm_after(std::chrono::seconds(1));
        }

        void operator()(nom::web_socket& connection, const nom::event::ws_data& event)
        {
            const auto payload = event.sv_data();
            relay::pass_response(this, nom::event::market_data{event.ts, payload});
            if (!connection.is_connected())
                return;
            if (payload.contains("\"result\"") && !payload.contains("\"id\"") &&
                !payload.contains("\"public/heartbeat\""))
                return;

            try
            {
                const auto message = nlohmann::json::parse(payload);
                if (message.value("code", 0) != 0)
                {
                    fail(payload);
                    return;
                }
                if (message.value("method", "") == "public/heartbeat")
                {
                    const nlohmann::json reply = {{"id", message.at("id")}, {"method", "public/respond-heartbeat"}};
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

        void subscribe()
        {
            if (!client_.is_connected())
                return;
            const auto& config = cfg();
            const auto& channels = *config.subscription.channels;
            std::vector<std::string> topics;
            for (const auto& symbol : config.wire_symbols())
                for (const auto& channel : channels)
                    topics.push_back(channel == "depth" ? "book." + symbol + ".50" : channel + '.' + symbol);

            nlohmann::json params = {{"channels", topics}};
            if (std::ranges::contains(channels, "depth"))
            {
                params["book_subscription_type"] = "SNAPSHOT_AND_UPDATE";
                params["book_update_frequency"] = 10;
            }
            const nlohmann::json request = {{"id", 1},
                                            {"method", "subscribe"},
                                            {"params", std::move(params)},
                                            {"nonce", nom::clock::unix_milliseconds()}};
            if (!client_.send(request.dump()))
                fail("Subscription send failed");
        }

        void fail(std::string_view reason)
        {
            LERROR("Feed failed: {}", reason);
            relay::pass_response(this, nom::event::app_failed{});
        }

        nom::web_socket client_;
        nom::timer subscribe_timer_;
    };
} // namespace crypto_com
