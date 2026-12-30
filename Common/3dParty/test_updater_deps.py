# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only

# Desktop updater deps (sparkle, winsparkle) and nc.download_verified.
# Run: python3 -m unittest discover -s Common/3dParty

import hashlib
import io
import runpy
import shutil
import sys
import tarfile
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest import mock

import build_3rdparty_common as nc

HERE = Path( __file__ ).resolve().parent


class NcStateTest( unittest.TestCase ):
    """Restores the globals that init_for_dep / the scripts change."""

    def setUp( self ):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup( tmp.cleanup )
        self.tmp = Path( tmp.name )
        for name in ( "dep_name", "work_dir", "install_dir", "force_redo", "debug_mode", "dep_version" ):
            patcher = mock.patch.object( nc, name, getattr( nc, name ) )
            patcher.start()
            self.addCleanup( patcher.stop )


class DownloadVerifiedTest( NcStateTest ):
    def setUp( self ):
        super().setUp()
        nc.work_dir = self.tmp / "work"
        nc.install_dir = self.tmp / "install"
        nc.debug_mode = False
        self.src = self.tmp / "src.bin"
        self.src.write_bytes( b"updater payload" )
        self.sha = hashlib.sha256( b"updater payload" ).hexdigest()
        self.dest = self.tmp / "dest.bin"

    def test_matching_hash_keeps_the_file( self ):
        nc.download_verified( self.src.as_uri(), self.dest, self.sha.upper() )
        self.assertEqual( self.dest.read_bytes(), b"updater payload" )

    def test_wrong_hash_deletes_the_file_and_aborts( self ):
        with self.assertRaises( SystemExit ) as e, mock.patch( "sys.stderr", io.StringIO() ):
            nc.download_verified( self.src.as_uri(), self.dest, "0" * 64 )
        self.assertEqual( e.exception.code, 1 )
        self.assertFalse( self.dest.exists() )

    def test_gives_up_after_the_retries( self ):
        missing = ( self.tmp / "missing.bin" ).as_uri()
        with self.assertRaises( SystemExit ), mock.patch.object( nc.time, "sleep" ) as sleep, \
             mock.patch( "sys.stderr", io.StringIO() ), mock.patch( "sys.stdout", io.StringIO() ):
            nc.download_verified( missing, self.dest, self.sha, retries = 3 )
        self.assertEqual( sleep.call_count, 2 )


def tar_xz( files : dict, links : dict ) -> bytes:
    buf = io.BytesIO()
    with tarfile.open( fileobj = buf, mode = "w:xz" ) as tar:
        for name, data in files.items():
            info = tarfile.TarInfo( name )
            info.size = len( data )
            tar.addfile( info, io.BytesIO( data ) )
        for name, target in links.items():
            info = tarfile.TarInfo( name )
            info.type = tarfile.SYMTYPE
            info.linkname = target
            tar.addfile( info )
    return buf.getvalue()


def zip_bytes( files : dict ) -> bytes:
    buf = io.BytesIO()
    with zipfile.ZipFile( buf, "w" ) as zf:
        for name, data in files.items():
            zf.writestr( name, data )
    return buf.getvalue()


def winsparkle_zip( top : str ) -> bytes:
    """The release zip's layout: one Release folder per arch."""
    files = {
        f"{top}/include/winsparkle.h": b"header",
        f"{top}/include/winsparkle-version.h": b"version",
        f"{top}/bin/winsparkle-tool.exe": b"tool",
        f"{top}/COPYING": b"license",
        f"{top}/COPYING.expat": b"license",
    }
    for d in ( "x64", "ARM64", "Win32" ):
        for ext in ( "dll", "lib", "pdb" ):
            files[ f"{top}/{d}/Release/WinSparkle.{ext}" ] = f"{d}.{ext}".encode()
    return zip_bytes( files )


class UpdaterDepScriptTest( NcStateTest ):
    script = None

    def run_script( self, archive : bytes | None = None, platform : str | None = None, **nc_patches ):
        """Runs the dep's nc-build.py; the download writes `archive` instead."""
        self.downloads = []

        def fake_download( url, dest, sha256, retries = 5 ):
            self.downloads.append( ( url, sha256 ) )
            Path( dest ).write_bytes( archive )

        patches = [
            mock.patch( "sys.argv", [ str( self.script ), str( self.tmp / "work" ), str( self.tmp / "install" ) ] ),
            mock.patch( "sys.stdout", io.StringIO() ),
            mock.patch.object( nc, "download_verified", fake_download ),
            mock.patch.object( nc, "ensure_dep", lambda build_fn, forceredo = None: build_fn() ),
        ] + [ mock.patch.object( nc, k, v ) for k, v in nc_patches.items() ]
        if platform:
            patches.append( mock.patch.object( sys, "platform", platform ) )
        for p in patches:
            p.start()
        try:
            runpy.run_path( str( self.script ), run_name = "__main__" )
        finally:
            for p in reversed( patches ):
                p.stop()
        return self.tmp / "install"


