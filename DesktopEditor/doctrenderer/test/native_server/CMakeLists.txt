# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only
cmake_minimum_required(VERSION 3.10)

project(doctrenderer_native_server_test)

# test/native_server is 4 levels under the core root.
set(CORE_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../..")

include(${CORE_ROOT_DIR}/common.cmake)

if(NOT TARGET doctrenderer)
    add_subdirectory(${CORE_ROOT_DIR}/DesktopEditor/doctrenderer doctrenderer)
endif()

# Drives the native object of a docbuilder context through the public
# CDocBuilder API, so it runs the same library code as docbuilder.
add_core_gtest(
    NAME    doctrenderer_native_server_test
    SOURCES main.cpp
    LIBS    doctrenderer
    GTEST_MAIN
)

target_include_directories(doctrenderer_native_server_test PRIVATE
    ${CORE_ROOT_DIR}/DesktopEditor/doctrenderer
)

if(LINUX)
    target_link_options(doctrenderer_native_server_test PRIVATE
        "-Wl,-unresolved-symbols=ignore-in-shared-libs"
    )
    target_link_libraries(doctrenderer_native_server_test PRIVATE dl)
endif()
