# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ENTRY = re.compile(r"^- (\S+) \((.*)\)$")
TEXT = re.compile(r"\]\((LICENSES/[^)]+)\)")
SOURCE = re.compile(r"\[([^\]]+)\]\(https?://")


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

    def test_every_linked_version_is_the_one_the_build_pins(self):
        builds = "\n".join(p.read_text(encoding="utf-8") for p in (ROOT / "Common" / "3dParty").glob("*/nc-build.py"))
        for line in (ROOT / "3DPARTY.md").read_text(encoding="utf-8").splitlines():
            entry = ENTRY.match(line)
            sources = SOURCE.findall(entry.group(2)) if entry else []
            if not sources:
                continue
            version = sources[-1]
            icu = re.fullmatch(r"release-(\d+)-(\d+)", version)
            if icu:
                pins = [r'icu_major = "%s"' % icu.group(1), r'icu_minor = "%s"' % icu.group(2)]
            else:
                # A whole quoted string: the version, a commit the short hash starts, or CEF's "+chromium-" suffix
                pins = [r'"(%s|%s)([0-9a-f]*|\+[^"]*)"' % (re.escape(version), re.escape(version.removeprefix("v")))]
            for pin in pins:
                self.assertTrue(re.search(pin, builds), "%s: no nc-build.py pins %s" % (entry.group(1), version))


if __name__ == "__main__":
    unittest.main()
