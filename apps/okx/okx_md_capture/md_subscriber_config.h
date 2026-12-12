// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#pragma once

#include <json_config/config.h>

import std;
import nom.core;

namespace okx
{
    using namespace nom::cfg_types;

    namespace detail
    {
        inline std::string normalized_symbol(std::string symbol)
        {
            const auto& facet = std::use_facet<std::ctype<char>>(std::locale::classic());

            facet.toupper(symbol.data(), symbol.data() + symbol.size());
            return symbol;
        }
    } // namespace detail

    struct connection_config
    {
        cfg_defaulted<cfg_string> endpoint{"wss://ws.okx.com/ws/v5/public"};
        cfg_defaulted<cfg_uint> heartbeat_sec{20};

        std::expected<void, std::string> validate() const;
    };

    NOM_JCONFIG(connection_config, endpoint, heartbeat_sec)

    struct subscription_config
    {
        cfg_vector<cfg_string> symbols;
        cfg_defaulted<cfg_vector<cfg_string>> channels{{"tickers", "trades", "books"}};

        std::expected<void, std::string> validate() const;
    };

    NOM_JCONFIG(subscription_config, symbols, channels)

    struct md_subscriber_config
    {
        cfg_defaulted<connection_config> connection;
        subscription_config subscription;

        std::expected<void, std::string> validate() const;
    };

    NOM_JCONFIG(md_subscriber_config, connection, subscription)

    inline std::expected<void, std::string> connection_config::validate() const
    {
        try
        {
            if (nom::url(*endpoint).scheme() != "wss")
                return std::unexpected("/endpoint must use wss://");
        }
        catch (const std::invalid_argument& error)
        {
            return std::unexpected(std::string("/endpoint: ") + error.what());
        }
        if (*heartbeat_sec == 0 || *heartbeat_sec >= 30)
            return std::unexpected("/heartbeat_sec must be 1..29");
        return {};
    }

    inline std::expected<void, std::string> subscription_config::validate() const
    {
        if (symbols.empty())
            return std::unexpected("/symbols must be nonempty");
        if (channels->empty())
            return std::unexpected("/channels must be nonempty");
        std::set<std::string> unique_symbols;
        for (const auto& symbol : symbols)
        {
            if (symbol.empty())
                return std::unexpected("/symbols contains an empty instrument ID");
            if (!unique_symbols.insert(detail::normalized_symbol(symbol)).second)
                return std::unexpected("/symbols contains a duplicate after uppercase normalization");
        }
        std::set<std::string> unique_channels;
        for (const auto& channel : *channels)
        {
            if (channel != "tickers" && channel != "trades" && channel != "books")
                return std::unexpected("/channels accepts tickers, trades and books");
            if (!unique_channels.insert(channel).second)
                return std::unexpected("/channels contains a duplicate");
        }
        return {};
    }

    inline std::expected<void, std::string> md_subscriber_config::validate() const
    {
        if (const auto result = connection->validate(); !result)
            return std::unexpected("/connection" + result.error());
        if (const auto result = subscription.validate(); !result)
            return std::unexpected("/subscription" + result.error());
        return {};
    }
} // namespace okx
