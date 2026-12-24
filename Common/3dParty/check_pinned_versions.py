#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only

# Checks against the remote repositories that the commit pinned by each
# nc.shallow_checkout() is the one of the release named in the "# Version: X"
# comment just above it. Needs network; the offline checks are in
# test_pinned_versions.py.
# Run: python3 Common/3dParty/check_pinned_versions.py

import re
import subprocess
import sys
from pathlib import Path

HERE = Path( __file__ ).resolve().parent

VERSION_RE = re.compile( r"^\s*#\s*Version:\s*(\S+)\s*$" )
CHECKOUT_RE = re.compile( r"nc\.shallow_checkout\(\s*[^,]+,\s*\"([^\"]+)\"\s*,\s*\"([^\"]+)\"\s*\)" )


def find_pins( root = HERE ):
    """Yields ( script, line, version, url, commit ) for each "# Version:" comment.
    url and commit are None when the next line is not a nc.shallow_checkout() with literals."""
    for script in sorted( root.glob( "*/nc-build.py" ) ):
        lines = script.read_text( encoding = "utf-8" ).splitlines()
        for i, line in enumerate( lines ):
            m = VERSION_RE.match( line )
            if not m:
                continue
            following = lines[ i + 1 ] if i + 1 < len( lines ) else ""
            checkout = CHECKOUT_RE.search( following )
            yield script.relative_to( root ), i + 1, m.group( 1 ), \
                checkout and checkout.group( 1 ), checkout and checkout.group( 2 )


def tag_ids( ls_remote_output, version ):
    """Maps each tag named after version to the ids that pin it: its commit, and
    for an annotated tag also the tag object. 2.15.0 matches 2.15.0, v2.15.0,
    boost-2.15.0, VER-2-15-0 and CRYPTOPP_2_15_0, but not v1.2.15.0."""
    number = r"[._-]".join( re.escape( part ) for part in version.split( "." ) )
    name_re = re.compile( r"^refs/tags/(?:.*[A-Za-z][._-]?)?" + number + r"$" )
    ids = {}
    for line in ls_remote_output.splitlines():
        sha, ref = line.split( "\t" )
        # An annotated tag is listed twice: the tag object, then "^{}" with the commit
        ref = ref.removesuffix( "^{}" )
        if name_re.match( ref ):
            ids.setdefault( ref, set() ).add( sha )
    return ids


def ls_remote_tags( url ):
    return subprocess.run( [ "git", "ls-remote", "--tags", url ],
                           capture_output = True, text = True, check = True, timeout = 120 ).stdout


def main():
    remotes = {}
    errors = 0
    pins = [ p for p in find_pins() if p[ 3 ] is not None ]  # the others fail test_pinned_versions.py
    for script, line, version, url, commit in pins:
        where = f"{ script }:{ line }"
        try:
            if url not in remotes:
                remotes[ url ] = ls_remote_tags( url )
        except ( subprocess.SubprocessError, OSError ) as e:
            print( f"{ where }: cannot list the tags of { url }: { e }" )
            errors += 1
            continue
        tags = tag_ids( remotes[ url ], version )
        if not tags:
            print( f"{ where }: no tag named after { version } in { url }" )
            errors += 1
        elif commit not in set().union( *tags.values() ):
            print( f"{ where }: { commit } is not { ', '.join( sorted( tags ) ) } in { url }" )
            errors += 1
    print( f"{ len( pins ) - errors } of { len( pins ) } pinned versions match their tag" )
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit( main() )
