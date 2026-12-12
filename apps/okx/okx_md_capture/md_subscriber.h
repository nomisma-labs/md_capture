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

namespace okx
{
    template <typename Traits> class md_subscriber
    {
        using relay = nom::relay<Traits>;

    public:
        // config_owner constructs and validates the context before nodes; GCC 16 loses that ordering here.
        NOM_GCC16_IGNORE_BEGIN("-Wmaybe-uninitialized")
        md_subscriber()
            : request_(make_subscription(cfg().subscription)),
              client_(nom::ctx(this).io.get_executor(), nom::url(*cfg().connection->endpoint)),
              heartbeat_(nom::ctx(this).io.get_executor())
        {
        }
        NOM_GCC16_IGNORE_END

        void on_request(nom::event::app_start event)
        {
            awaiting_pong_ = false;
            client_.connect(nom::web_socket::ws_delegate{std::ref(*this)});
            relay::pass_request(this, event);
        }

        void on_request(nom::event::app_stop event)
        {
            heartbeat_.cancel();
            awaiting_pong_ = false;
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
            if (!connection.send(request_))
            {
                fail("Subscription send failed");
                return;
            }
            arm_heartbeat();
        }

        void operator()(nom::web_socket&, const nom::event::ws_data& event)
        {
            // OKX pong is application heartbeat traffic; data records contain received JSON objects.
            if (event.sv_data() != "pong")
                relay::pass_response(this, nom::event::market_data{event.ts, event.sv_data()});
            if (!client_.is_connected())
                return;
            if (!awaiting_pong_ || event.sv_data() == "pong")
            {
                awaiting_pong_ = false;
                arm_heartbeat();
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
        const md_subscriber_config& cfg() const noexcept
        {
            return nom::ctx(this).cfg().md_subscriber;
        }

        static std::string make_subscription(const subscription_config& config)
        {
            nlohmann::json args = nlohmann::json::array();
            for (const auto& symbol : config.symbols)
                for (const auto& channel : *config.channels)
                    args.push_back({{"channel", channel}, {"instId", detail::normalized_symbol(symbol)}});
            auto request = nlohmann::json{{"op", "subscribe"}, {"args", args}}.dump();
            if (request.size() > 64 * 1024)
                throw std::invalid_argument("Subscription exceeds 64 KiB");
            return request;
        }

        void fail(std::string_view reason)
        {
            LERROR("Feed failed: {}", reason);
            relay::pass_response(this, nom::event::app_failed{});
        }

        void arm_heartbeat()
        {
            const std::chrono::seconds period{static_cast<std::int64_t>(*cfg().connection->heartbeat_sec)};
            heartbeat_.arm_after(period,
                                 [this]
                                 {
                                     if (awaiting_pong_)
                                     {
                                         fail("Application pong deadline expired");
                                         return;
                                     }
                                     if (!client_.send("ping"))
                                     {
                                         fail("Application ping send failed");
                                         return;
                                     }
                                     awaiting_pong_ = true;
                                     arm_heartbeat();
                                 });
        }

        std::string request_;
        nom::web_socket client_;
        nom::timer heartbeat_;
        bool awaiting_pong_{};
    };
} // namespace okx
