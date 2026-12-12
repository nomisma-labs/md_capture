// SPDX-FileCopyrightText: 2026 Alexey Tkachenko
// SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

#include "../../common/deribit_protocol.h"

namespace capture
{
    const std::array<market_feed, 2> markets{{
        {"deribit_spot",
         "wss://www.deribit.com/ws/api/v2",
         deribit_protocol,
         [](std::string_view symbol) { return symbol.contains('_') && !symbol.contains('-'); }},
        {"deribit_perp",
         "wss://www.deribit.com/ws/api/v2",
         deribit_protocol,
         [](std::string_view symbol) { return symbol.ends_with("-PERPETUAL"); }},
    }};
} // namespace capture

int main(int argc, char** argv)
{
    return capture::run<capture::config, capture::md_subscriber>(argc, argv, "deribit_md_capture");
}
