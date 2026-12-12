# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

find_package(ZLIB REQUIRED)

nom_app(htx_md_capture IMPORT_STD
    SOURCES main.cpp md_subscriber.h md_subscriber_config.h
    DEPS nom::app nom::asio_comm nom::base_headers nom::core nom::md Boost::headers ZLIB::ZLIB)

nom_jcfg_generate(htx_md_capture SOURCE htx_md_capture_jcfg.json BUILD_WITH_APP)
nom_jcfg_test(htx_md_capture spot)
nom_jcfg_test(htx_md_capture perp)
