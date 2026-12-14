// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#pragma once

#include <json_config/config.h>

import std;
import nom.core;

namespace bitget
{
    using namespace nom::cfg_types;

    struct connection_config
    {
        cfg_string endpoint;
        cfg_defaulted<cfg_uint> max_message_size{16 * 1024 * 1024};
        cfg_defaulted<cfg_uint> heartbeat_sec{20};

        std::expected<void, std::string> validate() const
        {
            try
            {
                if (nom::url(endpoint).scheme() != "wss")
                    return std::unexpected("/endpoint must use wss://");
            }
            catch (const std::invalid_argument& error)
            {
                return std::unexpected(std::string("/endpoint: ") + error.what());
            }
            if (*max_message_size == 0 || *max_message_size > std::numeric_limits<unsigned>::max())
                return std::unexpected("/max_message_size must be a positive unsigned byte count");
            if (*heartbeat_sec == 0 || *heartbeat_sec > 30)
                return std::unexpected("/heartbeat_sec must be 1..30");
            return {};
        }
    };

    NOM_JCONFIG(connection_config, endpoint, max_message_size, heartbeat_sec)

    struct subscription_config
    {
        cfg_vector<cfg_string> symbols;
        cfg_defaulted<cfg_vector<cfg_string>> channels{{"ticker", "trade", "depth"}};
    };

    NOM_JCONFIG(subscription_config, symbols, channels)

    struct md_subscriber_config
    {
        cfg_string market;
        connection_config connection;
        subscription_config subscription;

        bool is_spot() const noexcept
        {
            return market == "bitget_spot";
        }

        const char* instrument_type() const noexcept
        {
            return is_spot() ? "spot" : "usdt-futures";
        }

        static std::string_view topic(std::string_view channel) noexcept
        {
            return channel == "depth" ? "books" : channel == "trade" ? "publicTrade" : "ticker";
        }

        std::vector<std::string> wire_symbols() const
        {
            auto symbols = subscription.symbols;
            const auto& facet = std::use_facet<std::ctype<char>>(std::locale::classic());
            for (auto& symbol : symbols)
                facet.toupper(symbol.data(), symbol.data() + symbol.size());
            return symbols;
        }

        std::expected<void, std::string> validate() const
        {
            if (!is_spot() && market != "bitget_perp")
                return std::unexpected("/market must be bitget_spot or bitget_perp");
            if (const auto result = connection.validate(); !result)
                return std::unexpected("/connection" + result.error());
            const auto& channels = *subscription.channels;
            if (subscription.symbols.empty() || channels.empty())
                return std::unexpected("/subscription requires symbols and channels");
            constexpr std::size_t max_pairs = 100;
            if (subscription.symbols.size() > max_pairs / channels.size())
                return std::unexpected(std::format("/subscription exceeds {} symbol/channel pairs", max_pairs));
            std::set<std::string> unique_symbols;
            for (const auto& symbol : wire_symbols())
            {
                if (symbol.empty() || !std::ranges::all_of(symbol,
                                                           [spot = is_spot()](unsigned char c)
                                                           {
                                                               return (c >= 'A' && c <= 'Z') ||
                                                                      (c >= '0' && c <= '9') ||
                                                                      (spot ? std::string_view("-_/.:@").contains(c)
                                                                            : c >= 0x80 || c == '_' || c == '-');
                                                           }))
                    return std::unexpected(
                        std::format("/subscription/symbols: invalid {} instrument {}", market, symbol));
                if (!unique_symbols.insert(symbol).second)
                    return std::unexpected("/subscription/symbols contains a duplicate after case normalization");
            }
            std::set<std::string> unique_channels;
            for (const auto& channel : channels)
            {
                if (channel != "ticker" && channel != "trade" && channel != "depth")
                    return std::unexpected("/subscription/channels accepts ticker, trade and depth");
                if (!unique_channels.insert(channel).second)
                    return std::unexpected("/subscription/channels contains a duplicate");
            }
            // Symbols have no JSON escapes. Count the compact args array, including commas and brackets.
            constexpr std::string_view item = R"({"instType":"","topic":"","symbol":""})";
            std::size_t bytes = 2 + subscription.symbols.size() * channels.size() - 1;
            for (const auto& symbol : subscription.symbols)
                for (const auto& channel : channels)
                {
                    bytes += item.size() + std::string_view(instrument_type()).size() + topic(channel).size() +
                             symbol.size();
                    if (bytes > 4096)
                        return std::unexpected("/subscription exceeds 4096 bytes of Bitget arguments");
                }
            return {};
        }
    };

    NOM_JCONFIG(md_subscriber_config, market, connection, subscription)
} // namespace bitget
