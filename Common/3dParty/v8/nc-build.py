#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
# SPDX-FileCopyrightText: Euro-Office contributors


import sys
import shutil
import os
import re
import subprocess
from pathlib import Path

script_path = Path(sys.argv[0]).resolve()
script_dir = script_path.parent

third_party_root = ( script_dir / ".." ).resolve()
if str( third_party_root ) not in sys.path:
    sys.path.insert( 0, str( third_party_root ) )
import build_3rdparty_common as nc

# The V8 release Node.js ships in its current LTS line. Node builds V8 the way
# we need it (system C++ standard library, no sandbox, not part of Chromium),
# so its version is the one with the best track record for such builds.
V8_VERSION = "14.6.202.34"

# depot_tools moves fast and occasionally breaks older V8 checkouts, so it is
# pinned. 2026-10-30, verified with V8_VERSION above. Bump together with it.
DEPOT_TOOLS_REVISION = "a20039648c0de69d8156906b18052bd47e9bf230"

# Bump to rebuild the same V8 version, e.g. after a build environment change
V8_BUILD = "2"

nc.init_for_dep(
    depname = "V8",
    workdir = Path( sys.argv[1] ).resolve(),
    installdir = Path( sys.argv[2] ).resolve(),
    forceredo = len(sys.argv) > 3 and sys.argv[3] == "force-redo",
    version = f"{ V8_VERSION }-{ V8_BUILD }"
)

depot_tools_path = nc.work_dir / "depot_tools"
v8_root_path = nc.work_dir / "v8"
v8_src_path = v8_root_path / "v8"

# Small helper dirs generated into the work dir (see the functions using them)
python_shim_path = nc.work_dir / "python-shim"
clang_shim_path = nc.work_dir / "clang-base"

def check_prequisites():
    tools_needed = [ "git" ]
    if nc.is_linux() or nc.is_apple_silicon():
        tools_needed.append( "clang" )
    for tool in tools_needed:
        if shutil.which( tool ) is None:
            nc.abort_op( f"Tool not found: {tool}" )

    # depot_tools (gclient) needs Python >= 3.11
    if sys.version_info < ( 3, 11 ):
        nc.abort_op( f"Python >= 3.11 required to build V8, running { sys.version.split()[0] }" )

def ensure_python_shim():
    # depot_tools and V8's build scripts call a bare "python3". On Rocky 9
    # that's the system 3.9, which current depot_tools rejects, so put the
    # interpreter running this script first on PATH under that name.
    nc.ensure_directory_exists( python_shim_path )
    if nc.is_windows():
        # gclient.bat runs vpython3, which with VPYTHON_BYPASS runs the first
        # python3 on PATH; depot_tools' own python3.bat comes from the
        # bootstrap DEPOT_TOOLS_UPDATE=0 turns off. That first python3 may be
        # one gsutil refuses (it wants 3.9 to 3.13), as a uv-installed 3.14 is.
        for name in ( "python3", "python" ):
            ( python_shim_path / f"{ name }.bat" ).write_text( f'@"{ sys.executable }" %*\r\n' )
        return
    for name in ( "python3", "python" ):
        link = python_shim_path / name
        link.unlink( missing_ok = True )
        link.symlink_to( sys.executable )

def ensure_windows_git_shim():
    # depot_tools on Windows normally bootstraps its own bundled git the first
    # time gclient runs. DEPOT_TOOLS_UPDATE=0 (set in depot_env() for
    # reproducibility) suppresses that bootstrap, but gclient's git_cache
    # invokes "git.bat" and only catches CalledProcessError - the missing shim
    # crashes the sync with an unhandled FileNotFoundError. Point the shim at
    # the system git this script already depends on. depot_tools gitignores
    # /git.bat, so `git clean -fd` leaves it alone.
    if not nc.is_windows():
        return
    shim = depot_tools_path / "git.bat"
    if shim.exists():
        return
    git_exe = shutil.which("git")
    if git_exe is None:
        nc.abort_op("Tool not found: git")
    shim.write_text("@echo off\r\n\"" + git_exe + "\" %*\r\n")

