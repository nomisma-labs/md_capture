// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include "../../common/deribit_protocol.h"

namespace capture
{
    namespace
    {
        strings spot_requests(const strings& symbols, const strings& channels)
        {
            strings wire_channels{"heartbeat"};
            for (const auto& channel : channels)
                wire_channels.emplace_back(channel == "depth"   ? "level2_batch"
                                           : channel == "trade" ? "matches"
                                                                : "ticker");
            const nlohmann::json request = {
                {"type", "subscribe"}, {"product_ids", symbols}, {"channels", wire_channels}};
            return {request.dump()};
        }

        std::string spot_reply(std::string_view payload, const strings&)
        {
            if (payload.contains("\"error\""))
            {
                const auto message = nlohmann::json::parse(payload);
                if (message.value("type", "") == "error")
                    throw std::runtime_error(message.dump());
            }
            return {};
        }

        constexpr feed_protocol spot{.max_pairs = 100, .requests = spot_requests, .control_reply = spot_reply};
    } // namespace

    const std::array<market_feed, 2> markets{{
        {"coinbase_spot",
         "wss://ws-feed.exchange.coinbase.com",
         spot,
         [](std::string_view symbol) { return symbol.contains('-') && !symbol.ends_with("-PERPETUAL"); }},
        {"coinbase_perp",
         "wss://streams.drb.coinbase.com/ws/api/v2",
         deribit_protocol,
         [](std::string_view symbol) { return symbol.ends_with("-PERPETUAL"); }},
    }};
} // namespace capture

int main(int argc, char** argv)
{
    return capture::run<capture::config, capture::md_subscriber>(argc, argv, "coinbase_md_capture");
}
