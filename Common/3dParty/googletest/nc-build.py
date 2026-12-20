#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only

# GoogleTest for the C++ unit tests (add_core_gtest() in common.cmake), as
# static libraries with a CMake package in lib/cmake/GTest.

import sys
import os
import shutil
from pathlib import Path

script_path = Path(sys.argv[0]).resolve()
script_dir = script_path.parent

third_party_root = ( script_dir / ".." ).resolve()
if str( third_party_root ) not in sys.path:
    sys.path.insert( 0, str( third_party_root ) )
import build_3rdparty_common as nc

nc.init_for_dep(
    depname = "googletest",
    workdir = Path( sys.argv[1] ).resolve(),
    installdir = Path( sys.argv[2] ).resolve(),
    forceredo = len(sys.argv) > 3 and sys.argv[3] == "force-redo",
    version = "1"
)

def cmake_generator_args() -> list[str]:
    return [ "-G", "NMake Makefiles" ] if nc.is_windows() else []

def cmake_build_args( cpu_count : int ) -> list[str]:
    return [] if nc.is_windows() else [ f"--parallel={cpu_count}" ]

def fetch_and_patch():
    nc.create_workdir()

    # Version: 1.17.0
    nc.shallow_checkout( nc.work_dir, "https://github.com/google/googletest.git", "52eb8108c5bdec04579160ae17225d66034bd723" )

    nc.create_work_dir_ok_marker()

    print( "Fetch & patch completed" )


def build_and_install():
    nc.create_install_dir()

    cpu_count = os.cpu_count() or 1

    googletest_build_dir = nc.work_dir / "googletest-build"

    nc.run_command(
        [
            "cmake", "-S", str(nc.work_dir), "-B", str(googletest_build_dir),
            *cmake_generator_args(),
            "-DCMAKE_BUILD_TYPE=Release",
            f"-DCMAKE_INSTALL_PREFIX={nc.install_dir}",
            "-DCMAKE_INSTALL_LIBDIR=lib",
            "-DBUILD_SHARED_LIBS=OFF",
            "-DBUILD_GMOCK=ON",
            "-DINSTALL_GTEST=ON",
            "-DCMAKE_POSITION_INDEPENDENT_CODE=ON",
            # The DLL runtime (/MD), like the tests that link it (see
            # CMAKE_MSVC_RUNTIME_LIBRARY in common.cmake)
            *( [ "-Dgtest_force_shared_crt=ON" ] if nc.is_windows() else [] ),
        ],
        "Configure googletest",
    )

    nc.run_command(
        [ "cmake", "--build", str(googletest_build_dir), *cmake_build_args( cpu_count ) ],
        "Build googletest",
    )

    nc.run_command(
        [ "cmake", "--install", str(googletest_build_dir) ],
        "Install googletest",
    )

    nc.create_install_dir_ok_marker()

    print( "Build and install completed" )


def build_all():
    if not nc.work_dir_looks_ok():
        fetch_and_patch()

    if not nc.install_dir_looks_ok():
        if nc.is_windows() and shutil.which("nmake") is None:
            raise RuntimeError(
                "MSVC environment is not set up: 'nmake' not found in PATH.\n"
                "Run 'vcvars64.bat' (or vcvarsarm64.bat) or use a Native Tools Command Prompt."
            )
        build_and_install()

nc.ensure_dep( build_all )