def depot_env() -> dict:
    env = os.environ.copy()
    path = [ str( python_shim_path ), str( depot_tools_path ) ]
    env[ "PATH" ] = os.pathsep.join( path + [ env[ "PATH" ] ] )
    env[ "GCLIENT_SUPPRESS_GIT_VERSION_WARNING" ] = "1"
    env[ "DEPOT_TOOLS_WIN_TOOLCHAIN" ] = "0"
    # Keep depot_tools from self-updating to HEAD, which would undo the pin
    env[ "DEPOT_TOOLS_UPDATE" ] = "0"
    env[ "VPYTHON_BYPASS" ] = "manually managed python not supported by chrome operations"
    # CIPD's parallel package installs failed on GitHub's arm64 runners with
    # files vanishing from its temp dir
    env[ "CIPD_MAX_THREADS" ] = "1"
    return env

def ensure_android_cpu_features():
    # V8 uses cpu_features on Android. DEPS fetches it only for checkouts with
    # target_os = ["android"], which also pulls Chromium's Android SDK and NDK
    # (several GB we don't use), so fetch just this one at the pinned revision.
    target = v8_src_path / "third_party" / "cpu_features" / "src"
    if ( target / "ndk_compat" ).is_dir():
        return
    deps = ( v8_src_path / "DEPS" ).read_text()
    match = re.search(
        r"'third_party/cpu_features/src':\s*\{\s*'url':\s*Var\('chromium_url'\)\s*\+\s*'([^']+)'\s*\+\s*'@'\s*\+\s*'([0-9a-f]+)'",
        deps )
    if match is None:
        nc.abort_op( "Could not find third_party/cpu_features/src in V8's DEPS" )
    nc.shallow_checkout( target, "https://chromium.googlesource.com" + match.group( 1 ), match.group( 2 ) )

def disable_android_test_runner():
    # The Android test runner pulls in Chromium's //build/android and catapult,
    # which are only checked out for Chromium itself. Not needed for v8_monolith.
    tools_gn_path = v8_src_path / "tools" / "BUILD.gn"
    text = tools_gn_path.read_text()
    test_runner_dep = 'data_deps = [ "//build/android:test_runner_py" ]'
    if test_runner_dep not in text:
        return
    tools_gn_path.write_text( text.replace( test_runner_dep, "" ) )

def disable_crel():
    # On Linux with lld, Chromium's build assembles everything with ELF CREL
    # (compact relocations). libv8_monolith.a is linked into doctrenderer by
    # the system GNU ld, which can't read CREL (binutils 2.35 on Rocky 9), and
    # the NDK's clang doesn't support it for the Android build's host tools,
    # so turn it off. There's no gn arg for it, and use_lld=false isn't an
    # option: the host tools' thin archives have no index GNU ld could use.
    compiler_gn_path = v8_src_path / "build" / "config" / "compiler" / "BUILD.gn"
    text = compiler_gn_path.read_text()
    crel_flags = 'cflags += [ "-Wa,--crel,--allow-experimental-crel" ]'
    marker = "# CREL disabled by core/Common/3dParty/v8/nc-build.py"
    if marker in text:
        return
    if crel_flags not in text:
        nc.abort_op( f"Could not find the CREL flags in { compiler_gn_path }. Did the V8 build config change?" )
    compiler_gn_path.write_text( text.replace( crel_flags, marker ) )

def patch_callable_run_type():
    # V8 extracts a functor's signature from &Functor::operator(), expecting a
    # member of Functor itself. MSVC's std::function inherits its operator()
    # from a base class, so that doesn't match and src/objects/backing-store.cc
    # fails to compile. Chromium never sees this as it always builds with its
    # own libc++; match a member of any class instead.
    bind_internal_path = v8_src_path / "src" / "base" / "functional" / "bind-internal.h"
    text = bind_internal_path.read_text()
    original = """  template <typename Callable, typename R, typename... Args>          \\
  struct ExtractCallableRunTypeImpl<Callable,                         \\
                                    R (Callable::*)(Args...) quals> { \\"""
    patched = """  template <typename Callable, typename C, typename R, typename... Args> \\
  struct ExtractCallableRunTypeImpl<Callable,                         \\
                                    R (C::*)(Args...) quals> {        \\"""
    if patched in text:
        return
    if original not in text:
        nc.abort_op( f"Could not find ExtractCallableRunTypeImpl in { bind_internal_path }. Did V8 change?" )
    bind_internal_path.write_text( text.replace( original, patched ) )

