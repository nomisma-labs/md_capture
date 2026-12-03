# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0
#
# One subdirectory per library (docs/kit/howto.md#a-library).

add_subdirectory(services)

nom_install_package(TARGETS services
    DEPENDENCIES "asio_comm 0.10.3" "nom_core 0.7.2" Boost Threads)
