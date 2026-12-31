# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only

# Remote cache tests. Run: python3 -m unittest discover -s Common/3dParty

import datetime
import io
import os
import runpy
import tempfile
import unittest
from pathlib import Path
from unittest import mock
from urllib.error import HTTPError

import build_3rdparty_common as nc
import remote_cache


class FakeBackend:
    def __init__( self, files=() ):
        self.files = set( files )
        self.puts = []

    def exists( self, path ):
        return path in self.files

    def list( self, dir ):
        return "".join( f"<Key>{ f }</Key>" for f in self.files if f.startswith( dir + "/" ) )

    def put( self, src_file, path ):
        self.puts.append( path )
        return True


class RemoteCacheTest( unittest.TestCase ):
    def setUp( self ):
        patches = {
            "install_dir": Path( "/nonexistent/v8" ),
            "dep_version": "3",
            "BASE_REMOTE_PATH": "3rdparty",
            "PLATFORM_TAG": "linux-x86_64",
            "LOCAL_GLIBC": ( 2, 35 ),
        }
        for name, value in patches.items():
            p = mock.patch.object( nc, name, value )
            p.start()
            self.addCleanup( p.stop )

    def use_backend( self, backend ):
        p = mock.patch.object( nc, "_backend_instance", backend )
        p.start()
        self.addCleanup( p.stop )

    def test_region_from_url( self ):
        self.assertEqual( remote_cache.s3_region( "https://s3.eu-central-4.ionoscloud.com/eo-build-assets" ), "eu-central-4" )
        self.assertEqual( remote_cache.s3_region( "https://minio.example.com/bucket" ), "us-east-1" )
        self.assertEqual( remote_cache.s3_region( "https://s3.example.com/bucket" ), "us-east-1" )

    def test_url_needs_endpoint_and_bucket( self ):
        self.assertTrue( remote_cache.valid_s3_url( "https://s3.eu-central-4.ionoscloud.com/eo-build-assets" ) )
        for url in ( "s3.example.com/bucket", "https://s3.example.com", "https://h/b/c", "https://h/b?x=1" ):
            self.assertFalse( remote_cache.valid_s3_url( url ), url )

    def test_key_contains_version_and_glibc( self ):
        self.assertEqual( nc._remote_file_path( ( 2, 34 ) ),
                          "3rdparty/linux-x86_64/v8/3/v8-glibc2.34.tar.bz2" )

    def test_wasm_has_its_own_folder_without_glibc( self ):
        with mock.patch.object( nc, "CROSS_TARGET", "wasm" ):
            self.assertEqual( nc._cache_tag_platform(), "wasm" )
            self.assertIsNone( nc._local_glibc() )

    def test_picks_newest_compatible_glibc( self ):
        d = "3rdparty/linux-x86_64/v8/3"
        self.use_backend( FakeBackend( [ f"{ d }/v8-glibc2.28.tar.bz2",
                                         f"{ d }/v8-glibc2.34.tar.bz2",
                                         f"{ d }/v8-glibc2.39.tar.bz2",
                                         "3rdparty/linux-x86_64/v8/2/v8-glibc2.35.tar.bz2" ] ) )
        self.assertEqual( nc._remote_find_archive(), f"{ d }/v8-glibc2.34.tar.bz2" )

    def test_existing_archive_is_not_replaced( self ):
        backend = FakeBackend( [ "3rdparty/linux-x86_64/v8/3/v8-glibc2.35.tar.bz2" ] )
        self.use_backend( backend )
        with mock.patch.object( nc, "USE_REMOTE_CACHE", True ), \
             mock.patch.object( nc, "REMOTE_CACHE_READ_ONLY", False ), \
             mock.patch.object( nc, "_remote_find_archive", return_value=None ), \
             mock.patch.object( nc, "install_dir_looks_ok", side_effect=[ False, True ] ), \
             mock.patch.object( nc, "_remote_upload", side_effect=AssertionError( "uploaded" ) ):
            nc.ensure_dep( lambda: None, forceredo=False )

    def test_broken_archive_builds_locally( self ):
        built = []
        backend = FakeBackend()
        backend.get = lambda path, dest: Path( dest ).write_bytes( b"not a tarball" ) or True
        self.use_backend( backend )
        with tempfile.TemporaryDirectory() as tmp, \
             mock.patch.object( nc, "install_dir", Path( tmp ) / "v8" ), \
             mock.patch.object( nc, "USE_REMOTE_CACHE", True ), \
             mock.patch.object( nc, "REMOTE_CACHE_READ_ONLY", True ), \
             mock.patch.object( nc, "_remote_find_archive", return_value="a/v8.tar.bz2" ), \
             mock.patch.object( nc, "install_dir_looks_ok", side_effect=[ False, True ] ):
            nc.ensure_dep( lambda: built.append( True ), forceredo=False )
        self.assertEqual( built, [ True ] )

    def test_http_errors_other_than_404_are_reported( self ):
        backend = remote_cache.S3Backend( remote_cache.DEFAULT_S3_URL )
        req = backend._request( "HEAD", "x" )
        for code, warns in ( ( 404, False ), ( 403, True ) ):
            err = HTTPError( req.full_url, code, "msg", {}, None )
            with mock.patch( "urllib.request.urlopen", side_effect=err ), \
                 mock.patch( "sys.stdout", new_callable=io.StringIO ) as out:
                self.assertIsNone( backend._open( req ) )
            self.assertEqual( "[WARN]" in out.getvalue(), warns, code )

    def test_truncated_download_fails( self ):
        response = io.BytesIO( b"short" )
        response.headers = { "Content-Length": "100" }
        backend = remote_cache.S3Backend( remote_cache.DEFAULT_S3_URL )
        with mock.patch.object( backend, "_open", return_value=response ), \
             mock.patch( "builtins.open", mock.mock_open() ) as m:
            m.return_value.tell.return_value = 5
            self.assertFalse( backend.get( "x", "dest" ) )

    def test_sigv4_matches_aws_example( self ):
        # "GET Bucket (List Objects)" example from the AWS docs:
        # https://docs.aws.amazon.com/AmazonS3/latest/API/sig-v4-header-based-auth.html
        fixed = datetime.datetime( 2013, 5, 24, tzinfo=datetime.timezone.utc )
        backend = remote_cache.S3Backend( "https://examplebucket.s3.amazonaws.com", "us-east-1",
                                          "AKIAIOSFODNN7EXAMPLE",
                                          "wJalrXUtnFEMI/K7MDENG/bPxRfiCYEXAMPLEKEY" )
        with mock.patch( "datetime.datetime", wraps=datetime.datetime ) as dt:
            dt.now.return_value = fixed
            req = backend._request( "GET", query={ "max-keys": "2", "prefix": "J" } )
        self.assertTrue( req.get_header( "Authorization" ).endswith(
            "Signature=34b48302e7b5fa45bde8084f4b7868a86f0a534bc59db6670ed5711ef69dc6f7" ) )