def patch_windows_toolchain():
    # V8's build knows Visual Studio up to 2022, but on arm64 it uses Visual
    # Studio 2026 with the v143 toolset (14.44) of Visual Studio 2022:
    # - gn gen copies the VS 2022 runtime DLLs into the output dir, from the
    #   newest redist, which is VS 2026's and has only its own. v8_monolith
    #   doesn't need them, and the host tools that run during the build find
    #   the installed runtime.
    # - vcvarsall.bat loads its default toolset; take the one core builds
    #   with (VCToolsVersion, from scripts/msvc-env.ps1), or the library may
    #   need a newer STL than its consumers link.
    marker = "# patched by core/Common/3dParty/v8/nc-build.py"

    win_gn_path = v8_src_path / "build" / "toolchain" / "win" / "BUILD.gn"
    text = win_gn_path.read_text()
    copy_dlls = "if (current_toolchain == default_toolchain) {"
    if marker not in text:
        if copy_dlls not in text:
            nc.abort_op( f"Could not find the runtime DLL copy in { win_gn_path }. Did the V8 build config change?" )
        win_gn_path.write_text( text.replace( copy_dlls, f"if (false) {{  { marker }", 1 ) )

    setup_path = v8_src_path / "build" / "toolchain" / "win" / "setup_toolchain.py"
    text = setup_path.read_text()
    sdk_arg = "    args.append(SDK_VERSION)\n"
    if marker not in text:
        if sdk_arg not in text:
            nc.abort_op( f"Could not find the vcvarsall.bat arguments in { setup_path }. Did the V8 build config change?" )
        setup_path.write_text( text.replace( sdk_arg, sdk_arg +
            f"    { marker }\n"
            "    if os.environ.get('VCToolsVersion'):\n"
            "      args.append('-vcvars_ver=' + os.environ['VCToolsVersion'])\n", 1 ) )

def get_cpu() -> str:
    # The arch we are *building for*; detection (incl. the Windows MSVC target
    # arch and the amd64_arm64 cross prompt) lives in build_3rdparty_common.
    arch = nc.target_arch()
    if arch not in ( "x64", "arm64" ):
        nc.abort_op( f"Unsupported architecture for V8: {arch!r}" )
    return arch

def _find_clang_bin_dir() -> Path:
    # Search PATH for the first real clang++ installation, skipping wrappers
    # like ccache (/usr/lib64/ccache/clang++ resolves to /usr/bin/ccache).
    # Returns the directory the binary really is in: gn uses the LLVM tools
    # next to it (ld.lld, llvm-ar, ...), and on Ubuntu only
    # /usr/lib/llvm-<major>/bin has them unversioned.
    for dir_str in os.environ.get( "PATH", "" ).split( os.pathsep ):
        candidate = Path( dir_str ) / "clang++"
        if not candidate.exists():
            continue
        real = candidate.resolve()
        if "clang" in real.name.lower():
            return real.parent
    nc.abort_op( "No real clang++ installation found in PATH (checked for non-wrapper binary)" )

def _clang_major_version( clang : Path ) -> str:
    version = nc.capture_process_output( [ str( clang ), "-dumpversion" ] ).strip()
    if not re.fullmatch( r"\d+(\.\d+)*", version ):
        nc.abort_op( f"Could not read clang version from { clang }: { version!r}" )
    return version.split( "." )[ 0 ]

def _unfold_symlinked_dirs( base : Path, path : Path ):
    # Turns every symlinked directory from base down to path into a real
    # directory of symlinks to its entries, so files can be added or replaced
    # there without touching the clang installation.
    current = base
    for part in path.relative_to( base ).parts:
        current = current / part
        if current.is_symlink() and current.is_dir():
            real = current.resolve()
            current.unlink()
            current.mkdir()
            for entry in real.iterdir():
                ( current / entry.name ).symlink_to( entry, target_is_directory = entry.is_dir() )

