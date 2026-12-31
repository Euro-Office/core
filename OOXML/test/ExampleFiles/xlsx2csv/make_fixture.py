#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only
"""Builds time_formats.xlsx for csv_export_time.cpp; argv[1] = output dir.

One sheet, one row per case: column A holds the case name, column B a time
value with the number format of the case. Values are written with 17
significant digits, as Excel writes them, unless the case says otherwise.
A fourth field 'n' writes t="n" on the value cell, as openpyxl does on every
number cell; the other cells have no t, as Excel writes them.
"""
import os
import sys
import zipfile
from xml.sax.saxutils import escape, quoteattr

# (case name, number format: built-in id or custom code, value[, cell type])
CASES = [
    ('ampm_noon', 18, '0.52083333333333337'),         # 12:30
    ('ampm_midnight', 18, '2.0833333333333332E-2'),   # 00:30
    ('ampm_evening', 19, '0.875'),                    # 21:00:00
    ('ampm_morning', 19, '0.41667824074074076'),      # 10:00:01
    ('ampm_custom_noon', 'hh:mm AM/PM', '0.5'),       # 12:00
    ('clock24_noon', 20, '0.52083333333333337'),      # 12:30
    ('minsec_builtin', 45, '8.6805555555555551E-4'),  # 1 min 15 s
    ('minsec_custom', 'm:ss', '8.6805555555555551E-4'),
    ('month_date', 'mm/dd/yyyy', '45000'),            # 2023-03-15
    ('month_date_time', 'yyyy-mm-dd hh:mm:ss', '45000.520833333336'),
    ('clock_15_digits', 20, '0.520833333333333'),     # 12:30 with 15 digits, as LibreOffice writes it
    ('date_time_15_digits', 'yyyy-mm-dd hh:mm', '45000.5208333333'),
    ('clock_before_midnight', 21, '0.99999999'),      # 23:59:59.999
    ('tenths_builtin', 47, '8.7384259259259262E-4'),  # 1 min 15.5 s
    ('tenths_custom', 'mm:ss.0', '8.7384259259259262E-4'),
    ('hundredths', 'h:mm:ss.00', '4.3095486111111109E-2'),  # 1:02:03.45
    ('thousandths', 'hh:mm:ss.000', '0.50000142361111111'),  # 12:00:00.123
    ('tenths_no_carry', 'mm:ss.0', '6.9398148148148151E-4'),  # 59.96 s
    ('date_time_before_midnight', 'yyyy-mm-dd hh:mm:ss', '45000.99999999999'),  # the next day at 15 digits
    ('clock_full_day', 21, '0.9999999999999999'),     # 1 at 15 digits
    ('date_time_not_midnight', 'yyyy-mm-dd hh:mm:ss', '45000.9999999'),  # 8.64 ms before midnight
    ('seconds_two_digits', 'ss', '4.3113425925925923E-2'),     # 1:02:05
    ('seconds_one_digit', 's', '4.3113425925925923E-2'),
    ('seconds_tenths', 'ss.0', '8.7384259259259262E-4'),      # 1 min 15.5 s
    ('seconds_hundredths', 'ss.00', '4.3095486111111109E-2'),  # 1:02:03.45
    ('seconds_locale', '[$-409]ss', '4.3113425925925923E-2'),  # 1:02:05
    ('seconds_colour', '[Red]ss', '4.3113425925925923E-2'),
    ('elapsed_hours', '[h]:mm', '1.5'),                         # 36 hours
    ('elapsed_builtin', 46, '2.0006944444444443'),             # 2 days 1 min
    ('elapsed_hours_padded', '[hh]:mm:ss', '0.25'),
    ('elapsed_hours_upper', '[H]:MM', '1.5'),
    ('elapsed_minutes', '[mm]:ss', '0.25'),                    # 360 min
    ('elapsed_seconds', '[ss]', '1.0416666666666666E-2'),      # 900 s
    ('elapsed_seconds_tenths', '[ss].0', '8.7384259259259262E-4'),  # 75.5 s
    ('elapsed_hours_hundredths', '[h]:mm:ss.00', '45.75'),     # 1098 hours
    ('elapsed_negative', '[h]:mm', '-1.5'),
    ('elapsed_hours_alone', '[h]', '1.5'),
    ('elapsed_minutes_alone', '[mm]', '0.25'),
    ('elapsed_day_sum', '[h]:mm', '0.99999999999999989'),     # ten times 2:24 summed
    ('elapsed_15_digits', '[h]:mm:ss', '1.999999999999999'),  # 2 days saved with 15 digits
    ('elapsed_round_up', '[h]:mm:ss', '4.1662037037037039E-2'),  # 3599.6 s
    ('elapsed_seconds_round_up', '[ss]', '1.0423611111111111E-2'),  # 900.6 s
    ('elapsed_tenths_round_up', '[ss].0', '8.7916666666666655E-4'),  # 75.96 s
    ('elapsed_negative_zero', '[h]:mm', '-2.7755575615628914E-17'),  # 0.3-0.1-0.2
    ('elapsed_am_pm', '[h]:mm AM/PM', '1.5'),                 # 36 hours
    ('elapsed_half_second', '[h]:mm:ss', '6.36574074074074E-5'),  # 5.5 s, 15 digits
    ('elapsed_half_second_ss', '[ss]', '1.67824074074074E-4'),  # 14.5 s, 15 digits
    ('elapsed_minutes_am_pm', '[mm]:ss AM/PM', '0.75'),       # 1080 min
    ('elapsed_seconds_am_pm', '[ss] AM/PM', '0.75'),          # 64800 s
    ('seconds_huge', 'ss', '3000000000'),               # 2^31 days or more
    ('tenths_huge', 'mm:ss.0', '-3000000000'),
    ('elapsed_huge', '[h]:mm', '3000000000'),
    ('seconds_infinite', 'ss', '1E+400'),               # infinity as a double, from a broken file
    ('typed_date', 'dd-mm-yyyy', '46376', 'n'),               # 2026-12-20
    ('typed_date_iso', 'yyyy-mm-dd', '46376', 'n'),
    ('typed_date_time', 'dd-mm-yyyy hh:mm', '46376.604166666664', 'n'),  # 14:30
    ('typed_time', 'hh:mm', '0.5', 'n'),
    ('typed_elapsed', '[h]:mm', '1.5', 'n'),
    ('typed_number', '0.00', '1.5', 'n'),
]

