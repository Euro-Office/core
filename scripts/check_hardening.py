# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only
"""Check that the Linux binaries of core are built with the hardening flags of common.cmake.

Every ELF file needs full RELRO (GNU_RELRO and BIND_NOW) and a non-executable
stack, executables must be PIE. The stack protector and _FORTIFY_SOURCE leave
no trace in a binary without a protected function or a checked call, so they
are only required in the large libraries named below.

    check_hardening.py PATH...   files or directories, exit status 1 on a problem
"""
import fnmatch
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

# Prebuilt third-party libraries copied into the package, not built with our flags
SKIP = ("libicu*",)

CANARY_REQUIRED = {"libx2tlib", "libkernel", "libPdfFile"}
FORTIFY_REQUIRED = {"libx2tlib"}
CANARY_SYMBOLS = {"__stack_chk_fail", "__stack_chk_guard", "__stack_chk_fail_local"}


def stem(name):
    """libkernel.so.1 -> libkernel"""
    return name.split(".so")[0]


def skipped(name):
    return any(fnmatch.fnmatch(name, pattern) for pattern in SKIP)


def parse(output):
    """Pick the facts out of `readelf -W -h -l -d --dyn-syms`."""
    elf_type = re.search(r"^\s*Type:\s+(\w+)", output, re.M)
    segments = {}
    dynamic = {}
    symbols = set()
    for line in output.splitlines():
        tokens = line.split()
        if not tokens:
            continue
        if tokens[0] in ("INTERP", "GNU_RELRO", "GNU_STACK") and len(tokens) >= 8:
            segments[tokens[0]] = "".join(tokens[6:-1])  # flags, e.g. RW or RWE
        tag = re.match(r"\s*0x[0-9a-f]+\s+\((\w+)\)\s*(.*)", line)
        if tag:
            dynamic[tag.group(1)] = tag.group(2)
        if re.match(r"\s*\d+:\s+[0-9a-f]+\s", line) and len(tokens) >= 8:
            # Name last, before an optional version index "(3)"
            symbols.add(re.sub(r"\s+\(\d+\)$", "", line).split()[-1].split("@")[0])
    return {
        "type": elf_type.group(1) if elf_type else None,
        "segments": segments,
        "dynamic": dynamic,
        "symbols": symbols,
    }


def problems(name, output):
    facts = parse(output)
    found = []
    dynamic = facts["dynamic"]
    flags = dynamic.get("FLAGS", "").split() + dynamic.get("FLAGS_1", "").replace("Flags:", "").split()
    if facts["type"] == "EXEC":
        found.append("not PIE (ELF type EXEC)")
    elif "INTERP" in facts["segments"] and "PIE" not in flags:
        found.append("executable without the PIE flag")
    if "GNU_RELRO" not in facts["segments"]:
        found.append("no GNU_RELRO segment")
    if "BIND_NOW" not in dynamic and "BIND_NOW" not in flags and "NOW" not in flags:
        found.append("no BIND_NOW (partial RELRO only)")
    stack = facts["segments"].get("GNU_STACK")
    if stack is None or "E" in stack:
        found.append("executable stack")
    if stem(name) in CANARY_REQUIRED and not facts["symbols"] & CANARY_SYMBOLS:
        found.append("no stack protector symbol (__stack_chk_fail)")
    if stem(name) in FORTIFY_REQUIRED and not any(
        s.startswith("__") and s.endswith("_chk") for s in facts["symbols"]
    ):
        found.append("no fortified libc call (__*_chk)")
    return found


def elf_files(paths):
    for path in map(Path, paths):
        for file in sorted(path.rglob("*")) if path.is_dir() else [path]:
            if file.is_symlink() or not file.is_file() or skipped(file.name):
                continue
            with open(file, "rb") as handle:
                if handle.read(4) == b"\x7fELF":
                    yield file


def main(paths):
    if not paths:
        print(__doc__, file=sys.stderr)
        return 2
    missing = [p for p in paths if not Path(p).exists()]
    if missing:
        print(f"not found: {' '.join(missing)}", file=sys.stderr)
        return 1
    if not shutil.which("readelf"):
        print("readelf not found, install binutils", file=sys.stderr)
        return 2
    failed = False
    seen = set()
    checked = 0
    for file in elf_files(paths):
        checked += 1
        seen.add(stem(file.name))
        result = subprocess.run(
            ["readelf", "-W", "-h", "-l", "-d", "--dyn-syms", str(file)],
            capture_output=True, text=True, env={**os.environ, "LC_ALL": "C"},
        )
        if result.returncode != 0:
            print(f"{file}: readelf failed: {result.stderr.strip()}", file=sys.stderr)
            failed = True
            continue
        for problem in problems(file.name, result.stdout):
            print(f"{file}: {problem}", file=sys.stderr)
            failed = True
    if not checked:
        print(f"no ELF files in {' '.join(paths)}", file=sys.stderr)
        return 1
    if any(Path(p).is_dir() for p in paths):
        for name in sorted(CANARY_REQUIRED - seen):
            print(f"{name}: not found, so its stack protector was not checked", file=sys.stderr)
            failed = True
    print(f"checked {checked} ELF files")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
