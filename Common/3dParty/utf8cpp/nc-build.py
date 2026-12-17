#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only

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

# Header-only. We still run cmake --install so that the utf8cppConfig.cmake
# package files are present for find_package(utf8cpp), which provides the
# utf8cpp::utf8cpp target (include directory: <install>/include/utf8cpp).
nc.init_for_dep(
    depname = "utf8cpp",
    workdir = Path( sys.argv[1] ).resolve(),
    installdir = Path( sys.argv[2] ).resolve(),
    forceredo = len(sys.argv) > 3 and sys.argv[3] == "force-redo",
    version = "1"
)

utf8cpp_src = nc.work_dir / "utf8cpp"

def cmake_generator_args() -> list[str]:
    return [ "-G", "NMake Makefiles" ] if nc.is_windows() else []

def fetch_and_patch():
    nc.create_workdir()

    # v4.2.1
    nc.shallow_checkout( utf8cpp_src, "https://github.com/nemtrif/utfcpp.git", "3d1ff6dbf54e471c846dff55dda6c8ee10c0ee5c" )

    nc.create_work_dir_ok_marker()

    print( "Fetch & patch completed" )


def build_and_install():
    nc.create_install_dir()

    build_dir = nc.work_dir / "utf8cpp-build"

    nc.run_command(
        [
            "cmake", "-S", str(utf8cpp_src), "-B", str(build_dir),
            *cmake_generator_args(),
            "-DCMAKE_BUILD_TYPE=Release",
            f"-DCMAKE_INSTALL_PREFIX={nc.install_dir}",
            "-DUTF8CPP_ENABLE_TESTS=OFF",
            "-DUTF8CPP_ENABLE_BENCHMARKS=OFF",
        ],
        "Configure utf8cpp",
    )

    nc.run_command(
        [ "cmake", "--install", str(build_dir) ],
        "Install utf8cpp",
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
