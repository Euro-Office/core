#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only

"""Generates the JPEG 2000 fixtures for raster_formats_test.

Core only decodes JPEG 2000, so these are encoded here instead of in the
test. Needs opj_compress from OpenJPEG; made with OpenJPEG 2.5.0:

    python3 generate.py

Writes next to this script, all 32x32, lossless:
    gray.jp2        8 bit gray, the GRAYS of the test per quadrant
    gray16.j2k      16 bit gray, GRAYS * 256 + 128, raw codestream
    quad.jp2        RGB, the four quadrant colors of the test
    quad.j2k        the same as a raw codestream
    quad_alpha.jp2  RGBA, alpha 255, 128, 255, 0 per quadrant
    quad_420.jp2    YCbCr with 4:2:0 chroma, marked as sYCC
    quad_420.j2k    the same as a raw codestream, without a color space
"""

import subprocess
import tempfile
from pathlib import Path

OUT_DIR = Path(__file__).resolve().parent

# c_arQuadrants in test.cpp: top left, top right, bottom left, bottom right
QUADRANTS = [(220, 30, 40), (30, 200, 60), (20, 40, 210), (128, 128, 128)]
GRAYS = [30, 100, 170, 240]
ALPHA = [255, 128, 255, 0]
SIZE = 32


def quadrant(x: int, y: int) -> int:
    return (2 if y >= SIZE // 2 else 0) + (1 if x >= SIZE // 2 else 0)


def plane(values: list, step: int = 1, bytes_per_sample: int = 1) -> bytes:
    """One component, every step-th pixel in both directions, big endian."""
    return b"".join(
        values[quadrant(x, y)].to_bytes(bytes_per_sample, "big")
        for y in range(0, SIZE, step)
        for x in range(0, SIZE, step)
    )


def ycc(rgb: tuple) -> tuple:
    r, g, b = rgb
    y = 0.299 * r + 0.587 * g + 0.114 * b
    return tuple(max(0, min(255, round(v))) for v in (y, 128 + (b - y) / 1.772, 128 + (r - y) / 1.402))


def encode(name: str, planes: list, bit_depth: int, subsampling: str, mct: int) -> None:
    with tempfile.TemporaryDirectory() as tmp:
        raw = Path(tmp) / "image.raw"
        raw.write_bytes(b"".join(planes))
        raw_format = f"{SIZE},{SIZE},{len(planes)},{bit_depth},u@{subsampling}"
        subprocess.run(
            ["opj_compress", "-i", str(raw), "-o", str(OUT_DIR / name), "-F", raw_format, "-mct", str(mct)],
            check=True,
            stdout=subprocess.DEVNULL,
        )


def main() -> None:
    rgb = [plane([q[c] for q in QUADRANTS]) for c in range(3)]
    ycc_values = [ycc(q) for q in QUADRANTS]
    ycc_planes = [plane([v[0] for v in ycc_values])] + [plane([v[c] for v in ycc_values], 2) for c in (1, 2)]

    encode("gray.jp2", [plane(GRAYS)], 8, "1x1", 0)
    encode("gray16.j2k", [plane([g * 256 + 128 for g in GRAYS], 1, 2)], 16, "1x1", 0)
    encode("quad.jp2", rgb, 8, "1x1:1x1:1x1", 1)
    encode("quad.j2k", rgb, 8, "1x1:1x1:1x1", 1)
    encode("quad_alpha.jp2", rgb + [plane(ALPHA)], 8, "1x1:1x1:1x1:1x1", 1)
    encode("quad_420.jp2", ycc_planes, 8, "1x1:2x2:2x2", 0)
    encode("quad_420.j2k", ycc_planes, 8, "1x1:2x2:2x2", 0)


if __name__ == "__main__":
    main()
