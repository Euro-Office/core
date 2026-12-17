# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only
cmake_minimum_required(VERSION 3.10)

project(doctrenderer_server_file_access_test)

# test/server_file_access is 4 levels under the core root.
set(CORE_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../..")

include(${CORE_ROOT_DIR}/common.cmake)

# The rules are header-only and use the standard library alone, so the suite
# needs no doctrenderer and no V8.
add_core_gtest(
    NAME    doctrenderer_server_file_access_test
    SOURCES main.cpp
    GTEST_MAIN
)
