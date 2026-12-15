<!--
SPDX-FileCopyrightText: 2026 Euro-Office contributors
SPDX-License-Identifier: AGPL-3.0-only
-->

# Binary format guards

sdkjs never reads OOXML or ODF directly. x2t converts every document to an
internal binary format (DOCY for text, XLSY for spreadsheets, PPTY for
presentations; the `Editor.bin` inside `.doct`/`.xlst`/`.pptt`), and converts
it back when saving. The format has two implementations: the C++ readers and
writers under `OOXML/Binary/`, and the JavaScript serializers in sdkjs. Stored
`Editor.bin` files also outlive upgrades. A change on one side that the other
side doesn't expect breaks documents without any error.

The tools here guard that contract. They use only the Python standard library.

## 1. Enum values are append-only

`check_binformat_enums.py` compares every enumerator, integer `#define` and
integer `const` in the four `BinReaderWriterDefines.h` headers with a base
revision:

- an existing name must keep its value, and must not be removed;
- a new name must not reuse a value already taken in the same enum;
- `g_nFormatVersion*` may only go up, and a bump is reported as a notice.

```bash
python3 Test/BinaryFormat/check_binformat_enums.py --base origin/main
```

CI runs it on every PR (`.github/workflows/binary-format.yml`). For a
deliberate break, bump the format version, keep the reader branch for the old
version, land the matching sdkjs change, and add the **`binary-format-break`**
label to the PR. The report is still printed.

## 2. Snapshots of the binary output

`binformat_dump.py` prints a binary file as a text tree, with record names
taken from the enums:

```text
table Style(5) @801 span=42314
  DefpPr(0) len=220
    Ind(1) Variable len=18
      Ind_Left(2) Double: 0 (i32 0)
```

The dump is lossless: every byte of the input shows up in it, with blobs over
32 bytes printed as length plus SHA-256. So any change to the bytes changes the
dump, and the diff names the record that changed. The self-tests check this by
flipping random bits. One exception: the unused part of the reserved main table
is only reported as zero or not. Readers never look at it, and the XLSY writer
leaves it uninitialised, so its bytes differ between runs and machines.

The format is not self-describing. For DOCY and XLSY, `binformat_schema.py`
reads the record nesting and scalar types out of the C++ readers
(`BinaryReaderD.cpp`, `BinaryReaderS.cpp`), so the labels follow the code with
no hand-kept schema. Where it finds nothing, the dumper falls back to
heuristics (Read1, Read2, UTF-16, raw). PPTY records are numbered but not
named.

The dumps are compared in two places:

| What | Input | Snapshots | Runs in |
|------|-------|-----------|---------|
| what x2t writes | the x2tTester inputs (`docx`/`odt`/`rtf`, `xlsx`/`ods`, `pptx`/`odp`), converted by x2ttester to `doct`/`xlst`/`pptt` | `<stem>.doct.txt` (`.xlst.txt`, `.pptt.txt`) next to the other outputs in `Test/Applications/x2tTester/out_*_snap/` | the conversion test (`conversionTest.sh`, `build.yml`) |
| the new-document templates | `Common/empty/*.bin` | `snapshots/templates/` | `run_snapshots.py templates`: `binary-format.yml` and CTest, no build needed |

The conversion test asks x2ttester for the internal format as well
(`config_*.txt`), turns each `doct`/`xlst`/`pptt` into its dump with
`binformat_dump.py`, and compares the folder with `out_*_snap` as it does for
the other outputs. So one x2ttester run, one list of inputs and one snapshot
folder cover both. A package's media files are listed by size and SHA-256 at
the end of its dump.

One dump is not compared strictly: `spread_basic.ods` → `xlst`. x2t does not
always write it the same way: sometimes it uses other column widths and adds
default page margins. This changed from run to run on the rocky9 arm64 image, and
both rocky8 images write that variant. The `xlsx` written from the same input in
the same run does not change. Until that is fixed in `OdfFile`, `unstableDumps` in
`conversionTest.sh` lists it, and a difference prints a CI warning with the diff
instead of failing.

```bash
python3 Test/BinaryFormat/binformat_dump.py path/to/Editor.bin    # or a .doct/.xlst/.pptt
python3 Test/BinaryFormat/run_snapshots.py templates
```

