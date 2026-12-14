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

namespace xt
{
    template <typename Traits> class md_subscriber
    {
        using relay = nom::relay<Traits>;

    public:
        md_subscriber()
            : client_(nom::ctx(this).io.get_executor(), endpoint()), ping_timer_(nom::ctx(this).io.get_executor())
        {
            auto params = client_.params();
            params.max_message_size = static_cast<unsigned>(*cfg().connection.max_message_size);
            params.permessage_deflate = true;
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
            {
                fail("Subscription send failed");
                return;
            }
            start_ping_timer();
        }

        void operator()(nom::web_socket& connection, const nom::event::ws_data& event)
        {
            const auto payload = event.sv_data();
            if (payload == "pong")
                return;
            relay::pass_response(this, nom::event::market_data{event.ts, payload});
            if (!connection.is_connected())
                return;

            try
            {
                if (!payload.contains("\"code\"") && !payload.contains("\"rc\"") && !payload.contains("\"error\""))
                    return;
                const auto message = nlohmann::json::parse(payload);
                if (message.value("code", 0) != 0 || message.value("rc", 0) != 0 ||
                    (message.contains("error") && !message.at("error").is_null()))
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
            std::vector<std::string> topics;
            for (const auto& symbol : config.wire_symbols())
                for (const auto& channel : *config.subscription.channels)
                {
                    if (channel == "depth")
                        topics.push_back(config.is_spot() ? std::format("depth@{},20", symbol)
                                                          : std::format("depth_update@{},100ms", symbol));
                    else if (channel == "ticker")
                        topics.push_back((config.is_spot() ? "ticker@" : "agg_ticker@") + symbol);
                    else
                        topics.push_back("trade@" + symbol);
                }
            const nlohmann::json request = {
                {"method", config.is_spot() ? "subscribe" : "SUBSCRIBE"}, {"params", topics}, {"id", "1"}};
            return request.dump();
        }

        void start_ping_timer()
        {
            const std::chrono::seconds period{static_cast<std::int64_t>(*cfg().connection.heartbeat_sec)};
            ping_timer_.arm_after(period,
                                  [this]
                                  {
                                      if (!client_.is_connected())
                                          return;
                                      if (!client_.send("ping"))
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
    };
} // namespace xt
