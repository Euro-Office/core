# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CONFIG = json.loads((ROOT / "renovate.json").read_text(encoding="utf-8"))
REPO_URL = re.compile(r"\"(https://[^\"\s]+(?:\.git|/aom|-git)|https://github\.com/[\w.-]+/[\w.-]+)\"")
# Updated by hand: V8 comes with its patch set and toolchain
MANUAL = {"v8"}


def pins():
    """(file, repository, current value) for everything a regex manager finds, as Renovate reads the files."""
    files = [p.relative_to(ROOT).as_posix() for p in ROOT.glob("Common/3dParty/*/nc-build.py")]
    for manager in CONFIG["customManagers"]:
        patterns = [re.compile(p.strip("/")) for p in manager["managerFilePatterns"]]
        for file in (f for f in files if any(p.search(f) for p in patterns)):
            text = (ROOT / file).read_text(encoding="utf-8")
            for string in manager["matchStrings"]:
                for match in re.finditer(re.sub(r"\(\?<(?=[a-zA-Z])", "(?P<", string), text):
                    groups = match.groupdict()
                    value = groups.get("currentValue")
                    if value and "versioningTemplate" in manager:
                        versioning = manager["versioningTemplate"].removeprefix("regex:").replace("(?<", "(?P<")
                        assert re.search(versioning, value), "%s: unreadable version %s" % (file, value)
                    yield file, groups.get("depName") or manager.get("depNameTemplate"), value


class RenovatePins(unittest.TestCase):
    def test_every_cloned_repository_is_tracked(self):
        tracked = {(file, name.removeprefix("https://github.com/").removesuffix(".git")) for file, name, _ in pins()}
        for script in ROOT.glob("Common/3dParty/*/nc-build.py"):
            if script.parent.name in MANUAL:
                continue
            file = script.relative_to(ROOT).as_posix()
            for url in REPO_URL.findall(script.read_text(encoding="utf-8")):
                name = url.removeprefix("https://github.com/").removesuffix(".git")
                self.assertIn((file, name), tracked, "no Renovate manager matches this pin")

    def test_commits_of_release_tags_name_the_tag(self):
        values = {(file.split("/")[2], value) for file, _, value in pins()}
        for dep, tag in (("freetype", "VER-2-15-0"), ("cryptopp", "CRYPTOPP_8_9_0"), ("jbig2enc", "0.32"),
                         ("openjpeg", "v2.5.4"), ("harfbuzz", "8.5.0")):
            self.assertIn((dep, tag), values)

    def test_libjpeg_turbo_betas_are_skipped(self):
        rule = next(r for r in CONFIG["packageRules"] if "allowedVersions" in r)
        blocked = re.compile(rule["allowedVersions"].removeprefix("!/").removesuffix("/"))
        self.assertTrue(blocked.search("3.1.90"))
        self.assertFalse(blocked.search("3.2.1"))


if __name__ == "__main__":
    unittest.main()