A changed dump shows up as a `diff` of the dump file, naming the record that
changed. If the change is intended, and sdkjs reads the new output, replace the
snapshot with the new dump and commit it with the change: for x2t, run the
conversion test locally and copy the `.doct.txt`/`.xlst.txt`/`.pptt.txt` files
from `out_*` into `out_*_snap`; for the templates, run `run_snapshots.py
templates --update`.

## 3. Round trip through real sdkjs

The snapshots only show what x2t writes. `roundtrip/roundtrip.py` also has
sdkjs read and write the format, through docbuilder. For each case, one
docbuilder script runs three passes:

| Pass | Step | Exercises |
|------|------|-----------|
| 1 | `OpenFile(source)`: x2t writes `Editor.bin`, sdkjs reads it | C++ writer, JS reader |
| | `SaveFile(pass1)`: sdkjs writes `Editor.bin`, x2t turns it into OOXML | JS writer, C++ reader |
| 2 | reopen `pass1`, save `pass2` | the same again, starting from our own output |
| 3 | reopen `pass2` | |

After each open, `roundtrip/facts.js` records structural facts through the
builder API:

- documents: element types, paragraphs, table rows, drawings, comments,
  sections, and the text (length, hash, first 120 characters);
- spreadsheets: each sheet's name, used range, values and formulas (hashed),
  comments and drawings;
- presentations: each slide's drawings and text.

For each case the check requires that:

- docbuilder succeeds and every pass writes its facts;
- the first load matches `roundtrip/expected/<case>.json`;
- the facts of pass 2 and pass 3 equal those of pass 1, so nothing is lost or
  invented by either serializer;
- `pass1` and `pass2` have the same OOXML parts, ignoring `docProps`. This
  stability check only warns unless `--stability fail` is passed. Most cases
  still warn on every run (renumbered styles, random ids), so in CI these
  warnings stay in the log, with one notice that counts them.

A failure names the case, the pass and the fact, for example
`tableRows.length: expected 2, got 1`.

The cases are the x2tTester inputs (`docx`/`odt`/`rtf`, `xlsx`/`ods`,
`pptx`/`odp`) and the `Common/empty` templates. docbuilder can't open the
internal format itself: `OpenFile` leaves the editor type unset for
`.doct`/`.xlst`/`.pptt`, and every later call fails with "file not opened". So
each template is wrapped as such a package, x2t converts it to OOXML (the C++
reader reads the committed `Editor.bin` unchanged), and that file is
round-tripped like the inputs.

The script needs docbuilder, x2t and an sdkjs build side by side. CI
(`build.yml`, server/amd64 leg) runs it inside the e2e overlay image: the
nightly DocumentServer with the freshly built core binaries.

CI builds that image in the step "Build overlay image with fresh core
binaries" and removes it at the end of the job. To build it locally from a
core build in `build/package`, save the Dockerfile written in that step as
`overlay.Dockerfile`, then:

```bash
docker pull ghcr.io/euro-office/documentserver:nightly
docker build --build-arg NIGHTLY_IMAGE=ghcr.io/euro-office/documentserver:nightly \
  -t euro-office/documentserver:e2e-core -f overlay.Dockerfile build/package
docker run --rm --user root --entrypoint python3 -v "$PWD:/core:ro" -v /tmp/rt:/out \
  euro-office/documentserver:e2e-core /core/Test/BinaryFormat/roundtrip/roundtrip.py --out /out
```

Without a core build, use `ghcr.io/euro-office/documentserver:nightly` itself
in the last command: that checks the nightly x2t instead of yours.

Every case's folder in `--out` keeps the script, the docbuilder log, the facts
and the saved files. `--out/expected/` holds the first-load facts of the run;
copy these into `roundtrip/expected/` (or rerun with `--update`) when a change
is intended. CI uploads the folder as `sdkjs-roundtrip-<sha>`. A case without
an expectation fails, and prints what it saw as a `seen:` JSON line in the log,
so a new expectation can also be taken from there.

## Self-tests

```bash
python3 -m unittest discover -s Test/BinaryFormat -p 'test_*.py'
```

With `-DEO_BUILD_TESTS=ON`, CTest runs them too, together with the template
snapshots (`binformat_selftests`, `binformat_template_snapshots`):

```bash
ctest --test-dir build -R binformat --output-on-failure
```

`test_roundtrip.py` drives `roundtrip.py` with `roundtrip/fake_docbuilder.py`, a
stand-in that parses docbuilder scripts and runs `facts.js` in node against a
mock `Api`. Those tests are skipped where node is missing.
