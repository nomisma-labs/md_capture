# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

nom_lib(md_capture STATIC IMPORT_STD
    MODULES md_capture.cppm bin_md_logger.cppm bin_md_sink.cppm
    SOURCES bin_md_logger.cpp
    PUBLIC_DEPS nom::app nom::core nom::md
    PRIVATE_DEPS Boost::headers Threads::Threads)
