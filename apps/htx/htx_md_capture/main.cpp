// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include <zlib.h>

#include "../../common/md_subscriber.h"

namespace capture
{
    namespace
    {
        strings subscription_requests(const strings& symbols, const strings& channels)
        {
            strings requests;
            for (const auto& symbol : symbols)
                for (const auto& channel : channels)
                {
                    const auto wire = channel == "ticker" ? "bbo" : channel == "trade" ? "trade.detail" : "depth.step0";
                    const nlohmann::json request = {{"sub", std::format("market.{}.{}", symbol, wire)},
                                                    {"id", std::to_string(requests.size() + 1)}};
                    requests.push_back(request.dump());
                }
            return requests;
        }

        std::string decode_gzip(std::string_view payload)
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

        std::string control_reply(std::string_view payload, const strings&)
        {
            if (payload.contains("\"ping\"") || payload.contains("\"status\""))
            {
                const auto message = nlohmann::json::parse(payload);
                if (message.value("status", "") == "error")
                    throw std::runtime_error(message.dump());
                if (message.contains("ping"))
                    return nlohmann::json{{"pong", message.at("ping")}}.dump();
            }
            return {};
        }

        constexpr feed_protocol protocol{.max_pairs = 100,
                                         .requests = subscription_requests,
                                         .control_reply = control_reply,
                                         .request_interval = std::chrono::milliseconds(200),
                                         .decode = decode_gzip};
    } // namespace

    const std::array<market_feed, 2> markets{{
        {"htx_spot",
         "wss://api.huobi.pro/ws",
         protocol,
         [](std::string_view symbol) { return !symbol.contains('-'); },
         true},
        {"htx_perp",
         "wss://api.hbdm.com/linear-swap-ws",
         protocol,
         [](std::string_view symbol) { return symbol.contains('-'); }},
    }};
} // namespace capture

int main(int argc, char** argv)
{
    return capture::run<capture::config, capture::md_subscriber>(argc, argv, "htx_md_capture");
}
