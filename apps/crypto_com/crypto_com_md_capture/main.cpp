// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include "../../common/md_subscriber.h"

namespace capture
{
    namespace
    {
        strings subscription_requests(const strings& symbols, const strings& channels)
        {
            strings topics;
            for (const auto& symbol : symbols)
                for (const auto& channel : channels)
                    topics.push_back(channel == "depth" ? "book." + symbol + ".10" : channel + '.' + symbol);
            const nlohmann::json request = {{"id", 1},
                                            {"method", "subscribe"},
                                            {"params", {{"channels", topics}}},
                                            {"nonce", nom::clock::unix_milliseconds()}};
            return {request.dump()};
        }

        std::string control_reply(std::string_view payload, const strings&)
        {
            if (!payload.contains("\"result\"") || payload.contains("\"public/heartbeat\""))
            {
                const auto message = nlohmann::json::parse(payload);
                if (message.value("code", 0) != 0)
                    throw std::runtime_error(message.dump());
                if (message.value("method", "") == "public/heartbeat")
                    return nlohmann::json{{"id", message.at("id")}, {"method", "public/respond-heartbeat"}}.dump();
            }
            return {};
        }

        constexpr feed_protocol protocol{.max_pairs = 100,
                                         .requests = subscription_requests,
                                         .control_reply = control_reply,
                                         .initial_delay = std::chrono::seconds(1)};
    } // namespace

    const std::array<market_feed, 2> markets{{
        {"crypto_com_spot",
         "wss://stream.crypto.com/exchange/v1/market",
         protocol,
         [](std::string_view symbol) { return symbol.contains('_') && !symbol.ends_with("-PERP"); }},
        {"crypto_com_perp",
         "wss://stream.crypto.com/exchange/v1/market",
         protocol,
         [](std::string_view symbol) { return symbol.ends_with("-PERP"); }},
    }};
} // namespace capture

int main(int argc, char** argv)
{
    return capture::run<capture::config, capture::md_subscriber>(argc, argv, "crypto_com_md_capture");
}
