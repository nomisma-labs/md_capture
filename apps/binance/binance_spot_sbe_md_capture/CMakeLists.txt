# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

nom_app(binance_spot_sbe_md_capture IMPORT_STD
    SOURCES main.cpp md_subscriber.h md_subscriber_config.h
    DEPS nom::app nom::asio_comm nom::base_headers nom::core nom::md nom::md_capture Boost::headers)

nom_jcfg_generate(binance_spot_sbe_md_capture SOURCE binance_spot_sbe_md_capture_jcfg.json BUILD_WITH_APP)
nom_jcfg_test(binance_spot_sbe_md_capture spot)
