#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only
"""Generate minimal OOXML (.docx) chart fixtures for docx2odt_chart_export.cpp.

Usage: make_chart_fixtures.py [output_dir]
Defaults to the directory containing this script.
"""

import io
import sys
import zipfile
from pathlib import Path

ZIP_DATE = (2026, 1, 1, 0, 0, 0)

CONTENT_TYPES_TMPL = """<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
  <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
  <Default Extension="xml" ContentType="application/xml"/>
  <Default Extension="xlsx" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"/>
  <Override PartName="/word/document.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml"/>
{chart_overrides}
</Types>
"""

ROOT_RELS = """<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
  <Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="word/document.xml"/>
</Relationships>
"""

DOC_TMPL = """<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<w:document xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main"
            xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships"
            xmlns:wp="http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing"
            xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main"
            xmlns:c="http://schemas.openxmlformats.org/drawingml/2006/chart">
  <w:body>
{paragraphs}
    <w:sectPr>
      <w:pgSz w:w="11906" w:h="16838"/>
      <w:pgMar w:top="1440" w:right="1440" w:bottom="1440" w:left="1440"/>
    </w:sectPr>
  </w:body>
</w:document>
"""

CHART_PARA_TMPL = """    <w:p>
      <w:r>
        <w:drawing>
          <wp:inline distT="0" distB="0" distL="0" distR="0">
            <wp:extent cx="{cx}" cy="{cy}"/>
            <wp:docPr id="{doc_id}" name="Chart {doc_id}"/>
            <a:graphic>
              <a:graphicData uri="http://schemas.openxmlformats.org/drawingml/2006/chart">
                <c:chart r:id="rId{doc_id}"/>
              </a:graphicData>
            </a:graphic>
          </wp:inline>
        </w:drawing>
      </w:r>
    </w:p>"""

DOC_RELS_TMPL = """<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
{rels}
</Relationships>
"""


def write_zip_entry(zf: zipfile.ZipFile, name: str, data: str | bytes):
    zi = zipfile.ZipInfo(name, ZIP_DATE)
    zi.compress_type = zipfile.ZIP_DEFLATED
    zf.writestr(zi, data.encode("utf-8") if isinstance(data, str) else data)


def make_docx(path: Path, charts: list[tuple[str, bytes | None]]):
    chart_overrides = []
    paragraphs = []
    doc_rels = []
    extra_parts: list[tuple[str, bytes]] = []

    for idx, (chart_xml, xlsx_bytes) in enumerate(charts, 1):
        chart_overrides.append(
            f'  <Override PartName="/word/charts/chart{idx}.xml" '
            'ContentType="application/vnd.openxmlformats-officedocument.drawingml.chart+xml"/>'
        )
        paragraphs.append(CHART_PARA_TMPL.format(doc_id=idx, cx=6480000, cy=3240000))
        doc_rels.append(
            f'  <Relationship Id="rId{idx}" '
            'Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/chart" '
            f'Target="charts/chart{idx}.xml"/>'
        )
        extra_parts.append((f"word/charts/chart{idx}.xml", chart_xml.encode("utf-8")))
        if xlsx_bytes is not None:
            extra_parts.append((f"word/embeddings/Microsoft_Excel_Worksheet{idx}.xlsx", xlsx_bytes))
            chart_rels = (
                '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n'
                '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">\n'
                '  <Relationship Id="rId1" '
                'Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/package" '
                f'Target="../embeddings/Microsoft_Excel_Worksheet{idx}.xlsx"/>\n'
                '</Relationships>\n'
            )
            extra_parts.append((f"word/charts/_rels/chart{idx}.xml.rels", chart_rels.encode("utf-8")))

    path.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        write_zip_entry(
            zf,
            "[Content_Types].xml",
            CONTENT_TYPES_TMPL.format(chart_overrides="\n".join(chart_overrides)),
        )
        write_zip_entry(zf, "_rels/.rels", ROOT_RELS)
        write_zip_entry(zf, "word/document.xml", DOC_TMPL.format(paragraphs="\n".join(paragraphs)))
        write_zip_entry(zf, "word/_rels/document.xml.rels", DOC_RELS_TMPL.format(rels="\n".join(doc_rels)))
        for name, data in extra_parts:
            write_zip_entry(zf, name, data)