def _make_clang_base( bin_dir : Path, builtins : dict[ str, Path | None ], replace : dict[ str, Path ] = {},
                      link_tools : bool = False ) -> tuple[ Path, str ]:
    # Chromium's build expects Chromium's own clang layout: it links the
    # builtins library from <clang_base_path>/lib/clang/<major>/lib/<triple>/,
    # with Chromium's spelling of the triple. Distro and NDK clangs keep it
    # elsewhere (Rocky: x86_64-redhat-linux-gnu/, apt.llvm.org:
    # linux/libclang_rt.builtins-x86_64.a). So hand gn a base dir whose bin/ is
    # the real one and whose lib/clang/<major>/ mirrors the clang's resource dir
    # (its headers are found through it: the build passes
    # -no-canonical-prefixes), with the builtins added where gn wants them.
    # builtins maps "<triple dir>/<file name>" to the library, or to None for
    # an empty archive. link_tools makes bin/ a directory of links to the
    # tools instead of a link to the directory, so clang doesn't find an
    # ../include/c++ of its own installation (Homebrew's libc++).
    clang = bin_dir / "clang"
    major = _clang_major_version( clang )
    resource_dir = Path( nc.capture_process_output( [ str( clang ), "-print-resource-dir" ] ).strip() )

    if clang_shim_path.exists():
        shutil.rmtree( clang_shim_path )
    shim_resource_dir = clang_shim_path / "lib" / "clang" / major
    nc.ensure_directory_exists( shim_resource_dir / "lib" )
    if link_tools:
        nc.ensure_directory_exists( clang_shim_path / "bin" )
        for tool in bin_dir.iterdir():
            ( clang_shim_path / "bin" / tool.name ).symlink_to( tool )
    else:
        ( clang_shim_path / "bin" ).symlink_to( bin_dir, target_is_directory = True )
    for entry in resource_dir.iterdir():
        if entry.name != "lib":
            ( shim_resource_dir / entry.name ).symlink_to( entry, target_is_directory = entry.is_dir() )
    if ( resource_dir / "lib" ).is_dir():
        for entry in ( resource_dir / "lib" ).iterdir():
            ( shim_resource_dir / "lib" / entry.name ).symlink_to( entry, target_is_directory = entry.is_dir() )

    for relative, library in builtins.items():
        target = shim_resource_dir / "lib" / relative
        if target.exists():
            continue  # this clang already has it where gn looks
        nc.ensure_directory_exists( target.parent )
        if library is None:
            target.write_bytes( b"!<arch>\n" )
        else:
            target.symlink_to( library )

    # replace maps "<path below lib/>" to the file to use instead of clang's
    for relative, library in replace.items():
        target = shim_resource_dir / "lib" / relative
        _unfold_symlinked_dirs( shim_resource_dir / "lib", target.parent )
        nc.ensure_directory_exists( target.parent )
        target.unlink( missing_ok = True )
        target.symlink_to( library )

    return clang_shim_path, major

def prepare_clang_base() -> tuple[ Path, str ]:
    # Linux and macOS: the clang on PATH, with its own builtins
    if nc.is_apple_silicon():
        bin_dir = _find_mac_llvm_bin_dir()
        wanted = "darwin/libclang_rt.osx.a"
    else:
        bin_dir = _find_clang_bin_dir()
        triple_dir = { "x64": "x86_64-unknown-linux-gnu", "arm64": "aarch64-unknown-linux-gnu" }[ get_cpu() ]
        wanted = f"{ triple_dir }/libclang_rt.builtins.a"

    clang = str( bin_dir / "clang" )
    if nc.is_apple_silicon():
        # in the resource dir, where gn looks too
        resource_dir = Path( nc.capture_process_output( [ clang, "-print-resource-dir" ] ).strip() )
        builtins = resource_dir / "lib" / wanted
    else:
        builtins = Path( nc.capture_process_output( [ clang, "-print-libgcc-file-name", "--rtlib=compiler-rt" ] ).strip() )
    if not builtins.is_file():
        nc.abort_op( f"clang builtins { builtins } not found. Is compiler-rt installed?" )

    if nc.is_apple_silicon():
        # On macOS against the SDK's libc++, like core, not Homebrew's
        return _make_clang_base( bin_dir, { wanted: builtins }, link_tools = True )

    # On Linux against the libstdc++ of the GCC that builds core (the g++ on
    # PATH, gcc-toolset-13 on Rocky 8). Clang finds a GCC by itself only in
    # the default places (/usr/lib/gcc), and the distro config files that
    # name another one (/etc/clang/<triple>-clang++.cfg on Rocky) don't apply:
    # V8 passes --target with Chromium's triple. Clang also reads
    # <triple>-<driver>.cfg from its own bin/, so put one there.
    clang_base, major = _make_clang_base( bin_dir, { wanted: builtins }, link_tools = True )
    gcc_install_dir = Path( nc.capture_process_output( [ "g++", "-print-libgcc-file-name" ] ).strip() ).parent
    if not ( gcc_install_dir / "crtbegin.o" ).is_file():
        nc.abort_op( f"g++ reports { gcc_install_dir } as its installation, which has no crtbegin.o" )
    for driver in ( "clang", "clang++" ):
        ( clang_base / "bin" / f"{ triple_dir }-{ driver }.cfg" ).write_text( f"--gcc-install-dir={ gcc_install_dir }\n" )
    return clang_base, major

