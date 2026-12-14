# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

nom_app(hyperliquid_md_capture IMPORT_STD
    SOURCES main.cpp md_subscriber.h md_subscriber_config.h
    DEPS nom::app nom::asio_comm nom::base_headers nom::core nom::md Boost::headers)

nom_jcfg_generate(hyperliquid_md_capture SOURCE hyperliquid_md_capture_jcfg.json BUILD_WITH_APP)
nom_jcfg_test(hyperliquid_md_capture spot)
nom_jcfg_test(hyperliquid_md_capture perp)