class BaselineArchFlagsTest( unittest.TestCase ):
    def setUp( self ):
        for name, value in { "is_linux": lambda: True, "is_android": lambda: False,
                             "target_arch": lambda: "x64" }.items():
            p = mock.patch.object( nc, name, value )
            p.start()
            self.addCleanup( p.stop )

    def test_linux_x64_pins_baseline( self ):
        self.assertEqual( nc.baseline_arch_flags(), [ "-march=x86-64" ] )

    def test_wasm_gets_no_flags( self ):
        with mock.patch.object( nc, "CROSS_TARGET", "wasm" ):
            self.assertEqual( nc.baseline_arch_flags(), [] )

    def test_openssl_configure_ignores_env_cflags( self ):
        # OpenSSL's Configure replaces its default CFLAGS (-O3) with $CFLAGS
        calls = []
        script = Path( __file__ ).parent / "openssl" / "nc-build.py"
        with mock.patch.object( nc, "init_for_dep" ), \
             mock.patch.object( nc, "ensure_dep" ), \
             mock.patch.object( nc, "create_install_dir" ), \
             mock.patch.object( nc, "create_install_dir_ok_marker" ), \
             mock.patch.object( nc, "is_apple_silicon", lambda: False ), \
             mock.patch.object( nc, "install_dir", Path( "/nonexistent" ), create=True ), \
             mock.patch.object( nc, "work_dir", Path( "/nonexistent" ), create=True ), \
             mock.patch.object( nc, "run_command", lambda cmd, desc, *a, **kw: calls.append( ( desc, cmd, kw.get( "env" ) ) ) ), \
             mock.patch( "sys.argv", [ str( script ), "/w", "/i" ] ):
            runpy.run_path( str( script ) )[ "build_and_install" ]()
        _, cmd, env = calls[ 0 ]
        self.assertIn( "-march=x86-64", cmd )
        self.assertEqual( ( env or {} ).get( "CFLAGS" ), "" )
        self.assertEqual( ( env or {} ).get( "CXXFLAGS" ), "" )


class RequireMsvcEnvTest( unittest.TestCase ):
    VCVARS = { "VSCMD_ARG_TGT_ARCH": "x64", "INCLUDE": "C:\\inc", "LIB": "C:\\lib" }

    def check( self, env, windows=True, target="" ):
        with mock.patch.object( nc, "is_windows", lambda: windows ), \
             mock.patch.object( nc, "CROSS_TARGET", target ), \
             mock.patch.dict( os.environ, env, clear=True ):
            nc.require_msvc_env()

    def test_vcvars_env_passes( self ):
        self.check( self.VCVARS )

    def test_missing_vars_are_named( self ):
        with self.assertRaisesRegex( RuntimeError, "INCLUDE, LIB" ):
            self.check( { "VSCMD_ARG_TGT_ARCH": "x64", "INCLUDE": "", "PATH": "C:\\nmake" } )

    def test_not_needed_off_windows_or_when_cross_compiling( self ):
        self.check( {}, windows=False )
        self.check( {}, target="android-arm64" )
        self.check( {}, target="wasm" )


class DepVersionTest( unittest.TestCase ):
    def test_new_pin_in_a_dependency_changes_the_version( self ):
        with tempfile.TemporaryDirectory() as root:
            for name in ( "lib", "base" ):
                Path( root, name ).mkdir()
                Path( root, name, "nc-build.py" ).write_text( "v1" )

            def version():
                argv = [ str( Path( root, "lib", "nc-build.py" ) ), "work", "install" ]
                with mock.patch.multiple( nc, dep_name = None, work_dir = None, install_dir = None,
                                          force_redo = False, debug_mode = False, dep_version = "" ), \
                        mock.patch.object( nc.sys, "argv", argv ):
                    nc.init_for_dep( "lib", Path( "work" ), Path( "install" ), False, deps = [ "base" ] )
                    return nc.dep_version

            before = version()
            Path( root, "base", "nc-build.py" ).write_text( "v2" )
            self.assertNotEqual( before, version() )


if __name__ == "__main__":
    unittest.main()
