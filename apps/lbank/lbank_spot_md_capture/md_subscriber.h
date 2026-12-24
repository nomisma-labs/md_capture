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

namespace lbank_spot
{
    template <typename Traits> class md_subscriber
    {
        using relay = nom::relay<Traits>;

    public:
        md_subscriber()
            : client_(nom::ctx(this).get_io().get_executor(), endpoint()),
              subscribe_timer_(nom::ctx(this).create_timer("lbank_spot.subscribe")),
              requests_(make_subscriptions(cfg()))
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
                if (!payload.contains("\"ping\"") && !payload.contains("\"error\""))
                    return;
                const auto message = nlohmann::json::parse(payload);
                if (message.contains("error") && !message.at("error").is_null())
                {
                    fail(payload);
                    return;
                }
                if (message.value("action", "") == "ping")
                {
                    const nlohmann::json reply = {{"action", "pong"}, {"pong", message.at("ping")}};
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

        static std::vector<std::string> make_subscriptions(const md_subscriber_config& config)
        {
            std::vector<std::string> requests;
            for (const auto& symbol : config.wire_symbols())
                for (const auto& channel : *config.subscription.channels)
                {
                    nlohmann::json request = {{"action", "subscribe"},
                                              {"subscribe", channel == "ticker" ? "tick" : channel},
                                              {"pair", symbol}};
                    if (channel == "depth")
                        request["depth"] = "100";
                    requests.push_back(request.dump());
                }
            return requests;
        }

        void subscribe(std::size_t index)
        {
            if (!client_.is_connected())
                return;
            if (!client_.send(requests_[index]))
            {
                fail("Subscription send failed");
                return;
            }
            if (index + 1 < requests_.size())
            {
                subscribe_timer_.set_callback([this, index] { subscribe(index + 1); });
                subscribe_timer_.arm_after(std::chrono::milliseconds(200));
            }
        }

        void fail(std::string_view reason)
        {
            LERROR("Feed failed: {}", reason);
            relay::pass_response(this, nom::event::app_failed{});
        }

        nom::web_socket client_;
        nom::timer subscribe_timer_;
        std::vector<std::string> requests_;
    };
} // namespace lbank_spot
