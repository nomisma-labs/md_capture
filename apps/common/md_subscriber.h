// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#pragma once

#include "capture_app.h"

#include <spd_logger/logging.h>

import std;
import nom.app;
import nom.asio_comm;
import nom.core;
import nom.md;

namespace capture
{
    using namespace nom::cfg_types;
    using strings = std::vector<std::string>;

    // Each executable supplies its two public feeds. The saved market identifies the wire format for replay.
    struct feed_protocol
    {
        std::size_t max_pairs;
        strings (*requests)(const strings& symbols, const strings& channels);
        std::string (*control_reply)(std::string_view payload, const strings& requests);
        std::chrono::milliseconds initial_delay{};
        std::chrono::milliseconds request_interval{};
        bool control_ping{};
        std::string (*decode)(std::string_view payload){};
    };

    struct market_feed
    {
        std::string_view market;
        std::string_view endpoint;
        const feed_protocol& protocol;
        bool (*accepts_symbol)(std::string_view);
        bool lowercase_symbols{};
    };

    extern const std::array<market_feed, 2> markets;

    struct connection_config
    {
        cfg_optional<cfg_string> endpoint;
    };
    NOM_JCONFIG(connection_config, endpoint)

    struct subscription_config
    {
        cfg_vector<cfg_string> symbols;
        cfg_defaulted<cfg_vector<cfg_string>> channels{{"ticker", "trade", "depth"}};
    };
    NOM_JCONFIG(subscription_config, symbols, channels)

    struct md_subscriber_config
    {
        cfg_string market;
        cfg_defaulted<connection_config> connection;
        subscription_config subscription;

        const market_feed& feed() const
        {
            for (const auto& item : markets)
                if (item.market == market)
                    return item;
            throw std::invalid_argument(std::format("/market must be {} or {}", markets[0].market, markets[1].market));
        }

        nom::url endpoint() const
        {
            return nom::url(connection->endpoint.value_or(std::string(feed().endpoint)));
        }

        strings wire_symbols() const
        {
            strings symbols = subscription.symbols;
            const auto& facet = std::use_facet<std::ctype<char>>(std::locale::classic());
            for (auto& symbol : symbols)
            {
                if (feed().lowercase_symbols)
                    facet.tolower(symbol.data(), symbol.data() + symbol.size());
                else
                    facet.toupper(symbol.data(), symbol.data() + symbol.size());
            }
            return symbols;
        }

        std::expected<void, std::string> validate() const
        {
            try
            {
                const auto& market_feed = feed();
                const auto& protocol = market_feed.protocol;
                if (endpoint().scheme() != "wss")
                    return std::unexpected("/connection/endpoint must use wss://");
                const auto symbols = wire_symbols();
                const auto& channels = *subscription.channels;
                if (symbols.empty() || channels.empty())
                    return std::unexpected("/subscription requires symbols and channels");
                if (symbols.size() > protocol.max_pairs / channels.size())
                    return std::unexpected(
                        std::format("/subscription exceeds {} symbol/channel pairs", protocol.max_pairs));
                for (const auto& symbol : symbols)
                {
                    if (symbol.empty() || !market_feed.accepts_symbol(symbol) ||
                        !std::ranges::all_of(symbol,
                                             [](unsigned char c)
                                             {
                                                 return c >= 0x80 || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                                                        (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '@';
                                             }))
                        return std::unexpected(
                            std::format("/subscription/symbols: invalid {} instrument {}", market, symbol));
                }
                if (std::set(symbols.begin(), symbols.end()).size() != symbols.size())
                    return std::unexpected("/subscription/symbols contains a duplicate after case normalization");
                for (const auto& channel : channels)
                    if (channel != "ticker" && channel != "trade" && channel != "depth")
                        return std::unexpected("/subscription/channels accepts ticker, trade and depth");
                if (std::set(channels.begin(), channels.end()).size() != channels.size())
                    return std::unexpected("/subscription/channels contains a duplicate");
            }
            catch (const std::invalid_argument& error)
            {
                return std::unexpected(error.what());
            }
            return {};
        }
    };
    NOM_JCONFIG(md_subscriber_config, market, connection, subscription)

    using config = app_config<md_subscriber_config>;
    NOM_JCONFIG(config, log, app_control, md_subscriber, md_sink)

    template <typename Traits> class md_subscriber
    {
        using relay = nom::relay<Traits>;

    public:
        explicit md_subscriber(const config& settings)
            : protocol_(settings.md_subscriber.feed().protocol),
              client_(nom::ctx(this).io.get_executor(), settings.md_subscriber.endpoint()),
              timer_(nom::ctx(this).io.get_executor())
        {
            if (protocol_.control_ping)
            {
                auto params = client_.params();
                params.active_ping = nom::ws_params::client_ping_probe{};
                client_.update_params(params);
            }
        }

        void on_request(nom::event::app_start event)
        {
            client_.connect(nom::web_socket::ws_delegate{std::ref(*this)});
            relay::pass_request(this, event);
        }

        void on_request(nom::event::app_stop event)
        {
            timer_.cancel();
            client_.close();
            relay::pass_request(this, event);
        }

        void operator()(nom::web_socket&, const nom::event::on_connected&)
        {
            LINFO("Connected: {}", client_.session_id());
            if (protocol_.initial_delay.count())
                timer_.arm_after(protocol_.initial_delay, [this] { subscribe(); });
            else
                subscribe();
        }

        void operator()(nom::web_socket&, const nom::event::ws_data& event)
        {
            try
            {
                std::string decoded;
                auto payload = event.sv_data();
                if (protocol_.decode)
                {
                    decoded = protocol_.decode(payload);
                    payload = decoded;
                }
                relay::pass_response(this, nom::event::market_data{event.ts, payload});
                if (!client_.is_connected())
                    return;
                const auto reply = protocol_.control_reply(payload, requests_);
                if (!reply.empty() && !client_.send(reply))
                    fail("Heartbeat reply send failed");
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
        const md_subscriber_config& cfg() const noexcept
        {
            return nom::ctx(this).cfg().md_subscriber;
        }

        void subscribe()
        {
            if (!client_.is_connected())
                return;
            if (requests_.empty())
                requests_ = protocol_.requests(cfg().wire_symbols(), *cfg().subscription.channels);
            if (!client_.send(requests_.at(next_request_++)))
            {
                fail("Subscription send failed");
                return;
            }
            if (next_request_ < requests_.size())
                timer_.arm_after(protocol_.request_interval, [this] { subscribe(); });
        }

        void fail(std::string_view reason)
        {
            LERROR("Feed failed: {}", reason);
            relay::pass_response(this, nom::event::app_failed{});
        }

        const feed_protocol& protocol_;
        nom::web_socket client_;
        nom::timer timer_;
        strings requests_;
        std::size_t next_request_{};
    };
} // namespace capture