def _homebrew_prefix( formula : str ) -> Path | None:
    for prefix in ( "/opt/homebrew/opt", "/usr/local/opt" ):
        if Path( prefix, formula ).is_dir():
            return Path( prefix, formula )
    return None

def _find_mac_llvm_bin_dir() -> Path:
    # Xcode's clang lacks llvm-ar and lld, which Chromium's build uses on
    # macOS, so build V8 with Homebrew's LLVM (or LLVM_DIR) against Xcode's
    # SDK and libc++. lld is a separate formula; see mac_lld_bin_dir().
    llvm_dir = Path( os.environ[ "LLVM_DIR" ] ) if os.environ.get( "LLVM_DIR" ) else _homebrew_prefix( "llvm" )
    if llvm_dir is None or not ( llvm_dir / "bin" / "llvm-ar" ).exists():
        nc.abort_op( "V8 on macOS needs a full LLVM: brew install llvm lld (or set LLVM_DIR)" )
    return llvm_dir / "bin"

def mac_lld_bin_dir() -> Path:
    for candidate in ( _find_mac_llvm_bin_dir(), ( _homebrew_prefix( "lld" ) or Path( "/nonexistent" ) ) / "bin" ):
        if ( candidate / "ld64.lld" ).exists():
            return candidate
    nc.abort_op( "V8 on macOS needs lld: brew install lld" )

def prepare_android_clang_base() -> tuple[ Path, str ]:
    # The NDK's clang. It also builds the host tools (mksnapshot, torque) for
    # the Linux host, but has no host builtins. Those are only linked so C++
    # intrinsics win over Rust's (Rust is off), and libgcc provides them on the
    # host anyway, so an empty archive does. The Android builtins are in the
    # NDK where gn looks for them.
    # The NDK's clang also links the host tools against its own
    # lib/linux/x86_64/libatomic.a, which is Android's and lacks the generic
    # __atomic_* functions; use the host's libatomic instead. Nothing is
    # linked for Android here (v8_monolith is a static library), so this
    # can't affect the Android code even for x86_64.
    host_libatomic = Path( nc.capture_process_output( [ "gcc", "-print-file-name=libatomic.a" ] ).strip() )
    if not host_libatomic.is_absolute() or not host_libatomic.is_file():
        nc.abort_op( "The host's libatomic.a was not found (gcc -print-file-name=libatomic.a). Install libatomic." )
    ndk_bin_dir = nc.android_toolchain_bin()
    return _make_clang_base(
        ndk_bin_dir,
        { "x86_64-unknown-linux-gnu/libclang_rt.builtins.a": None },
        { "linux/x86_64/libatomic.a": host_libatomic } )

