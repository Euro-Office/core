# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only

cmake_minimum_required(VERSION 3.10)

project(doctrenderer_x2t_params_test)

# test/x2t_params is 4 levels under the core root.
set(CORE_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../..")

include(${CORE_ROOT_DIR}/common.cmake)

# x2t_params.h is header only and needs XmlUtils from kernel, not V8.
if(NOT TARGET kernel)
    add_subdirectory(${CORE_ROOT_DIR}/Common kernel)
endif()

add_core_gtest(
    NAME    doctrenderer_x2t_params_test
    SOURCES main.cpp
    LIBS    kernel
    GTEST_MAIN
)
