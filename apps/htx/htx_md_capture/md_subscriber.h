// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#pragma once

#include <base/util/compiler_workarounds.h>
#include <json_config/nlohmann_json.h>
#include <spd_logger/logging.h>
#include <zlib.h>

#include "md_subscriber_config.h"

import std;
import nom.app;
import nom.asio_comm;
import nom.core;
import nom.md;

namespace htx
{
    namespace detail
    {
        inline std::string decode_gzip(std::string_view payload)
        {
            if (!payload.starts_with("\x1f\x8b"))
                return std::string(payload);
            z_stream stream{};
            if (inflateInit2(&stream, MAX_WBITS + 16) != Z_OK)
                throw std::runtime_error("Cannot initialize HTX gzip decoder");
            struct cleanup
            {
                z_stream& stream;
                ~cleanup()
                {
                    inflateEnd(&stream);
                }
            } guard{stream};
            stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(payload.data()));
            stream.avail_in = static_cast<uInt>(payload.size());
            std::string result;
            std::array<char, 16384> chunk;
            for (;;)
            {
                stream.next_out = reinterpret_cast<Bytef*>(chunk.data());
                stream.avail_out = chunk.size();
                const auto status = inflate(&stream, Z_NO_FLUSH);
                const auto count = chunk.size() - stream.avail_out;
                if (result.size() + count > 16 * 1024 * 1024)
                    throw std::runtime_error("HTX decoded message exceeds 16 MiB");
                result.append(chunk.data(), count);
                if (status == Z_STREAM_END && stream.avail_in == 0)
                    return result;
                if (status != Z_OK)
                    throw std::runtime_error("Invalid HTX gzip message");
            }
        }
    } // namespace detail

    template <typename Traits> class md_subscriber
    {
        using relay = nom::relay<Traits>;

    public:
        md_subscriber()
            : client_(nom::ctx(this).get_io().get_executor(), endpoint()),
              subscribe_timer_(nom::ctx(this).create_timer("htx.subscribe")), requests_(make_subscriptions(cfg()))
        {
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
            try
            {
                const auto payload = detail::decode_gzip(event.sv_data());
                relay::pass_response(this, nom::event::market_data{event.ts, payload});
                if (!connection.is_connected() || (!payload.contains("\"ping\"") && !payload.contains("\"status\"")))
                    return;
                const auto message = nlohmann::json::parse(payload);
                if (message.value("status", "") == "error")
                {
                    fail(payload);
                    return;
                }
                if (message.contains("ping"))
                {
                    const nlohmann::json reply = {{"pong", message.at("ping")}};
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
                    const auto wire = channel == "ticker" ? "bbo" : channel == "trade" ? "trade.detail" : "depth.step0";
                    const nlohmann::json request = {{"sub", std::format("market.{}.{}", symbol, wire)},
                                                    {"id", std::to_string(requests.size() + 1)}};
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
} // namespace htx
