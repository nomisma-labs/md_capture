# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

nom_app(okx_md_capture IMPORT_STD
    SOURCES main.cpp compiler_workarounds.h md_subscriber.h
    DEPS nom::app nom::asio_comm nom::core nom::services Boost::headers)

nom_jcfg_generate(okx_md_capture SOURCE okx_md_capture_jcfg.json BUILD_WITH_APP)
nom_jcfg_test(okx_md_capture spot)
nom_jcfg_test(okx_md_capture perp)
