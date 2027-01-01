#!/usr/bin/env python3

import sys
import shutil
from pathlib import Path

script_path = Path(sys.argv[0]).resolve()
script_dir = script_path.parent

third_party_root = ( script_dir / ".." ).resolve()
if str( third_party_root ) not in sys.path:
    sys.path.insert( 0, str( third_party_root ) )
import build_3rdparty_common as nc

nc.init_for_dep(
    depname = "Hyphen",
    workdir = Path( sys.argv[2] ).resolve(), # Work dir is intentionally the same as install dir
    installdir = Path( sys.argv[2] ).resolve(),
    forceredo = len(sys.argv) > 3 and sys.argv[3] == "force-redo",
    version = "2"
)

# Same commit as main. Newer upstream removed HASH_SIZE, which TextHyphen.cpp uses.
HYPHEN_REPO   = "https://github.com/hunspell/hyphen"
HYPHEN_COMMIT = "c281a3334362f78a1a6a85561807a63856afa1ae"

def fetch_and_patch():
    nc.create_workdir()

    nc.shallow_checkout( nc.work_dir, HYPHEN_REPO, HYPHEN_COMMIT )

    nc.create_work_dir_ok_marker()

    print( "Fetch & patch completed" )

if not nc.work_dir_looks_ok():
    fetch_and_patch()
