# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only

# Offline checks of the "# Version: X" comments above nc.shallow_checkout().
# The check against the remote tags is check_pinned_versions.py.
# Run: python3 -m unittest discover -s Common/3dParty

import unittest

from check_pinned_versions import find_pins, tag_ids

COMMIT = "a" * 40
TAG_OBJECT = "b" * 40


class PinnedVersionsTest( unittest.TestCase ):
    def test_version_comment_is_followed_by_a_pinned_checkout( self ):
        pins = list( find_pins() )
        self.assertTrue( pins, "no \"# Version:\" comment found" )
        for script, line, version, url, commit in pins:
            with self.subTest( script = str( script ), line = line ):
                self.assertIsNotNone( url, "\"# Version:\" must be right above nc.shallow_checkout( dir, url, commit )" )
                self.assertRegex( commit, r"^[0-9a-f]{40}$", "pin a full commit id, not a tag" )


class TagIdsTest( unittest.TestCase ):
    def ids( self, version, *refs ):
        output = "\n".join( f"{ COMMIT }\trefs/tags/{ ref }" for ref in refs )
        return tag_ids( output, version )

    def test_tag_names( self ):
        for ref in [ "2.15.0", "v2.15.0", "boost-2.15.0", "VER-2-15-0", "CRYPTOPP_2_15_0", "go/brotli/v2.15.0" ]:
            with self.subTest( ref = ref ):
                self.assertEqual( self.ids( "2.15.0", ref ), { f"refs/tags/{ ref }": { COMMIT } } )

    def test_other_versions_are_not_matched( self ):
        for ref in [ "2.15.01", "12.15.0", "v1.2.15.0", "2.15", "2.15.0-rc1" ]:
            with self.subTest( ref = ref ):
                self.assertEqual( self.ids( "2.15.0", ref ), {} )

    def test_annotated_tag_gives_tag_object_and_commit( self ):
        output = f"{ TAG_OBJECT }\trefs/tags/v1.0\n{ COMMIT }\trefs/tags/v1.0^{{}}"
        self.assertEqual( tag_ids( output, "1.0" ), { "refs/tags/v1.0": { TAG_OBJECT, COMMIT } } )


if __name__ == "__main__":
    unittest.main()
