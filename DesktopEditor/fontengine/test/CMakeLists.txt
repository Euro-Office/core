# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only

cmake_minimum_required(VERSION 3.10)

project(FontEngineTest)

# This directory is three levels below the repo root (DesktopEditor/fontengine/test).
set(CORE_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../..")

include(${CORE_ROOT_DIR}/common.cmake)

# Only the thumbnail alpha encoding test: header-only, no core libraries.
add_core_gtest(
    NAME    fontengine_test
    SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/thumbnail_alpha_test.cpp
    GTEST_MAIN
)
