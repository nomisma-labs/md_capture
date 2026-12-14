# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

nom_c2test(bin_md_logger IMPORT_STD SOURCES bin_md_logger_test.cxx
    DEPS nom::md_capture nom::md nom::core PROPERTIES TIMEOUT 30)
