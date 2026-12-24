#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only
"""Builds colour_condition_formats.xlsx for csv_export_colour.cpp; argv[1] = output dir.

One sheet, one row per case: column A holds the case name, column B a number
with the custom number format of the case.
"""
import os
import sys
import zipfile
from xml.sax.saxutils import escape, quoteattr

# (case name, custom number format, value)
CASES = [
    ('red_decimals', '[Red]0.00', '1.5'),
    ('colour_index', '[Color 10]0.0', '1.5'),
    ('colour_upper_case', '[BLUE]0.00', '2.25'),
    ('condition', '[>=0]0.00', '1.5'),
    ('colour_and_condition', '[Red][<100]0.00;0.00', '1.5'),
    ('red_time', '[Red]hh:mm', '0.75'),
    ('green_date', '[Green]dd/mm/yyyy', '45000.5'),
    ('colour_locale_time', '[Red][$-409]hh:mm', '0.75'),
    ('quoted_bracket', '"[Red]"0.00', '1.5'),    # quoted literal text, kept
    ('escaped_bracket', r'\[Red]0.00', '1.5'),   # escaped bracket, kept
    ('plain_decimals', '0.00', '1.5'),           # no bracket, unchanged
    ('plain_time', 'hh:mm', '0.75'),
]

customs = []
for _, fmt, _ in CASES:
    if fmt not in customs:
        customs.append(fmt)
ids = {fmt: 164 + i for i, fmt in enumerate(customs)}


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
                            % ids[fmt] for _, fmt, _ in CASES))

ROWS = ''.join('<row r="%d"><c r="A%d" t="inlineStr"><is><t>%s</t></is></c><c r="B%d" s="%d"><v>%s</v></c></row>'
               % (r, r, escape(name), r, r, value) for r, (name, _, value) in enumerate(CASES, 1))
SHEET = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
         '<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetData>%s</sheetData></worksheet>'
         % ROWS)
WORKBOOK = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
            '<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" '
            'xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">'
            '<sheets><sheet name="Colour" sheetId="1" r:id="rId1"/></sheets></workbook>')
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

with zipfile.ZipFile(os.path.join(sys.argv[1], 'colour_condition_formats.xlsx'), 'w', zipfile.ZIP_DEFLATED) as z:
    for name, data in (('[Content_Types].xml', CONTENT_TYPES), ('_rels/.rels', RELS), ('xl/workbook.xml', WORKBOOK),
                       ('xl/_rels/workbook.xml.rels', WORKBOOK_RELS), ('xl/styles.xml', STYLES),
                       ('xl/worksheets/sheet1.xml', SHEET)):
        zi = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
        zi.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(zi, data)
