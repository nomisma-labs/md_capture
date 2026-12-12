# SPDX-FileCopyrightText: 2026 Alexey Tkachenko
# SPDX-License-Identifier: LicenseRef-Sustainable-Use-1.0

if(nom_build_tests AND nom_build_apps)
    find_package(Python 3.10 REQUIRED COMPONENTS Interpreter)
    find_program(openssl_executable openssl REQUIRED)
    add_test(NAME ${PROJECT_NAME}_okx_capture
        COMMAND ${Python_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/okx_capture_test.py
            --client $<TARGET_FILE:okx_md_capture> --openssl ${openssl_executable}
            --reader ${PROJECT_SOURCE_DIR}/tools/md_capture/read_capture.py)
    set_tests_properties(${PROJECT_NAME}_okx_capture PROPERTIES LABELS integration TIMEOUT 60)
    add_test(NAME ${PROJECT_NAME}_okx_symbol_splitter
        COMMAND ${Python_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/okx_symbol_splitter_test.py)
    set_tests_properties(${PROJECT_NAME}_okx_symbol_splitter PROPERTIES LABELS integration)

    foreach(venue IN ITEMS coinbase crypto_com deribit htx)
        add_test(NAME ${PROJECT_NAME}_${venue}_capture
            COMMAND ${Python_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/exchange_capture_test.py
                --venue ${venue} --client $<TARGET_FILE:${venue}_md_capture>
                --configs ${PROJECT_BINARY_DIR}/genconfig --openssl ${openssl_executable})
        set_tests_properties(${PROJECT_NAME}_${venue}_capture PROPERTIES LABELS integration TIMEOUT 60)
    endforeach()
    add_test(NAME ${PROJECT_NAME}_instrument_catalogs
        COMMAND ${Python_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/instrument_catalog_test.py)
    set_tests_properties(${PROJECT_NAME}_instrument_catalogs PROPERTIES LABELS integration)
endif()