def num_cache_xml(values: list[str | None]) -> str:
    pts = [f'<c:pt idx="{i}"><c:v>{v}</c:v></c:pt>' for i, v in enumerate(values) if v is not None]
    return (
        "<c:numCache>"
        "<c:formatCode>General</c:formatCode>"
        f'<c:ptCount val="{len(values)}"/>'
        + "".join(pts)
        + "</c:numCache>"
    )


def str_cache_xml(values: list[str]) -> str:
    pts = [f'<c:pt idx="{i}"><c:v>{v}</c:v></c:pt>' for i, v in enumerate(values)]
    return f'<c:strCache><c:ptCount val="{len(values)}"/>' + "".join(pts) + "</c:strCache>"


def make_minimal_xlsx(rows: list[list[tuple[str, str | None]]]) -> bytes:
    buf = io.BytesIO()
    row_xmls = []
    for r_idx, row in enumerate(rows, 1):
        cells = [f'<c r="{col}{r_idx}"><v>{val}</v></c>' for col, val in row if val is not None]
        row_xmls.append(f'<row r="{r_idx}">{"".join(cells)}</row>')

    sheet_xml = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">'
        "<sheetData>" + "".join(row_xmls) + "</sheetData></worksheet>"
    )
    wb_xml = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" '
        'xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">'
        '<sheets><sheet name="Sheet1" sheetId="1" r:id="rId1"/></sheets></workbook>'
    )
    wb_rels = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
        '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/>'
        "</Relationships>"
    )
    root_rels = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
        '<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="xl/workbook.xml"/>'
        "</Relationships>"
    )
    ct_xml = (
        '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>'
        '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
        '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
        '<Default Extension="xml" ContentType="application/xml"/>'
        '<Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/>'
        '<Override PartName="/xl/worksheets/sheet1.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/>'
        "</Types>"
    )
    with zipfile.ZipFile(buf, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        write_zip_entry(zf, "[Content_Types].xml", ct_xml)
        write_zip_entry(zf, "_rels/.rels", root_rels)
        write_zip_entry(zf, "xl/workbook.xml", wb_xml)
        write_zip_entry(zf, "xl/_rels/workbook.xml.rels", wb_rels)
        write_zip_entry(zf, "xl/worksheets/sheet1.xml", sheet_xml)
    return buf.getvalue()


def scatter_iv_chart_xml() -> str:
    x_vals = [f"{0.97 + i * 0.5:.2f}" for i in range(15)]
    y_vals = [f"{191.1 - i * 11.5:.1f}" for i in range(15)]
    return f"""<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<c:chartSpace xmlns:c="http://schemas.openxmlformats.org/drawingml/2006/chart"
              xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main"
              xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
  <c:chart>
    <c:plotArea>
      <c:layout>
        <c:manualLayout>
          <c:xMode val="edge"/>
          <c:yMode val="edge"/>
          <c:x val="0.13"/>
          <c:y val="0.03"/>
          <c:w val="0.82"/>
          <c:h val="0.78"/>
        </c:manualLayout>
      </c:layout>
      <c:scatterChart>
        <c:scatterStyle val="lineMarker"/>
        <c:varyColors val="0"/>
        <c:ser>
          <c:idx val="0"/>
          <c:order val="0"/>
          <c:tx>
            <c:strRef>
              <c:f>Sheet1!$B$1</c:f>
              {str_cache_xml(["I(mA)"])}
            </c:strRef>
          </c:tx>
          <c:marker><c:symbol val="circle"/><c:size val="5"/></c:marker>
          <c:xVal>
            <c:numRef>
              <c:f>Sheet1!$A$2:$A$16</c:f>
              {num_cache_xml(x_vals)}
            </c:numRef>
          </c:xVal>
          <c:yVal>
            <c:numRef>
              <c:f>Sheet1!$B$2:$B$16</c:f>
              {num_cache_xml(y_vals)}
            </c:numRef>
          </c:yVal>
        </c:ser>
        <c:axId val="1001"/>
        <c:axId val="1002"/>
      </c:scatterChart>
      <c:valAx>
        <c:axId val="1001"/>
        <c:scaling><c:orientation val="minMax"/></c:scaling>
        <c:delete val="0"/>
        <c:axPos val="b"/>
        <c:title>
          <c:tx><c:rich><a:bodyPr/><a:lstStyle/><a:p><a:r><a:t>V(Volt)</a:t></a:r></a:p></c:rich></c:tx>
          <c:layout>
            <c:manualLayout>
              <c:x val="-0.048"/>
              <c:y val="0.034"/>
            </c:manualLayout>
          </c:layout>
        </c:title>
        <c:tickLblPos val="nextTo"/>
        <c:crossAx val="1002"/>
        <c:crosses val="autoZero"/>
      </c:valAx>
      <c:valAx>
        <c:axId val="1002"/>
        <c:scaling><c:orientation val="minMax"/></c:scaling>
        <c:delete val="0"/>
        <c:axPos val="l"/>
        <c:majorGridlines/>
        <c:title>
          <c:tx><c:rich><a:bodyPr/><a:lstStyle/><a:p><a:r><a:t>I(mA)</a:t></a:r></a:p></c:rich></c:tx>
          <c:layout>
            <c:manualLayout>
              <c:xMode val="factor"/>
              <c:yMode val="factor"/>
              <c:x val="-0.028"/>
              <c:y val="-0.006"/>
            </c:manualLayout>
          </c:layout>
        </c:title>
        <c:tickLblPos val="nextTo"/>
        <c:crossAx val="1001"/>
        <c:crosses val="autoZero"/>
      </c:valAx>
    </c:plotArea>
    <c:dispBlanksAs val="gap"/>
  </c:chart>
</c:chartSpace>
"""


def scatter_pv_chart_xml(with_external_data: bool = False) -> str:
    x_vals = [f"{i * 0.5:.1f}" for i in range(17)]
    y_vals = [f"{round((i * 0.5) * max(0.0, 8.0 - i * 0.5) * 0.05, 4)}" for i in range(17)]
    ext = '<c:externalData r:id="rId1"/>' if with_external_data else ""
    return f"""<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<c:chartSpace xmlns:c="http://schemas.openxmlformats.org/drawingml/2006/chart"
              xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main"
              xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
  <c:chart>
    <c:plotArea>
      <c:layout>
        <c:manualLayout>
          <c:xMode val="edge"/>
          <c:yMode val="edge"/>
          <c:x val="0.14"/>
          <c:y val="0.04"/>
          <c:w val="0.82"/>
          <c:h val="0.76"/>
        </c:manualLayout>
      </c:layout>
      <c:scatterChart>
        <c:scatterStyle val="lineMarker"/>
        <c:varyColors val="0"/>
        <c:ser>
          <c:idx val="0"/>
          <c:order val="0"/>
          <c:marker><c:symbol val="diamond"/><c:size val="5"/></c:marker>
          <c:xVal>
            <c:numRef>
              <c:f>Sheet1!$A$1:$A$17</c:f>
              {num_cache_xml(x_vals)}
            </c:numRef>
          </c:xVal>
          <c:yVal>
            <c:numRef>
              <c:f>Sheet1!$C$1:$C$17</c:f>
              {num_cache_xml(y_vals)}
            </c:numRef>
          </c:yVal>
        </c:ser>
        <c:axId val="2001"/>
        <c:axId val="2002"/>
      </c:scatterChart>
      <c:valAx>
        <c:axId val="2001"/>
        <c:scaling><c:orientation val="minMax"/></c:scaling>
        <c:delete val="0"/>
        <c:axPos val="b"/>
        <c:title>
          <c:tx><c:rich><a:bodyPr/><a:lstStyle/><a:p><a:r><a:t>V(volt)</a:t></a:r></a:p></c:rich></c:tx>
        </c:title>
        <c:tickLblPos val="nextTo"/>
        <c:crossAx val="2002"/>
        <c:crosses val="autoZero"/>
      </c:valAx>
      <c:valAx>
        <c:axId val="2002"/>
        <c:scaling><c:orientation val="minMax"/></c:scaling>
        <c:delete val="0"/>
        <c:axPos val="l"/>
        <c:majorGridlines/>
        <c:title>
          <c:tx><c:rich><a:bodyPr/><a:lstStyle/><a:p><a:r><a:t>P(W)</a:t></a:r></a:p></c:rich></c:tx>
          <c:layout>
            <c:manualLayout>
              <c:x val="-0.047"/>
              <c:y val="-0.043"/>
            </c:manualLayout>
          </c:layout>
        </c:title>
        <c:tickLblPos val="nextTo"/>
        <c:crossAx val="2001"/>
        <c:crosses val="autoZero"/>
      </c:valAx>
    </c:plotArea>
    <c:dispBlanksAs val="zero"/>
  </c:chart>
  {ext}
</c:chartSpace>
"""


def scatter_multi_series_chart_xml() -> str:
    return f"""<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<c:chartSpace xmlns:c="http://schemas.openxmlformats.org/drawingml/2006/chart"
              xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main"
              xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
  <c:chart>
    <c:title>
      <c:tx><c:rich><a:bodyPr/><a:lstStyle/><a:p><a:r><a:t>Multi-Series Scatter</a:t></a:r></a:p></c:rich></c:tx>
      <c:layout>
        <c:manualLayout>
          <c:xMode val="edge"/>
          <c:yMode val="edge"/>
          <c:x val="0.35"/>
          <c:y val="0.02"/>
        </c:manualLayout>
      </c:layout>
    </c:title>
    <c:plotArea>
      <c:scatterChart>
        <c:scatterStyle val="lineMarker"/>
        <c:varyColors val="0"/>
        <c:ser>
          <c:idx val="0"/>
          <c:order val="0"/>
          <c:tx><c:v>Alpha</c:v></c:tx>
          <c:marker><c:symbol val="circle"/></c:marker>
          <c:xVal>
            <c:numRef>
              <c:f>Sheet1!$A$1:$A$5</c:f>
              {num_cache_xml(["1", "2", "3", "4", "5"])}
            </c:numRef>
          </c:xVal>
          <c:yVal>
            <c:numRef>
              <c:f>Sheet1!$B$1:$B$5</c:f>
              {num_cache_xml(["2", "4", "6", "8", "10"])}
            </c:numRef>
          </c:yVal>
        </c:ser>
        <c:ser>
          <c:idx val="1"/>
          <c:order val="1"/>
          <c:tx>
            <c:strRef>
              <c:f>Sheet1!$E$1</c:f>
              {str_cache_xml(["Beta &amp; &lt;2&gt;"])}
            </c:strRef>
          </c:tx>
          <c:marker><c:symbol val="square"/></c:marker>
          <c:xVal>
            <c:numRef>
              <c:f>Sheet1!$D$2:$D$5</c:f>
              {num_cache_xml(["1.5", "2.5", "3.5", "4.5"])}
            </c:numRef>
          </c:xVal>
          <c:yVal>
            <c:numRef>
              <c:f>Sheet1!$E$2:$E$5</c:f>
              {num_cache_xml(["9", "7", "5", "3"])}
            </c:numRef>
          </c:yVal>
        </c:ser>
        <c:ser>
          <c:idx val="2"/>
          <c:order val="2"/>
          <c:tx>
            <c:strRef>
              <c:f>Sheet1!$C$1</c:f>
              {str_cache_xml(["Gamma"])}
            </c:strRef>
          </c:tx>
          <c:xVal>
            <c:numRef>
              <c:f>Sheet1!$A$1:$A$5</c:f>
              {num_cache_xml(["1", "2", "3", "4", "5"])}
            </c:numRef>
          </c:xVal>
          <c:yVal>
            <c:numRef>
              <c:f>Sheet1!$C$2:$C$6</c:f>
              {num_cache_xml(["1", "3", "5", "7", "9"])}
            </c:numRef>
          </c:yVal>
        </c:ser>
        <c:axId val="3001"/>
        <c:axId val="3002"/>
      </c:scatterChart>
      <c:valAx>
        <c:axId val="3001"/>
        <c:scaling><c:orientation val="minMax"/></c:scaling>
        <c:delete val="0"/>
        <c:axPos val="b"/>
        <c:tickLblPos val="nextTo"/>
        <c:crossAx val="3002"/>
        <c:crosses val="autoZero"/>
      </c:valAx>
      <c:valAx>
        <c:axId val="3002"/>
        <c:scaling><c:orientation val="minMax"/></c:scaling>
        <c:delete val="0"/>
        <c:axPos val="l"/>
        <c:tickLblPos val="nextTo"/>
        <c:crossAx val="3001"/>
        <c:crosses val="autoZero"/>
      </c:valAx>
    </c:plotArea>
    <c:dispBlanksAs val="span"/>
  </c:chart>
</c:chartSpace>
"""


def bar_row1_chart_xml() -> str:
    return f"""<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<c:chartSpace xmlns:c="http://schemas.openxmlformats.org/drawingml/2006/chart"
              xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main"
              xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
  <c:chart>
    <c:plotArea>
      <c:barChart>
        <c:barDir val="col"/>
        <c:grouping val="clustered"/>
        <c:ser>
          <c:idx val="0"/>
          <c:order val="0"/>
          <c:cat>
            <c:strRef>
              <c:f>Sheet1!$A$1:$A$4</c:f>
              {str_cache_xml(["Q1", "Q2", "Q3", "Q4"])}
            </c:strRef>
          </c:cat>
          <c:val>
            <c:numRef>
              <c:f>Sheet1!$B$1:$B$4</c:f>
              {num_cache_xml(["10", "25", "18", "32"])}
            </c:numRef>
          </c:val>
        </c:ser>
        <c:axId val="4001"/>
        <c:axId val="4002"/>
      </c:barChart>
      <c:catAx>
        <c:axId val="4001"/>
        <c:scaling><c:orientation val="minMax"/></c:scaling>
        <c:delete val="0"/>
        <c:axPos val="b"/>
        <c:majorGridlines/>
        <c:tickLblPos val="nextTo"/>
        <c:crossAx val="4002"/>
        <c:crosses val="autoZero"/>
      </c:catAx>
      <c:valAx>
        <c:axId val="4002"/>
        <c:scaling><c:orientation val="minMax"/></c:scaling>
        <c:delete val="0"/>
        <c:axPos val="l"/>
        <c:tickLblPos val="nextTo"/>
        <c:crossAx val="4001"/>
        <c:crosses val="autoZero"/>
      </c:valAx>
    </c:plotArea>
    <c:dispBlanksAs val="gap"/>
  </c:chart>
</c:chartSpace>
"""


def scatter_sparse_large_ptcount_xml() -> str:
    """Sparse cache indices with a huge declared ptCount (999999) and an
    out-of-bounds idx >= ptCount on a second series."""
    return """<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<c:chartSpace xmlns:c="http://schemas.openxmlformats.org/drawingml/2006/chart"
              xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main"
              xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
  <c:chart>
    <c:plotArea>
      <c:scatterChart>
        <c:scatterStyle val="lineMarker"/>
        <c:varyColors val="0"/>
        <c:ser>
          <c:idx val="0"/>
          <c:order val="0"/>
          <c:tx><c:v>Sparse</c:v></c:tx>
          <c:xVal>
            <c:numRef>
              <c:f>Sheet1!$A$2:$A$7</c:f>
              <c:numCache>
                <c:formatCode>General</c:formatCode>
                <c:ptCount val="999999"/>
                <c:pt idx="0"><c:v>1.5</c:v></c:pt>
                <c:pt idx="5"><c:v>6.5</c:v></c:pt>
              </c:numCache>
            </c:numRef>
          </c:xVal>
          <c:yVal>
            <c:numRef>
              <c:f>Sheet1!$B$2:$B$7</c:f>
              <c:numCache>
                <c:formatCode>General</c:formatCode>
                <c:ptCount val="999999"/>
                <c:pt idx="0"><c:v>10.25</c:v></c:pt>
                <c:pt idx="5"><c:v>20.75</c:v></c:pt>
              </c:numCache>
            </c:numRef>
          </c:yVal>
        </c:ser>
        <c:ser>
          <c:idx val="1"/>
          <c:order val="1"/>
          <c:tx><c:v>Bounded</c:v></c:tx>
          <c:xVal>
            <c:numRef>
              <c:f>Sheet1!$C$2:$C$3</c:f>
              <c:numCache>
                <c:formatCode>General</c:formatCode>
                <c:ptCount val="2"/>
                <c:pt idx="0"><c:v>2</c:v></c:pt>
                <c:pt idx="1"><c:v>4</c:v></c:pt>
                <c:pt idx="50000"><c:v>999</c:v></c:pt>
              </c:numCache>
            </c:numRef>
          </c:xVal>
          <c:yVal>
            <c:numRef>
              <c:f>Sheet1!$D$2:$D$3</c:f>
              <c:numCache>
                <c:formatCode>General</c:formatCode>
                <c:ptCount val="2"/>
                <c:pt idx="0"><c:v>3</c:v></c:pt>
                <c:pt idx="1"><c:v>7</c:v></c:pt>
                <c:pt idx="50000"><c:v>999</c:v></c:pt>
              </c:numCache>
            </c:numRef>
          </c:yVal>
        </c:ser>
        <c:axId val="5001"/>
        <c:axId val="5002"/>
      </c:scatterChart>
      <c:valAx>
        <c:axId val="5001"/>
        <c:scaling><c:orientation val="minMax"/></c:scaling>
        <c:delete val="0"/>
        <c:axPos val="b"/>
        <c:tickLblPos val="nextTo"/>
        <c:crossAx val="5002"/>
        <c:crosses val="autoZero"/>
      </c:valAx>
      <c:valAx>
        <c:axId val="5002"/>
        <c:scaling><c:orientation val="minMax"/></c:scaling>
        <c:delete val="0"/>
        <c:axPos val="l"/>
        <c:tickLblPos val="nextTo"/>
        <c:crossAx val="5001"/>
        <c:crosses val="autoZero"/>
      </c:valAx>
    </c:plotArea>
    <c:dispBlanksAs val="gap"/>
  </c:chart>
</c:chartSpace>
"""


def scatter_numlit_xml() -> str:
    """Scatter chart using literal numLit X and Y arrays without formulas."""
    return """<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<c:chartSpace xmlns:c="http://schemas.openxmlformats.org/drawingml/2006/chart"
              xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main"
              xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
  <c:chart>
    <c:plotArea>
      <c:scatterChart>
        <c:scatterStyle val="lineMarker"/>
        <c:varyColors val="0"/>
        <c:ser>
          <c:idx val="0"/>
          <c:order val="0"/>
          <c:tx><c:v>LiteralXY</c:v></c:tx>
          <c:xVal>
            <c:numLit>
              <c:formatCode>General</c:formatCode>
              <c:ptCount val="3"/>
              <c:pt idx="0"><c:v>0.25</c:v></c:pt>
              <c:pt idx="1"><c:v>1.75</c:v></c:pt>
              <c:pt idx="2"><c:v>3.5</c:v></c:pt>
            </c:numLit>
          </c:xVal>
          <c:yVal>
            <c:numLit>
              <c:formatCode>General</c:formatCode>
              <c:ptCount val="3"/>
              <c:pt idx="0"><c:v>4.5</c:v></c:pt>
              <c:pt idx="1"><c:v>8.25</c:v></c:pt>
              <c:pt idx="2"><c:v>12.75</c:v></c:pt>
            </c:numLit>
          </c:yVal>
        </c:ser>
        <c:axId val="6001"/>
        <c:axId val="6002"/>
      </c:scatterChart>
      <c:valAx>
        <c:axId val="6001"/>
        <c:scaling><c:orientation val="minMax"/></c:scaling>
        <c:delete val="0"/>
        <c:axPos val="b"/>
        <c:tickLblPos val="nextTo"/>
        <c:crossAx val="6002"/>
        <c:crosses val="autoZero"/>
      </c:valAx>
      <c:valAx>
        <c:axId val="6002"/>
        <c:scaling><c:orientation val="minMax"/></c:scaling>
        <c:delete val="0"/>
        <c:axPos val="l"/>
        <c:tickLblPos val="nextTo"/>
        <c:crossAx val="6001"/>
        <c:crosses val="autoZero"/>
      </c:valAx>
    </c:plotArea>
    <c:dispBlanksAs val="gap"/>
  </c:chart>
</c:chartSpace>
"""


def main():
    out_dir = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent
    out_dir.mkdir(parents=True, exist_ok=True)

    make_docx(
        out_dir / "chart_scatter_header_and_row1.docx",
        [
            (scatter_iv_chart_xml(), None),
            (scatter_pv_chart_xml(with_external_data=False), None),
        ],
    )
    make_docx(
        out_dir / "chart_scatter_multi_series.docx",
        [(scatter_multi_series_chart_xml(), None)],
    )

    x_vals = [f"{i * 0.5:.1f}" for i in range(17)]
    y_vals = [f"{round((i * 0.5) * max(0.0, 8.0 - i * 0.5) * 0.05, 4)}" for i in range(17)]
    xlsx_rows = [[("A", x), ("C", y)] for x, y in zip(x_vals, y_vals)]
    make_docx(
        out_dir / "chart_scatter_row1_external_data.docx",
        [(scatter_pv_chart_xml(with_external_data=True), make_minimal_xlsx(xlsx_rows))],
    )

    make_docx(
        out_dir / "chart_bar_row1_categories.docx",
        [(bar_row1_chart_xml(), None)],
    )

    make_docx(
        out_dir / "chart_scatter_sparse_and_numlit.docx",
        [
            (scatter_sparse_large_ptcount_xml(), None),
            (scatter_numlit_xml(), None),
        ],
    )


if __name__ == "__main__":
    main()
