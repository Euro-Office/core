<!--
SPDX-FileCopyrightText: Euro-Office contributors
SPDX-License-Identifier: AGPL-3.0-only
-->

# core

C++ libraries and tools that read, convert and render office files. DocumentServer and the desktop editors both use them.

## Where things are

| Path | What |
|---|---|
| `X2tConverter/` | `x2t`, the converter. Its [README](X2tConverter/README.md) documents the parameter XML |
| `OOXML/`, `OdfFile/`, `MsBinaryFile/`, `RtfFile/` | Readers and writers for docx/xlsx/pptx, ODF, doc/xls/ppt and rtf |
| `PdfFile/`, `DocxRenderer/` | PDF reading and writing, PDF to docx |
| `DesktopEditor/` | Fonts, graphics and `doctrenderer`, which runs sdkjs in V8 |
| `Test/`, `Common/cfcpp/test/` | Tests and test tools |

Opening a file: x2t turns it into `Editor.bin`, which sdkjs reads. Saving goes the other way. Export to PDF runs sdkjs inside x2t, so a wrong PDF can also be an sdkjs bug.

## Build

- Standalone: `scripts/build.sh`, needs `VCPKG_ROOT`. `--tests` adds the tests, `--ccache` speeds up rebuilds
- In the [dev container](https://github.com/Euro-Office/DocumentServer/tree/main/develop), from `DocumentServer/develop`: `docker compose exec -T eo make core/x2t`

## Test

```sh
ctest --test-dir build -R cfcpp_test --output-on-failure   # one suite
ctest --test-dir build --output-on-failure                 # all
```

- [TESTING.md](TESTING.md) lists the suites and how to add one
- `feat` and `fix` PRs that change source files need a test or the `no-tests-needed` label

## Debug a conversion

In the dev container:

```sh
cd /var/www/euro-office/documentserver/server/FileConverter/bin
./x2t /tmp/in.docx /tmp/out.odt; echo $?
```

- Exit code 0 means success
- To get the files of a failed conversion, set `FileConverter.converter.errorfiles` in the server config to a folder name, they are then uploaded to the configured storage
- The packaged binaries are stripped. See "Profiling core binaries" in the [develop README](https://github.com/Euro-Office/DocumentServer/blob/main/develop/README.md) for symbols, and install `gdb` with `apt-get`

## Known traps

- `Editor.bin` enum values are only ever appended, never changed or reused. sdkjs has the same values, so format changes need a PR in both repos. See [Test/BinaryFormat](Test/BinaryFormat/README.md)
- x2t caches the compiled sdkjs in `sdk-all.cache` and only writes it when it is missing. Delete it after replacing sdkjs files by hand, or x2t may run the old code

## Contributing

- Follow the [contribution guidelines](https://github.com/Euro-Office/.github/blob/main/CONTRIBUTING.md) and the [AI Contribution Policy](https://github.com/Euro-Office/.github/blob/main/AI_POLICY.md)
- Changed upstream files keep their header and get our notice after it. New files get only the two SPDX lines
