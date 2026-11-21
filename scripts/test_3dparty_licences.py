# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ENTRY = re.compile(r"^- (\S+) \((.*)\)$")
TEXT = re.compile(r"\]\((LICENSES/[^)]+)\)")


class ThirdPartyLicenceTexts(unittest.TestCase):
    """The packages ship 3DPARTY.md with LICENSES/, so every listed library needs its text there."""

    def test_every_library_links_an_existing_text(self):
        entries = [ENTRY.match(line) for line in (ROOT / "3DPARTY.md").read_text(encoding="utf-8").splitlines()
                   if line.startswith("- ")]
        self.assertTrue(entries)
        for entry in entries:
            self.assertIsNotNone(entry, "unexpected 3DPARTY.md line format")
            texts = TEXT.findall(entry.group(2))
            self.assertTrue(texts, "%s links no text in LICENSES/" % entry.group(1))
            for text in texts:
                self.assertTrue((ROOT / text).is_file(), "%s: %s is missing" % (entry.group(1), text))


if __name__ == "__main__":
    unittest.main()