def _find_windows_llvm_dir() -> Path:
    # V8 no longer supports MSVC, so it is built with clang-cl. Linking the
    # result into MSVC-built code is fine: with use_custom_libcxx=false it
    # uses the MSVC STL. Any LLVM install with the standard layout works
    # (lib\clang\<major>\lib\windows\ holds the builtins gn wants). LLVM_DIR
    # wins, otherwise the newest of the standalone and the VS bundled LLVM.
    if os.environ.get( "LLVM_DIR" ):
        llvm_dir = Path( os.environ[ "LLVM_DIR" ] )
        if not ( llvm_dir / "bin" / "clang-cl.exe" ).exists():
            nc.abort_op( f"LLVM_DIR { llvm_dir } has no bin\\clang-cl.exe" )
        return llvm_dir

    candidates = [ Path( os.environ.get( "ProgramFiles", r"C:\Program Files" ) ) / "LLVM" ]
    if os.environ.get( "VSINSTALLDIR" ):
        # VS bundles x64 and, on arm64 hosts, native ARM64 builds of LLVM
        for host in ( "x64", "ARM64" ):
            candidates.append( Path( os.environ[ "VSINSTALLDIR" ] ) / "VC" / "Tools" / "Llvm" / host )
    found = {}
    for candidate in candidates:
        if not ( candidate / "bin" / "clang-cl.exe" ).exists():
            continue
        try:
            found[ candidate ] = int( _clang_major_version( candidate / "bin" / "clang.exe" ) )
        except ( OSError, subprocess.CalledProcessError ):
            continue  # e.g. the ARM64 build on an x64 machine
    if not found:
        nc.abort_op( "No LLVM/clang-cl found. Install LLVM or the VS 'C++ Clang tools' component, or set LLVM_DIR." )
    return max( found, key = found.get )

def prepare_windows_clang_base() -> tuple[ Path, str ]:
    # Chromium's build puts clang_base_path into linker arguments unquoted, so
    # it must not contain spaces ("C:\Program Files\..."). Reach it through a
    # directory junction in the work dir.
    llvm_dir = _find_windows_llvm_dir()
    major = _clang_major_version( llvm_dir / "bin" / "clang.exe" )
    junction = nc.work_dir / "llvm"
    if junction.exists() or junction.is_symlink():
        os.rmdir( junction )  # removes the junction, not the target
    nc.run_command( [ "cmd.exe", "/c", "mklink", "/J", str( junction ), str( llvm_dir ) ], "Link LLVM dir" )
    return junction, major

def get_gn_args_file_content() -> str:
    targetarch = get_cpu()

    # Shared by all platforms. The defines that embedders must match end up in
    # the generated v8-gn.h (v8_generate_external_defines_header), which is
    # installed next to the public headers.
    gn_args = f"""
target_cpu="{targetarch}"
v8_target_cpu="{targetarch}"

is_debug=false
is_component_build=false
is_official_build=false
dcheck_always_on=false

is_clang=true
clang_use_chrome_plugins=false
use_custom_libcxx=false
# Host tools of cross builds (mksnapshot, torque) too: Chromium's libc++ needs
# a newer clang than the NDK's
use_custom_libcxx_for_host=false
enable_rust=false
# Clang header modules expect Chromium's clang and sysroot layout
use_clang_modules=false
# Don't replace malloc/free and the global new/delete of the process V8 is
# linked into (the default when building V8 on its own)
use_allocator_shim=false
use_partition_alloc_as_malloc=false
enable_backup_ref_ptr_support=false
# Nor PartitionAlloc inside V8, as Node.js builds it: on Linux arm64 it needs
# glibc 2.30's <sys/ifunc.h>, newer than Rocky 8's 2.28
v8_enable_partition_alloc=false

# Symbol and debug settings
symbol_level=0
strip_debug_info=true
treat_warnings_as_errors=false

# V8 core settings
v8_monolithic=true
v8_monolithic_for_shared_library=true
v8_generate_external_defines_header=true
v8_use_external_startup_data=false
v8_enable_i18n_support=false
v8_enable_temporal_support=false
v8_enable_webassembly=false
v8_enable_pointer_compression=true
# Must stay off: doctrenderer hands V8 externally allocated ArrayBuffer memory
v8_enable_sandbox=false

v8_enable_test_features=false
v8_enable_backtrace=false
v8_enable_disassembler=false
v8_enable_object_print=false
v8_enable_gdbjit=false
v8_enable_vtunejit=false
"""

    if nc.is_android():
        # Built with the NDK's clang (also used for the host tools such as
        # mksnapshot), against the NDK's libc++ like the rest of core.
        clang_base, clang_major = prepare_android_clang_base()
        gn_args += f"""
target_os="android"
android_ndk_root="{nc.android_ndk_root()}"
android_ndk_api_level={nc.ANDROID_API_LEVEL}
clang_base_path="{clang_base}"
clang_version="{clang_major}"
use_sysroot=false
use_glib=false
use_lld=true
"""

    elif nc.is_linux():
        clang_base, clang_major = prepare_clang_base()
        gn_args += f"""
target_os="linux"
clang_base_path="{clang_base}"
clang_version="{clang_major}"
use_sysroot=false
use_glib=false
use_lld=true
"""

    elif nc.is_apple_silicon():
        # Uses the system (Xcode command line tools) clang
        clang_base, clang_major = prepare_clang_base()
        gn_args += f"""
target_os="mac"
clang_base_path="{clang_base}"
clang_version="{clang_major}"
"""

    elif nc.is_windows():
        clang_base, clang_major = prepare_windows_clang_base()
        gn_args += f"""
target_os="win"
host_cpu="{targetarch}"
clang_base_path="{clang_base.as_posix()}"
clang_version="{clang_major}"
"""

    else:
        nc.abort_op( "No gn args prepared for os." )

    return gn_args

