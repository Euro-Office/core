#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only
"""Builds integer_formats.xlsx for csv_export_integer.cpp; argv[1] = output dir.

One sheet, one row per case: column A holds the case name, column B a number
with the number format of the case (a built-in id or a custom format code).
"""
import os
import sys
import zipfile
from xml.sax.saxutils import escape, quoteattr

# (case name, built-in numFmtId or custom number format, value)
CASES = [
    ('zero_up', 1, '0.6'),                     # built-in 1 = 0
    ('zero_half', 1, '2.5'),
    ('zero_negative_half', 1, '-2.5'),
    ('grouped_up', 3, '12999.7'),              # built-in 3 = #,##0
    ('grouped_half', 3, '2.5'),
    ('percent_up', 9, '0.256'),                # built-in 9 = 0%
    ('percent_whole', 9, '0.6'),
    ('unit_half', '0 "pcs"', '2.5'),
    ('unit_negative_half', '0 "pcs"', '-2.5'),
    ('whole', '0', '7'),
    ('out_of_range', '0', '1E+20'),
    ('decimals', '#,##0.00', '2.5'),           # float path, unchanged
    ('decimals_up', '#,##0.00', '0.256'),
]

customs = []
for _, fmt, _ in CASES:
    if isinstance(fmt, str) and fmt not in customs:
        customs.append(fmt)
ids = {fmt: 164 + i for i, fmt in enumerate(customs)}


def fmt_id(fmt):
    return fmt if isinstance(fmt, int) else ids[fmt]


STYLES = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
          '<styleSheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">'
          '<numFmts count="%d">%s</numFmts>'
          '<fonts count="1"><font><sz val="11"/><name val="Calibri"/></font></fonts>'
          '<fills count="1"><fill><patternFill patternType="none"/></fill></fills>'
          '<borders count="1"><border/></borders>'
          '<cellStyleXfs count="1"><xf numFmtId="0" fontId="0" fillId="0" borderId="0"/></cellStyleXfs>'
          '<cellXfs count="%d"><xf numFmtId="0" fontId="0" fillId="0" borderId="0" xfId="0"/>%s</cellXfs>'
          '</styleSheet>') % (
    len(customs), ''.join('<numFmt numFmtId="%d" formatCode=%s/>' % (ids[fmt], quoteattr(fmt)) for fmt in customs),
    len(CASES) + 1, ''.join('<xf numFmtId="%d" fontId="0" fillId="0" borderId="0" xfId="0" applyNumberFormat="1"/>'
                            % fmt_id(fmt) for _, fmt, _ in CASES))

ROWS = ''.join('<row r="%d"><c r="A%d" t="inlineStr"><is><t>%s</t></is></c><c r="B%d" s="%d"><v>%s</v></c></row>'
               % (r, r, escape(name), r, r, value) for r, (name, _, value) in enumerate(CASES, 1))
SHEET = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
         '<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetData>%s</sheetData></worksheet>'
         % ROWS)
WORKBOOK = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
            '<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" '
            'xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">'
            '<sheets><sheet name="Integer" sheetId="1" r:id="rId1"/></sheets></workbook>')
RELS = ('<?xml version="1.0" encoding="UTF-8"?>'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
        '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" '
        'Target="xl/workbook.xml"/></Relationships>')
WORKBOOK_RELS = ('<?xml version="1.0" encoding="UTF-8"?>'
                 '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
                 '<Relationship Id="rId1" '
                 'Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" '
                 'Target="worksheets/sheet1.xml"/>'
                 '<Relationship Id="rId2" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles" '
                 'Target="styles.xml"/></Relationships>')
CONTENT_TYPES = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
                 '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
                 '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
                 '<Default Extension="xml" ContentType="application/xml"/>'
                 '<Override PartName="/xl/workbook.xml" '
                 'ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>'
                 '<Override PartName="/xl/worksheets/sheet1.xml" '
                 'ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>'
                 '<Override PartName="/xl/styles.xml" '
                 'ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml"/>'
                 '</Types>')

with zipfile.ZipFile(os.path.join(sys.argv[1], 'integer_formats.xlsx'), 'w', zipfile.ZIP_DEFLATED) as z:
    for name, data in (('[Content_Types].xml', CONTENT_TYPES), ('_rels/.rels', RELS), ('xl/workbook.xml', WORKBOOK),
                       ('xl/_rels/workbook.xml.rels', WORKBOOK_RELS), ('xl/styles.xml', STYLES),
                       ('xl/worksheets/sheet1.xml', SHEET)):
        zi = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
        zi.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(zi, data)
