# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only
import runpy
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

SCRIPT = Path(__file__).resolve().parent.parent / "Common" / "3dParty" / "icu" / "nc-build.py"


class IcuAndroidLibs(unittest.TestCase):
    """The Android link step only runs in the Android CI jobs, so run it here with the build helpers mocked."""

    def test_shared_libs_carry_the_pinned_major_version(self):
        nc = mock.MagicMock()
        with mock.patch.dict(sys.modules, {"build_3rdparty_common": nc}), \
                mock.patch.object(sys, "argv", [str(SCRIPT), "work", "install"]), \
                mock.patch.object(sys, "path", list(sys.path)), \
                tempfile.TemporaryDirectory() as lib_dir:
            runpy.run_path(str(SCRIPT))["link_android_shared_libs"](Path(lib_dir), "c++")

        linked = [call.args[1] for call in nc.run_command.call_args_list]
        self.assertEqual(linked, ["Link libicudata74.so", "Link libicuuc74.so", "Link libicui18n74.so"])


if __name__ == "__main__":
    unittest.main()
