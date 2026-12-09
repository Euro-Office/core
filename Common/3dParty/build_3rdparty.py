#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
# SPDX-FileCopyrightText: Euro-Office contributors


# import os
import os
import sys
import subprocess
import shutil
from pathlib import Path

import build_3rdparty_common as nc

sys.stdout.reconfigure(encoding='utf-8', line_buffering=True)
sys.stderr.reconfigure(encoding='utf-8', line_buffering=True)

subfolders = [
    'apple',
    'boost',
    'brotli',
    'cef',
    'cryptopp',
    'djvulibre',
    'freetype',
    'harfbuzz',
    'html',
    'hunspell',
    'hyphen',
    'icu-wasm',
    'icu',
    'jbig2enc',
    'leptonica-wasm',
    'leptonica',
    'libaom',
    'libde265',
    'libheif',
    'libjpeg-turbo-wasm',
    'libjpeg-turbo',
    'libpng-wasm',
    'libpng',
    'libtiff-wasm',
    'libtiff',
    'libwebp-wasm',
    'libwebp',
    'libxml2-wasm',
    'libxml2',
    'md',
    'nlohmann_json',
    'openjpeg',
    'openssl-hash',
    'openssl',
    'qt',
    'sioxx',
    'sparkle',
    'v8',
    'winsparkle',
    'zlib-ng-wasm',
    'zlib-ng',
]

known_targets = [ 'android-arm64', 'android-x64', 'wasm' ]

force_redo_subfolders = []
only_subfolders = []
except_subfolders = []

script_path = Path(sys.argv[0]).resolve()
script_dir = script_path.parent

def print_help():
    print(
        f"""
Usage: { script_path.name } [options] work_dir_abs install_dir_abs
    work_dir_abs    : Absolute path to the work directory (repos will be checked out and built here).
    install_dir_abs : Absolute path to the install directory (artifacts will be installed here).

    Options:
        --list        : Prints a list of known subfolders.
        --force-redo= : A list of subdirectories to re-do even if they are already done.
                        Their transitive dependencies are also re-done.
        --only=       : Build only the specified comma-separated subfolders (skip all others).
                        Their transitive dependencies are automatically included.
        --except=     : Build everything except the specified comma-separated subfolders.
                        Note: --only= and --except= are mutually exclusive.
                        Error if a remaining subfolder depends on an excepted one.
        --target=     : Cross-compile for another platform: { ', '.join( known_targets ) }.
                        Android needs ANDROID_NDK_ROOT. wasm only names the remote-cache
                        folder (the *-wasm deps always build with Emscripten).
                        Default: build for the host.
        --help | -h   : Prints this help.

    Examples:
        { script_path.name } $PWD/work $PWD/install
        Build and install everything to these directories.

        { script_path.name } --force-redo=v8,icu $PWD/work $PWD/install
        Build and install everything to these directories but delete and re-do v8 and icu
        and their transitive dependencies.

        { script_path.name } --only=jbig2enc $PWD/work $PWD/install
        Build and install only jbig2enc (and its transitive dependencies like leptonica).

        { script_path.name } --except=v8,icu $PWD/work $PWD/install
        Build and install everything except v8 and icu.

        { script_path.name } --target=android-arm64 --only=boost,icu $PWD/work $PWD/install
        Cross-compile boost and icu for Android arm64.
        """
    )

argc = len( sys.argv )

if ( argc < 2 ):
    print_help()
    sys.exit( 0 )

last_consumed_arg_idx = 0
for i in range( 1, argc ):
    if sys.argv[ i ].startswith( "--force-redo=" ):
        force_redo_subfolders = ( sys.argv[ i ][ len( "--force-redo=" ): ] ).split( ',' )
        for fr_subfolder in force_redo_subfolders:
            if fr_subfolder not in subfolders:
                print( f"Unkown subfolder: { fr_subfolder }" )
                print_help()
                sys.exit( 1 )

    elif sys.argv[ i ].startswith( "--only=" ):
        only_subfolders = ( sys.argv[ i ][ len( "--only=" ): ] ).split( ',' )
        for only_subfolder in only_subfolders:
            if only_subfolder not in subfolders:
                print( f"Unknown subfolder: { only_subfolder }" )
                print_help()
                sys.exit( 1 )

    elif sys.argv[ i ].startswith( "--except=" ):
        except_subfolders = ( sys.argv[ i ][ len( "--except=" ): ] ).split( ',' )
        for ex_subfolder in except_subfolders:
            if ex_subfolder not in subfolders:
                print( f"Unknown subfolder: { ex_subfolder }" )
                print_help()
                sys.exit( 1 )

    elif sys.argv[ i ].startswith( "--target=" ):
        target = sys.argv[ i ][ len( "--target=" ): ]
        if target not in known_targets:
            print( f"Unknown target: { target }" )
            print_help()
            sys.exit( 1 )
        # Read by build_3rdparty_common in every dep script
        os.environ[ "EO_3RDPARTY_TARGET" ] = target

    elif sys.argv[ i ] == "--list":
        for subfolder in subfolders:
            print( subfolder )
        sys.exit( 0 )

    elif sys.argv[ i ] in [ "--help", "-h" ]:
        print_help()
        sys.exit( 0 )

    elif sys.argv[ i ].startswith( "-" ):
        print( f"Unkown option { sys.argv[ i ] }" )
        sys.exit( 1 )

    else:
        break

    last_consumed_arg_idx = i