class SparkleTest( UpdaterDepScriptTest ):
    script = HERE / "sparkle" / "nc-build.py"
    fw = "Sparkle.framework"
    archive = tar_xz(
        {
            f"{fw}/Versions/B/Sparkle": b"dylib",
            f"{fw}/Versions/B/XPCServices/Installer.xpc/Contents/Info.plist": b"plist",
            "bin/sign_update": b"tool",
            "LICENSE": b"MIT",
            "Symbols/Sparkle.dSYM": b"not installed",
        },
        {
            f"{fw}/Versions/Current": "B",
            f"{fw}/Sparkle": "Versions/Current/Sparkle",
        },
    )

    def test_skips_off_macos( self ):
        with self.assertRaises( SystemExit ) as e:
            self.run_script( platform = "linux" )
        self.assertEqual( e.exception.code, 0 )
        self.assertEqual( self.downloads, [] )

    def test_installs_the_framework_with_its_symlinks( self ):
        install = self.run_script( self.archive, platform = "darwin" )
        url, sha = self.downloads[ 0 ]
        self.assertTrue( url.startswith( "https://github.com/sparkle-project/Sparkle/releases/download/" ) )
        self.assertRegex( sha, "^[0-9a-f]{64}$" )

        fw = install / self.fw
        # codesign needs the framework's symlinks, not copies
        self.assertTrue( ( fw / "Versions" / "Current" ).is_symlink() )
        self.assertTrue( ( fw / "Sparkle" ).is_symlink() )
        self.assertEqual( ( fw / "Sparkle" ).read_bytes(), b"dylib" )
        self.assertTrue( ( fw / "Versions/B/XPCServices/Installer.xpc/Contents/Info.plist" ).is_file() )
        self.assertEqual( ( install / "bin" / "sign_update" ).read_bytes(), b"tool" )
        self.assertTrue( ( install / "LICENSE" ).is_file() )
        self.assertFalse( ( install / "Symbols" ).exists() )
        self.assertTrue( ( install / "ok_marker" ).is_file() )


class WinSparkleTest( UpdaterDepScriptTest ):
    script = HERE / "winsparkle" / "nc-build.py"
    archive = winsparkle_zip( "WinSparkle-0.9.4" )

    def test_skips_off_windows( self ):
        with self.assertRaises( SystemExit ) as e:
            self.run_script( is_windows = lambda: False )
        self.assertEqual( e.exception.code, 0 )
        self.assertEqual( self.downloads, [] )

    def test_installs_the_target_arch( self ):
        for arch, folder in ( ( "x64", "x64" ), ( "arm64", "ARM64" ), ( "x86", "Win32" ) ):
            with self.subTest( arch = arch ):
                shutil.rmtree( self.tmp / "install", ignore_errors = True )
                shutil.rmtree( self.tmp / "work", ignore_errors = True )
                install = self.run_script( self.archive, is_windows = lambda: True, target_arch = lambda: arch )
                self.assertTrue( self.downloads[ 0 ][ 0 ].startswith( "https://github.com/vslavik/winsparkle/releases/download/" ) )
                # the files common.cmake's imported target and the installer use
                self.assertEqual( ( install / "bin" / "WinSparkle.dll" ).read_bytes(), f"{folder}.dll".encode() )
                self.assertEqual( ( install / "lib" / "WinSparkle.lib" ).read_bytes(), f"{folder}.lib".encode() )
                self.assertEqual( ( install / "bin" / "WinSparkle.pdb" ).read_bytes(), f"{folder}.pdb".encode() )
                self.assertTrue( ( install / "include" / "winsparkle.h" ).is_file() )
                self.assertTrue( ( install / "bin" / "winsparkle-tool.exe" ).is_file() )
                self.assertTrue( ( install / "COPYING" ).is_file() )
                self.assertTrue( ( install / "ok_marker" ).is_file() )


if __name__ == "__main__":
    unittest.main()
