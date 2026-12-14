# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

# One subdirectory per Catch2 unit test suite (docs/kit/howto.md#a-unit-test-suite).

add_subdirectory(okx_lifecycle)

if(TARGET md_capture)
    add_subdirectory(bin_md_logger)
endif()