if last_consumed_arg_idx >= argc - 2:
    print( "Needs at least 2 arguments: work_dir_abs install_dir_abs" )
    print_help()
    sys.exit( 1 )



work_dir = Path( sys.argv[ argc - 2 ] ).resolve()
install_dir = Path( sys.argv[ argc - 1 ] ).resolve()

if sys.platform == "win32" and shutil.which( "nmake" ) is None:
    raise RuntimeError(
        "MSVC environment is not set up: 'nmake' not found in PATH.\n"
        "Run 'vcvars64.bat' or use 'x64 Native Tools Command Prompt'."
    )



if only_subfolders and except_subfolders:
    print( "Error: --only= and --except= are mutually exclusive." )
    sys.exit( 1 )

# --- Dependency discovery ---
# Ask each known subfolder script for its declared deps (target-aware: EO_3RDPARTY_TARGET
# is already set in the environment if --target= was given).
deps_map : dict[ str, list[str] ] = {}
for sf in subfolders:
    sub_script = script_dir / sf / "nc-build.py"
    if not sub_script.exists():
        deps_map[ sf ] = []
        continue
    result = subprocess.run(
        [ sys.executable, str( sub_script ),
          str( work_dir / sf ), str( install_dir / sf ), "--query-deps" ],
        capture_output=True, text=True,
    )
    if result.returncode != 0:
        print( f"Error: could not query the dependencies of '{sf}':\n{ result.stderr.strip() }" )
        sys.exit( 1 )
    declared = [ line.strip() for line in result.stdout.splitlines() if line.strip() ]
    for dep in declared:
        if dep not in subfolders:
            print( f"Error: '{sf}' declares dependency '{dep}' which is not a known subfolder." )
            sys.exit( 1 )
    deps_map[ sf ] = declared

# --- Determine the requested build set and topological order ---
# DFS-based topo sort: deps are visited before the node itself.
# For --only=:   transitive deps are automatically pulled in.
# For --except=: error if a required dep was excluded.
except_set = set( except_subfolders )
if only_subfolders:
    requested = only_subfolders
elif except_subfolders:
    requested = [ s for s in subfolders if s not in except_set ]
else:
    requested = list( subfolders )

ordered_subfolders : list[ str ] = []
visited  : set[ str ] = set()
visiting : set[ str ] = set()  # nodes on the current DFS path, for cycle detection

def visit( sf: str ) -> None:
    if sf in visited:
        return
    if sf in visiting:
        print( f"Error: circular dependency detected involving '{sf}'" )
        sys.exit( 1 )
    visiting.add( sf )
    for dep in deps_map.get( sf, [] ):
        if dep in except_set:
            print( f"Error: '{sf}' requires '{dep}', but '{dep}' is excluded via --except=" )
            sys.exit( 1 )
        visit( dep )
    visiting.discard( sf )
    visited.add( sf )
    ordered_subfolders.append( sf )

for sf in requested:
    visit( sf )

# --- Expand --force-redo to include transitive deps ---
if force_redo_subfolders:
    force_redo_set = set( force_redo_subfolders )
    stack = list( force_redo_subfolders )
    while stack:
        sf = stack.pop()
        for dep in deps_map.get( sf, [] ):
            if dep not in force_redo_set:
                force_redo_set.add( dep )
                stack.append( dep )
    force_redo_subfolders = list( force_redo_set )

# --- Build ---
total_time = nc.MeasurementObj( "Total" )

for subfolder in ordered_subfolders:
    force_redo = subfolder in force_redo_subfolders
    print(  "---------------------------------------------------------------------------" )
    print( f"Working on {subfolder}{ ' (redo forced)' if force_redo else '' }..." )
    sub_script = Path( script_dir / subfolder / "nc-build.py" )
    if sub_script.exists():
        try:
            time_meas = nc.MeasurementObj( subfolder )

            cmd = [ sys.executable, "-u", sub_script, work_dir / subfolder, install_dir / subfolder ]
            if force_redo:
                cmd.append( "--force-redo" )
            subprocess.run(
                cmd,
                check=True,
                text=True,
                stdout=None,
                stderr=None,
            )

        except subprocess.CalledProcessError as e:
            print( f"  ❌ {subfolder} failed with code {e.returncode}" )
            print( f"  { time_meas.elapsed_string() }" )
            time_meas.report()
            sys.exit(e.returncode)

        print( f"  ✅ {subfolder} ready" )
        print( f"  { time_meas.elapsed_string() }" )

    else:
        print( f"❌ { subfolder } build script cannot be found ({ sub_script })" )

print( "" )
print( "🎉 Success! 🎉" )
total_time.report()