def _available_memory() -> int | None:
    # Bytes this build may use: the container's cgroup limit or the free
    # memory, whichever is lower. None when unknown (not Linux).
    limits = []
    try:
        for line in Path( "/proc/meminfo" ).read_text().splitlines():
            if line.startswith( "MemAvailable:" ):
                limits.append( int( line.split()[ 1 ] ) * 1024 )
    except OSError:
        pass
    for cgroup_file in ( "/sys/fs/cgroup/memory.max", "/sys/fs/cgroup/memory/memory.limit_in_bytes" ):
        try:
            value = Path( cgroup_file ).read_text().strip()
        except OSError:
            continue
        if value.isdigit():
            limits.append( int( value ) )
    return min( limits ) if limits else None

def _job_count() -> int:
    # V8's compile jobs need up to ~2 GB each. One job per CPU gets runners
    # with many cores and little memory OOM-killed.
    jobs = os.cpu_count() or 1
    memory = _available_memory()
    if memory is not None:
        jobs = min( jobs, memory // ( 2 * 1024 ** 3 ) )
    return max( jobs, 1 )

def fetch_and_patch():
    nc.create_workdir()
    ensure_python_shim()

    print( "Fetching depot_tools" )
    nc.run_command(
        [ "git", "clone", "https://chromium.googlesource.com/chromium/tools/depot_tools.git", depot_tools_path ],
        "Clone depot_tools"
    )
    nc.run_command(
        [ "git", "checkout", "--force", "--detach", DEPOT_TOOLS_REVISION ],
        "Pin depot_tools",
        depot_tools_path
    )
    ensure_windows_git_shim()

    # Fetch V8 and its DEPS (build/, buildtools/ with gn, third_party/ incl.
    # ninja) at the release tag
    print( f"Fetching v8 { V8_VERSION }" )
    nc.ensure_directory_exists( v8_root_path )
    ( v8_root_path / ".gclient" ).write_text( f"""
solutions = [
    {{
        "name": "v8",
        "url": "https://chromium.googlesource.com/v8/v8.git@refs/tags/{ V8_VERSION }",
        "deps_file": "DEPS",
        "managed": False,
        "custom_deps": {{}},
    }},
]
""" )

    gclient = [ "cmd.exe", "/c", "gclient.bat" ] if nc.is_windows() else [ "gclient" ]
    # Downloads from Google's servers fail now and then, so try twice
    first = subprocess.run( gclient + [ "sync", "--no-history", "--shallow" ], cwd = v8_root_path,
                            env = depot_env(), capture_output = True, text = True )
    if first.returncode != 0:
        print( f"[WARNING] GClient sync failed, retrying:\n{ ( first.stderr or first.stdout )[ -2000: ] }" )
        nc.run_command(
            gclient + [ "sync", "--no-history", "--shallow" ],
            "GClient sync",
            v8_root_path,
            env = depot_env(),
        )

    if nc.is_android():
        disable_android_test_runner()

    nc.create_work_dir_ok_marker()

    print( "Fetch & patch completed" )

def build_and_install():
    nc.create_install_dir()
    ensure_python_shim()

    if nc.is_android():
        ensure_android_cpu_features()
    if nc.is_android() or nc.is_linux():
        disable_crel()
    if nc.is_windows():
        patch_callable_run_type()
        patch_windows_toolchain()

    targetarch = get_cpu()
    output_path = v8_src_path / "out.gn" / f"{targetarch}.release"

    # ensure out dir is clean
    if output_path.exists():
        shutil.rmtree( output_path )
    nc.ensure_directory_exists( output_path )
    ( output_path / "args.gn" ).write_text( get_gn_args_file_content() )

    # gn and ninja come prebuilt with V8's DEPS (CIPD packages for the host)
    exe = ".exe" if nc.is_windows() else ""
    gn_host_dir = "win" if nc.is_windows() else ( "mac" if sys.platform == "darwin" else "linux64" )
    gn_bin_path = v8_src_path / "buildtools" / gn_host_dir / f"gn{exe}"
    ninja_bin_path = v8_src_path / "third_party" / "ninja" / f"ninja{exe}"

    gn_env = depot_env()
    if nc.is_apple_silicon():
        # clang looks for ld64.lld on PATH
        gn_env[ "PATH" ] = f"{ mac_lld_bin_dir() }{ os.pathsep }{ gn_env[ 'PATH' ] }"
    if nc.is_windows():
        gn_env[ "vs2022_install" ] = str( Path( os.environ[ "VSINSTALLDIR" ] ) )

    print( "Running gn gen" )
    nc.run_command(
        [ gn_bin_path, "gen", output_path ],
        "Running gn",
        v8_src_path,
        env = gn_env
    )

    if not ( output_path / "build.ninja" ).exists():
        nc.abort_op( "build.ninja not generated!" )

    job_count = _job_count()

    print( f"Building v8 ({ job_count } jobs)" )
    nc.run_command(
        [ ninja_bin_path, "-C", output_path, f"-j{job_count}", "v8_monolith" ],
        "Building v8",
        v8_src_path,
        env = gn_env
    )

    # Verify final artifact
    artifact_name = "v8_monolith.lib" if nc.is_windows() else "libv8_monolith.a"
    if not ( output_path / "obj" / artifact_name ).exists():
        nc.abort_op( f"Build completed but { artifact_name } not found" )

    print( "Installing v8" )
    try:
        shutil.copy2( output_path / "obj" / artifact_name, nc.install_dir / artifact_name )
    except Exception:
        nc.abort_op( f"Failed to install { artifact_name }" )

    include_dir = nc.install_dir / "v8" / "include"
    nc.ensure_directory_exists( include_dir )
    try:
        shutil.copytree( v8_src_path / "include", include_dir, dirs_exist_ok = True )
        # The build configuration embedders must match; used with -DV8_GN_HEADER
        shutil.copy2( output_path / "gen" / "include" / "v8-gn.h", include_dir / "v8-gn.h" )
    except Exception as e:
        nc.abort_op( f"Failed to install public headers ({ e })" )

    src = v8_src_path / "src"
    dst = nc.install_dir / "v8" / "src"
    try:
        for file in src.rglob( "*.h" ):
            relative = file.relative_to( src )
            target = dst / relative
            nc.ensure_directory_exists( target.parent )
            shutil.copy2( file, target )
    except Exception as e:
        nc.abort_op( f"Failed to install private headers ({e})" )

    # Create pkg-config file
    pkg_cfg_file = f"prefix={ nc.install_dir }"
    pkg_cfg_file = pkg_cfg_file + f"""
libdir=${{prefix}}
includedir=${{prefix}}/v8/include

Name: V8
Description: V8 JavaScript Engine
Version: { V8_VERSION }
Libs: -L${{libdir}} -lv8_monolith -pthread
Cflags: -I${{includedir}} -DV8_GN_HEADER
"""
    ( nc.install_dir / "v8.pc" ).write_text( pkg_cfg_file )

    nc.create_install_dir_ok_marker()

    print( "Build and install completed" )

def build_all():
    # Everything required to produce the install dir locally. ensure_dep() only
    # calls this when the install dir is neither present locally nor on the
    # remote, so prerequisites and the large, host-specific work-dir fetch are
    # skipped entirely on a cache hit (a download-only machine needs no compiler).
    check_prequisites()

    if not nc.work_dir_looks_ok():
        fetch_and_patch()

    build_and_install()   # ends by creating the install-dir ok-marker


nc.ensure_dep( build_all )
