# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only
import unittest

import check_hardening

HEADER = """ELF Header:
  Magic:   7f 45 4c 46 02 01 01 00 00 00 00 00 00 00 00 00
  Class:                             ELF64
  Type:                              {type}
  Machine:                           Advanced Micro Devices X86-64
"""

INTERP = """  INTERP         0x000318 0x0000000000000318 0x0000000000000318 0x00001c 0x00001c R   0x1
      [Requesting program interpreter: /lib64/ld-linux-x86-64.so.2]
"""

PROGRAM_HEADERS = """
Program Headers:
  Type           Offset   VirtAddr           PhysAddr           FileSiz  MemSiz   Flg Align
  PHDR           0x000040 0x0000000000000040 0x0000000000000040 0x0002d8 0x0002d8 R   0x8
{interp}  LOAD           0x000000 0x0000000000000000 0x0000000000000000 0x0008f8 0x0008f8 R   0x1000
  LOAD           0x001000 0x0000000000001000 0x0000000000001000 0x0001f5 0x0001f5 R E 0x1000
  DYNAMIC        0x002dc8 0x0000000000003dc8 0x0000000000003dc8 0x0001f0 0x0001f0 RW  0x8
  GNU_STACK      0x000000 0x0000000000000000 0x0000000000000000 0x000000 0x000000 {stack} 0x10
{relro}
 Section to Segment mapping:
  Segment Sections...
   00
"""

RELRO = "  GNU_RELRO      0x002db8 0x0000000000003db8 0x0000000000003db8 0x000248 0x000248 R   0x1\n"

DYNAMIC = """
Dynamic section at offset 0x2dc8 contains 27 entries:
  Tag        Type                         Name/Value
 0x0000000000000001 (NEEDED)             Shared library: [libx2tlib.so]
 0x000000000000001d (RUNPATH)            Library runpath: [$ORIGIN:$ORIGIN/system]
{flags} 0x0000000000000000 (NULL)               0x0
"""

NOW = """ 0x000000000000001e (FLAGS)              BIND_NOW
 0x000000006ffffffb (FLAGS_1)            Flags: NOW {pie}
"""

SYMBOLS = """
Symbol table '.dynsym' contains 4 entries:
   Num:    Value          Size Type    Bind   Vis      Ndx Name
     0: 0000000000000000     0 NOTYPE  LOCAL  DEFAULT  UND
     1: 0000000000000000     0 FUNC    GLOBAL DEFAULT  UND memcpy@GLIBC_2.14 (2)
{symbols}"""

CANARY = "     2: 0000000000000000     0 FUNC    GLOBAL DEFAULT  UND __stack_chk_fail@GLIBC_2.4 (3)\n"
FORTIFY = "     3: 0000000000000000     0 FUNC    GLOBAL DEFAULT  UND __memcpy_chk@GLIBC_2.3.4 (4)\n"
# aarch64 glibc reads the canary from a global variable
ARM_GUARD = "     2: 0000000000000000     0 OBJECT  GLOBAL DEFAULT  UND __stack_chk_guard@GLIBC_2.17 (3)\n"


def readelf(executable=True, pie=True, relro=True, now=True, stack="RW ", symbols=CANARY + FORTIFY):
    if not executable:
        elf_type = "DYN (Shared object file)"
    else:
        elf_type = "DYN (Position-Independent Executable file)" if pie else "EXEC (Executable file)"
    return (
        HEADER.format(type=elf_type)
        + PROGRAM_HEADERS.format(interp=INTERP if executable else "", stack=stack, relro=RELRO if relro else "")
        + DYNAMIC.format(flags=NOW.format(pie="PIE" if pie and executable else "") if now else "")
        + SYMBOLS.format(symbols=symbols)
    )


class CheckHardeningTest(unittest.TestCase):
    def test_hardened_binaries_pass(self):
        self.assertEqual(check_hardening.problems("x2t", readelf()), [])
        self.assertEqual(check_hardening.problems("libx2tlib.so", readelf(executable=False)), [])

    def test_unhardened_executable_fails_on_every_point(self):
        output = readelf(pie=False, relro=False, now=False, stack="RWE", symbols="")
        self.assertEqual(
            check_hardening.problems("x2t", output),
            ["not PIE (ELF type EXEC)", "no GNU_RELRO segment", "no BIND_NOW (partial RELRO only)", "executable stack"],
        )

    def test_old_readelf_pie_needs_the_flag(self):
        # binutils before 2.37 print PIE executables as "DYN (Shared object file)"
        output = readelf().replace("DYN (Position-Independent Executable file)", "DYN (Shared object file)")
        self.assertEqual(check_hardening.problems("x2t", output), [])
        output = output.replace("Flags: NOW PIE", "Flags: NOW")
        self.assertEqual(check_hardening.problems("x2t", output), ["executable without the PIE flag"])

    def test_partial_relro_fails(self):
        self.assertEqual(
            check_hardening.problems("libkernel.so", readelf(executable=False, now=False)),
            ["no BIND_NOW (partial RELRO only)"],
        )

    def test_canary_and_fortify_only_required_in_named_libraries(self):
        unprotected = readelf(executable=False, symbols="")
        self.assertEqual(check_hardening.problems("libUnicodeConverter.so", unprotected), [])
        self.assertEqual(
            check_hardening.problems("libkernel.so.1", unprotected),
            ["no stack protector symbol (__stack_chk_fail)"],
        )
        self.assertEqual(
            check_hardening.problems("libx2tlib.so", readelf(executable=False, symbols=CANARY)),
            ["no fortified libc call (__*_chk)"],
        )

    def test_aarch64_canary_guard_counts(self):
        self.assertEqual(check_hardening.problems("libkernel.so", readelf(executable=False, symbols=ARM_GUARD)), [])

    def test_missing_path_fails(self):
        self.assertEqual(check_hardening.main(["/nonexistent/package/tools"]), 1)

    def test_prebuilt_icu_is_skipped(self):
        self.assertTrue(check_hardening.skipped("libicuuc.so.74"))
        self.assertFalse(check_hardening.skipped("libkernel.so"))


if __name__ == "__main__":
    unittest.main()
