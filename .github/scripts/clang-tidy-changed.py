#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only

"""Runs clang-tidy on the C/C++ lines changed since REV and prints a Markdown report.

Usage: clang-tidy-changed.py REV BUILD_DIR      (e.g. HEAD^1..HEAD, HEAD, main)

Every changed source ends up either checked or listed as "not checked" with the
reason. Exits 1 if any was not checked. Headers are left out for now.
"""
import json
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

WARNING = re.compile(r"^([^\s:][^:]*):(\d+):\d+: warning: (.*) \[([^\]]+)\]$")


def git(*args):
    return subprocess.run(["git", *args], check=True, text=True, stdout=subprocess.PIPE).stdout


def changed_lines(rev):
    """{file: [[first, last], ...]} for the lines added or changed since rev."""
    if ".." not in rev:  # a branch may have moved on: start where we split off
        rev = git("merge-base", rev, "HEAD").strip()
    files, path = {}, None
    for line in git("diff", "-U0", "--no-color", "--no-ext-diff", "--diff-filter=d", rev, "--",
                    "*.c", "*.cc", "*.cpp", "*.cxx").splitlines():
        if line.startswith("+++ b/"):
            path = line[6:].rstrip("\t")
        elif m := re.match(r"@@ -\S+ \+(\d+)(?:,(\d+))? @@", line):
            first, count = int(m[1]), int(m[2] or 1)
            if count:
                files.setdefault(path, []).append([first, first + count - 1])
    return files


def check(path, lines, build, known):
    """(findings, reason the file could not be checked or None)"""
    if os.path.abspath(path) not in known:
        return [], "no compile command of its own"
    line_filter = json.dumps([{"name": path, "lines": lines}])
    try:
        run = subprocess.run(["clang-tidy", "-quiet", "-p", build, f"-line-filter={line_filter}", path],
                             text=True, errors="replace", stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    except OSError as e:
        return [], str(e)
    output = run.stdout.splitlines()
    if run.returncode:
        return [], next((l for l in output if "error" in l), f"clang-tidy exited with {run.returncode}")
    return [m.groups() for m in map(WARNING.match, output) if m], None


def main():
    rev, build = sys.argv[1], os.path.abspath(sys.argv[2])
    os.chdir(git("rev-parse", "--show-toplevel").strip())
    with open(os.path.join(build, "compile_commands.json")) as f:
        known = {os.path.normpath(os.path.join(e["directory"], e["file"])) for e in json.load(f)}

    files = changed_lines(rev)
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        results = dict(zip(files, pool.map(lambda p: check(p, files[p], build, known), files)))

    findings = sorted({f for found, _ in results.values() for f in found})
    failed = {path: why for path, (_, why) in results.items() if why}
    print(f"### clang-tidy: {len(findings)} finding(s), "
          f"{len(files) - len(failed)} of {len(files)} changed source(s) checked\n")
    for path, line, message, name in findings:
        message = message.replace("`", "'")
        print(f"- `{os.path.relpath(path)}:{line}` `{message}` ({name})")
    for path, why in failed.items():
        print(f"- **Not checked:** `{path}`: `{why.replace(os.getcwd() + os.sep, '')}`")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
