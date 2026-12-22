#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only
"""Builds the minimal ODT fixture of odt_style_growth.cpp; argv[1] = output dir.

lists.odt: two bulleted lists, each with its own list style whose levels set
the bullet's font, and a hyperlink with the "Internet link" text style, as
LibreOffice writes them, next to the "Hyperlink" text style an ODT saved by
x2t has. Each round trip through Editor.bin (ODT -> Editor.bin -> ODT, what
one editing session does) used to add to styles.xml one more named text style
per list level, and one more copy of the default paragraph style and of
"Internet link" (#607).

x2t needs a master page to read styles.xml, and only takes a paragraph as a
list item through its paragraph style's list style.
"""
import os
import sys
import zipfile

NS = ('xmlns:office="urn:oasis:names:tc:opendocument:xmlns:office:1.0" '
      'xmlns:style="urn:oasis:names:tc:opendocument:xmlns:style:1.0" '
      'xmlns:text="urn:oasis:names:tc:opendocument:xmlns:text:1.0" '
      'xmlns:fo="urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0" '
      'xmlns:xlink="http://www.w3.org/1999/xlink"')
LISTS = 2
LEVELS = 9


def list_style(name):
    levels = ''.join(
        f'<text:list-level-style-bullet text:level="{i}" text:bullet-char="•">'
        '<style:list-level-properties text:list-level-position-and-space-mode="label-alignment">'
        '<style:list-level-label-alignment text:label-followed-by="listtab" fo:text-indent="-0.635cm" '
        f'fo:margin-left="{1.27 * i:.2f}cm"/></style:list-level-properties>'
        '<style:text-properties fo:font-family="Symbol" style:font-charset="x-symbol"/>'
        '</text:list-level-style-bullet>'
        for i in range(1, LEVELS + 1))
    return f'<text:list-style style:name="{name}">{levels}</text:list-style>'


STYLES = (f'<?xml version="1.0" encoding="UTF-8"?><office:document-styles {NS} office:version="1.3">'
          '<office:styles>'
          '<style:default-style style:family="paragraph"><style:text-properties fo:font-size="12pt"/></style:default-style>'
          '<style:style style:name="Standard" style:family="paragraph" style:class="text"/>'
          '<style:style style:name="Hyperlink" style:family="text"/>'
          '<style:style style:name="Internet_20_link" style:display-name="Internet link" style:family="text">'
          '<style:text-properties fo:color="#000080" style:text-underline-style="solid" '
          'style:text-underline-width="auto" style:text-underline-color="font-color"/></style:style>'
          + ''.join(list_style(f'L{k}') for k in range(1, LISTS + 1)) +
          '</office:styles>'
          '<office:automatic-styles><style:page-layout style:name="pm1">'
          '<style:page-layout-properties fo:page-width="21cm" fo:page-height="29.7cm"/></style:page-layout>'
          '</office:automatic-styles>'
          '<office:master-styles><style:master-page style:name="Standard" style:page-layout-name="pm1"/>'
          '</office:master-styles></office:document-styles>')

PARAGRAPH_STYLES = ''.join(
    f'<style:style style:name="P{k}" style:family="paragraph" style:parent-style-name="Standard" '
    f'style:list-style-name="L{k}"/>'
    for k in range(1, LISTS + 1))
ITEMS = ''.join(
    f'<text:list text:style-name="L{k}">'
    + ''.join(f'<text:list-item><text:p text:style-name="P{k}">list {k} item {j}</text:p></text:list-item>'
              for j in range(1, 3))
    + '</text:list><text:p text:style-name="Standard">text</text:p>'
    for k in range(1, LISTS + 1))
CONTENT = (f'<?xml version="1.0" encoding="UTF-8"?><office:document-content {NS} office:version="1.3">'
           f'<office:automatic-styles>{PARAGRAPH_STYLES}</office:automatic-styles>'
           '<office:body><office:text>'
           '<text:p text:style-name="Standard"><text:a xlink:type="simple" xlink:href="https://example.org/" '
           'text:style-name="Internet_20_link" text:visited-style-name="Internet_20_link">link</text:a></text:p>'
           f'{ITEMS}</office:text></office:body></office:document-content>')
MANIFEST = ('<?xml version="1.0" encoding="UTF-8"?><manifest:manifest '
            'xmlns:manifest="urn:oasis:names:tc:opendocument:xmlns:manifest:1.0" manifest:version="1.3">'
            '<manifest:file-entry manifest:full-path="/" manifest:media-type="application/vnd.oasis.opendocument.text"/>'
            '<manifest:file-entry manifest:full-path="content.xml" manifest:media-type="text/xml"/>'
            '<manifest:file-entry manifest:full-path="styles.xml" manifest:media-type="text/xml"/></manifest:manifest>')

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
with zipfile.ZipFile(os.path.join(out, 'lists.odt'), 'w', zipfile.ZIP_DEFLATED) as z:
    z.writestr('mimetype', 'application/vnd.oasis.opendocument.text', compress_type=zipfile.ZIP_STORED)
    z.writestr('META-INF/manifest.xml', MANIFEST)
    z.writestr('content.xml', CONTENT)
    z.writestr('styles.xml', STYLES)