custom = []
for case in CASES:
    fmt = case[1]
    if isinstance(fmt, str) and fmt not in custom:
        custom.append(fmt)
ids = {fmt: 164 + i for i, fmt in enumerate(custom)}
xfs = []
for case in CASES:
    fmt = case[1]
    num = ids[fmt] if isinstance(fmt, str) else fmt
    if num not in xfs:
        xfs.append(num)

STYLES = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
          '<styleSheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">'
          '<numFmts count="%d">%s</numFmts>'
          '<fonts count="1"><font><sz val="11"/><name val="Calibri"/></font></fonts>'
          '<fills count="1"><fill><patternFill patternType="none"/></fill></fills>'
          '<borders count="1"><border/></borders>'
          '<cellStyleXfs count="1"><xf numFmtId="0" fontId="0" fillId="0" borderId="0"/></cellStyleXfs>'
          '<cellXfs count="%d"><xf numFmtId="0" fontId="0" fillId="0" borderId="0" xfId="0"/>%s</cellXfs>'
          '</styleSheet>') % (
    len(custom), ''.join('<numFmt numFmtId="%d" formatCode=%s/>' % (ids[c], quoteattr(c)) for c in custom),
    len(xfs) + 1, ''.join('<xf numFmtId="%d" fontId="0" fillId="0" borderId="0" xfId="0" applyNumberFormat="1"/>' % n
                          for n in xfs))

ROWS = ''.join('<row r="%d"><c r="A%d" t="inlineStr"><is><t>%s</t></is></c><c r="B%d" s="%d"%s><v>%s</v></c></row>'
               % (r, r, escape(case[0]), r, xfs.index(ids[case[1]] if isinstance(case[1], str) else case[1]) + 1,
                  ' t="%s"' % case[3] if len(case) > 3 else '', case[2])
               for r, case in enumerate(CASES, 1))
SHEET = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
         '<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetData>%s</sheetData></worksheet>'
         % ROWS)
WORKBOOK = ('<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
            '<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" '
            'xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">'
            '<sheets><sheet name="Times" sheetId="1" r:id="rId1"/></sheets></workbook>')
RELS = ('<?xml version="1.0" encoding="UTF-8"?>'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
        '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" '
        'Target="xl/workbook.xml"/></Relationships>')
WORKBOOK_RELS = ('<?xml version="1.0" encoding="UTF-8"?>'
                 '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
                 '<Relationship Id="rId1" '
                 'Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" '
                 'Target="worksheets/sheet1.xml"/>'
                 '<Relationship Id="rId2" '
                 'Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles" '
                 'Target="styles.xml"/></Relationships>')
CONTENT_TYPES = ('<?xml version="1.0" encoding="UTF-8"?>'
                 '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
                 '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
                 '<Default Extension="xml" ContentType="application/xml"/>'
                 '<Override PartName="/xl/workbook.xml" '
                 'ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>'
                 '<Override PartName="/xl/worksheets/sheet1.xml" '
                 'ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>'
                 '<Override PartName="/xl/styles.xml" '
                 'ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml"/></Types>')

PARTS = [('[Content_Types].xml', CONTENT_TYPES), ('_rels/.rels', RELS), ('xl/workbook.xml', WORKBOOK),
         ('xl/_rels/workbook.xml.rels', WORKBOOK_RELS), ('xl/styles.xml', STYLES), ('xl/worksheets/sheet1.xml', SHEET)]

with zipfile.ZipFile(os.path.join(sys.argv[1], 'time_formats.xlsx'), 'w', zipfile.ZIP_DEFLATED) as z:
    for name, data in PARTS:
        info = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
        info.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(info, data)
