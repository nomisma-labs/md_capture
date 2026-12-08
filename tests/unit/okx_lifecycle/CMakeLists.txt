# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

nom_c2test(okx_lifecycle IMPORT_STD SOURCES okx_lifecycle_test.cxx
    DEPS nom::app nom::asio_comm nom::core nom::services Boost::headers)
