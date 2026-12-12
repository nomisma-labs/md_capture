// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#pragma once

#include "md_subscriber.h"

namespace capture
{
    inline strings deribit_requests(const strings& symbols, const strings& channels)
    {
        strings topics;
        for (const auto& symbol : symbols)
            for (const auto& channel : channels)
            {
                const auto wire = channel == "depth" ? "book" : channel == "trade" ? "trades" : "ticker";
                topics.push_back(std::format("{}.{}.100ms", wire, symbol));
            }
        const nlohmann::json request = {
            {"jsonrpc", "2.0"}, {"id", 1}, {"method", "public/subscribe"}, {"params", {{"channels", topics}}}};
        return {request.dump()};
    }

    inline std::string deribit_reply(std::string_view payload, const strings& requests)
    {
        if (payload.contains("\"id\"") || payload.contains("\"error\""))
        {
            const auto reply = nlohmann::json::parse(payload);
            if (reply.contains("error"))
                throw std::runtime_error(reply.at("error").dump());
            if (reply.value("id", 0) == 1)
            {
                const auto requested = nlohmann::json::parse(requests.at(0)).at("params").at("channels").get<strings>();
                if (!std::ranges::is_permutation(requested, reply.at("result").get<strings>()))
                    throw std::runtime_error("Exchange acknowledged an incomplete subscription");
            }
        }
        return {};
    }

    inline constexpr feed_protocol deribit_protocol{
        .max_pairs = 500, .requests = deribit_requests, .control_reply = deribit_reply, .control_ping = true};
} // namespace capture
