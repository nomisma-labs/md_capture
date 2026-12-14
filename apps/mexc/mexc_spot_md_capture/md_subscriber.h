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

namespace mexc_spot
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
            const auto& config = cfg();
            std::vector<std::string> streams;
            for (const auto& symbol : config.wire_symbols())
                for (const auto& channel : *config.subscription.channels)
                {
                    const auto stream = channel == "depth" ? "depth" : channel == "trade" ? "deals" : "bookTicker";
                    streams.push_back(std::format("spot@public.aggre.{}.v3.api.pb@100ms@{}", stream, symbol));
                }
            const nlohmann::json request = {{"method", "SUBSCRIPTION"}, {"params", streams}};
            if (!connection.send(request.dump()))
                fail("Subscription send failed");
            else
                schedule_ping();
        }

        void operator()(nom::web_socket& connection, const nom::event::ws_data& event)
        {
            const auto payload = event.sv_data();
            relay::pass_response(this, nom::event::market_data{event.ts, payload});
            if (!connection.is_connected())
                return;

            // The Protobuf wrapper carries the market stream. Control replies use JSON.
            const auto start = payload.find_first_not_of(" \t\r\n");
            if (start == payload.npos || payload[start] != '{')
                return;
            const auto reply = nlohmann::json::parse(payload, nullptr, false);
            if (reply.is_object() && ((reply.contains("code") && reply["code"] != 0) ||
                                      (reply.contains("error") && !reply["error"].is_null())))
                fail(payload);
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

        void schedule_ping()
        {
            ping_timer_.arm_after(std::chrono::seconds(*cfg().connection.heartbeat_sec),
                                  [this]
                                  {
                                      if (!client_.is_connected())
                                          return;
                                      if (!client_.send(R"({"method":"PING"})"))
                                          fail("Ping send failed");
                                      else
                                          schedule_ping();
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
} // namespace mexc_spot
