# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only

# Download of the prebuilt CEF archive (cef/nc-build.py).
# Run: python3 -m unittest discover -s Common/3dParty

import hashlib
import io
import json
import runpy
import unittest
from pathlib import Path
from unittest import mock

import build_3rdparty_common as nc
from test_updater_deps import NcStateTest

SCRIPT = Path( __file__ ).resolve().parent / "cef" / "nc-build.py"


class CefDownloadTest( NcStateTest ):
    def setUp( self ):
        super().setUp()
        argv = [ str( SCRIPT ), str( self.tmp / "work" ), str( self.tmp / "install" ) ]
        with mock.patch( "sys.argv", argv ), \
             mock.patch.object( nc, "ensure_dep", lambda build_fn, forceredo = None: None ):
            self.cef = runpy.run_path( str( SCRIPT ) )
        nc.debug_mode = True
        self.dest = self.tmp / "cef.tar.bz2"
        self.sha1 = hashlib.sha1( b"cef archive" ).hexdigest()

    def download( self, *bodies ):
        """Runs download() with urlopen returning `bodies` in turn; returns the sleep mock."""
        with mock.patch( "urllib.request.urlopen", side_effect = [ io.BytesIO( b ) for b in bodies ] ), \
             mock.patch.object( self.cef[ "time" ], "sleep" ) as sleep, \
             mock.patch( "sys.stdout", io.StringIO() ):
            self.cef[ "download" ]( "https://cef.invalid/cef.tar.bz2", self.dest, self.sha1 )
        return sleep

    def test_matching_checksum_keeps_the_file( self ):
        self.assertEqual( self.download( b"cef archive" ).call_count, 0 )
        self.assertEqual( self.dest.read_bytes(), b"cef archive" )

    def test_retries_a_truncated_download( self ):
        # urllib returns a body cut short by a dropped connection without an error
        self.assertEqual( self.download( b"cef arc", b"cef archive" ).call_count, 1 )
        self.assertEqual( self.dest.read_bytes(), b"cef archive" )

    def test_gives_up_after_the_retries( self ):
        retries = self.cef[ "max_download_retries" ]
        with self.assertRaises( SystemExit ) as e, mock.patch( "sys.stderr", io.StringIO() ) as err:
            self.download( *[ b"cef arc" ] * retries )
        self.assertEqual( e.exception.code, 1 )
        self.assertIn( "SHA-1 mismatch", err.getvalue() )

    def test_resolve_build_returns_the_archive_checksum( self ):
        index = { "linux64": { "versions": [ {
            "cef_version": self.cef[ "cef_version" ],
            "files": [ { "type": "minimal", "name": "cef_minimal.tar.bz2", "sha1": self.sha1 } ],
        } ] } }
        with mock.patch( "urllib.request.urlopen", return_value = io.BytesIO( json.dumps( index ).encode() ) ), \
             mock.patch.dict( "os.environ", { "CEF_PLATFORM": "linux64" } ), \
             mock.patch( "sys.stdout", io.StringIO() ):
            self.assertEqual( self.cef[ "resolve_build" ](),
                              ( self.cef[ "cef_version" ], "cef_minimal.tar.bz2", self.sha1 ) )
