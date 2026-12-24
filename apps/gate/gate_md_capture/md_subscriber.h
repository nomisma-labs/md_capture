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

namespace gate
{
    template <typename Traits> class md_subscriber
    {
        using relay = nom::relay<Traits>;

    public:
        md_subscriber()
            : client_(nom::ctx(this).get_io().get_executor(), endpoint()),
              subscribe_timer_(nom::ctx(this).create_timer("gate.subscribe"))
        {
            auto params = client_.params();
            params.max_message_size = static_cast<unsigned>(*cfg().connection.max_message_size);
            params.active_ping = nom::ws_params::client_ping_probe{};
            client_.update_params(params);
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
            requests_.clear();
            const auto& config = cfg();
            const auto symbols = config.wire_symbols();
            for (const auto& channel : *config.subscription.channels)
            {
                if (channel == "depth")
                {
                    for (const auto& symbol : symbols)
                    {
                        if (config.is_spot())
                            enqueue("spot.order_book", {symbol, "20", "100ms"});
                        else
                            enqueue("futures.order_book_update", {symbol, "100ms", "20"});
                    }
                }
                else
                {
                    const auto family = config.is_spot() ? "spot" : "futures";
                    const auto name = channel == "trade" ? "trades" : "book_ticker";
                    enqueue(std::format("{}.{}", family, name), symbols);
                }
            }
            subscribe();
        }

        void operator()(nom::web_socket& connection, const nom::event::ws_data& event)
        {
            const auto payload = event.sv_data();
            relay::pass_response(this, nom::event::market_data{event.ts, payload});
            if (!connection.is_connected())
                return;

            try
            {
                if (!payload.contains("\"error\"") && !payload.contains("\"subscribe\""))
                    return;
                const auto reply = nlohmann::json::parse(payload);
                if ((reply.contains("error") && !reply.at("error").is_null()) ||
                    (reply.value("event", "") == "subscribe" && reply.at("result").at("status") != "success"))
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

        void enqueue(std::string_view channel, const std::vector<std::string>& payload)
        {
            requests_.push_back({{"channel", channel}, {"event", "subscribe"}, {"payload", payload}});
        }

        void subscribe()
        {
            if (!client_.is_connected())
                return;
            auto& request = requests_.front();
            request["time"] =
                std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
                    .count();
            if (!client_.send(request.dump()))
            {
                fail("Subscription send failed");
                return;
            }
            requests_.pop_front();
            if (!requests_.empty())
                subscribe_timer_.arm_after(std::chrono::milliseconds(200));
        }

        void fail(std::string_view reason)
        {
            LERROR("Feed failed: {}", reason);
            relay::pass_response(this, nom::event::app_failed{});
        }

        nom::web_socket client_;
        nom::timer subscribe_timer_;
        std::deque<nlohmann::json> requests_;
    };
} // namespace gate
