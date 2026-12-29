#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only
"""Builds currency_formats.xlsx for csv_export_currency.cpp; argv[1] = output dir.

One sheet, one row per case: column A holds the case name, column B a number
with the custom number format of the case.
"""
import os
import sys
import zipfile
from xml.sax.saxutils import escape, quoteattr

# (case name, custom number format, value)
CASES = [
    ('euro', '[$€-2] #,##0.00', '12.5'),             # the Euro format of Excel's currency list
    ('euro_escaped_space', '[$€-2]\\ #,##0.00', '12.5'),
    ('usd', '[$USD-409]#,##0.00', '12.5'),
    ('chf', '[$CHF-807] #,##0.00', '12.5'),
    ('sek', '[$SEK-41D] #,##0', '7'),
    ('thousands', '#,##0,', '12000'),
    ('millions', '#,##0,,', '3000000'),
    ('escaped_unit', '#,##0\\ \\h', '12'),
    ('date_escaped_dots', 'dd\\.mm\\.yyyy', '45000'),     # 2023-03-15
    ('date_locale', '[$-407]dd.mm.yyyy', '45000'),
    ('time_escaped_colon', 'hh\\:mm', '0.5'),             # 12:00
    ('quoted_comma', '0",-"', '7'),                     # German and Swiss prices: 7,-
    ('quoted_comma_large', '0",-"', '1234567'),
    ('quoted_comma_decimals', '0.00","', '1.5'),
    ('quoted_comma_date', 'dd","mm","yyyy', '45000'),
    ('date_day_month_comma', 'd, mmmm', '45000'),        # two date parts with a comma or a locale section
    ('date_day_month_quoted', 'd", "mmmm', '45000'),
    ('date_year_month_comma', 'yyyy, mmm', '45000'),
    ('date_locale_day_month', '[$-409]d", "mmmm', '45000'),
    ('date_locale_month_day', '[$-412]mmm d', '45000'),
    ('thousands_round', '#,##0,', '12999'),               # 12.999 thousands: 13, as Excel shows it
    ('thousands_half', '#,##0,', '12500'),
    ('thousands_below_one', '#,##0,', '999'),
    ('thousands_negative', '#,##0,', '-12500'),
    ('millions_round', '#,##0,,', '1500000'),
    ('integer_round', '#,##0', '12.7'),
    ('escaped_quote', '\\"#,##0,', '12345'),          # an escaped quote does not start quoted text
    ('escaped_backslash_quote', '\\\\"a"0,', '12345'),  # \\ is a backslash, the quote after it opens text
    ('many_brackets', '[' * 15000 + '0', '42'),        # unclosed [ sections: the file must not end here
    ('after_many_brackets', '0', '7'),
]

FORMATS = list(dict.fromkeys(fmt for _, fmt, _ in CASES))  # each format once, cases may share one
ids = {fmt: 164 + i for i, fmt in enumerate(FORMATS)}

STYLES = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
          '<styleSheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">'
          '<numFmts count="%d">%s</numFmts>'
          '<fonts count="1"><font><sz val="11"/><name val="Calibri"/></font></fonts>'
          '<fills count="1"><fill><patternFill patternType="none"/></fill></fills>'
          '<borders count="1"><border/></borders>'
          '<cellStyleXfs count="1"><xf numFmtId="0" fontId="0" fillId="0" borderId="0"/></cellStyleXfs>'
          '<cellXfs count="%d"><xf numFmtId="0" fontId="0" fillId="0" borderId="0" xfId="0"/>%s</cellXfs>'
          '</styleSheet>') % (
    len(FORMATS), ''.join('<numFmt numFmtId="%d" formatCode=%s/>' % (ids[fmt], quoteattr(fmt)) for fmt in FORMATS),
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
            '<sheets><sheet name="Currency" sheetId="1" r:id="rId1"/></sheets></workbook>')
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

with zipfile.ZipFile(os.path.join(sys.argv[1], 'currency_formats.xlsx'), 'w', zipfile.ZIP_DEFLATED) as z:
    for name, data in (('[Content_Types].xml', CONTENT_TYPES), ('_rels/.rels', RELS), ('xl/workbook.xml', WORKBOOK),
                       ('xl/_rels/workbook.xml.rels', WORKBOOK_RELS), ('xl/styles.xml', STYLES),
                       ('xl/worksheets/sheet1.xml', SHEET)):
        zi = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
        zi.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(zi, data)
