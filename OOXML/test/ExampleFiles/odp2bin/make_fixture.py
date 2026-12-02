#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only
"""Builds the minimal ODP fixtures of odp_notes_master.cpp; argv[1] = output dir.

notes-bareframe.odp: one slide with speaker notes (<presentation:notes> in the
<draw:page>), but a <style:master-page> without <presentation:notes>, so the
document has no notes master. Calligra/KOffice Stage writes such files.
notesmaster-bareframe.odp: the same with a notes master.
"""
import os
import sys
import zipfile

NS = ('xmlns:office="urn:oasis:names:tc:opendocument:xmlns:office:1.0" '
      'xmlns:style="urn:oasis:names:tc:opendocument:xmlns:style:1.0" '
      'xmlns:text="urn:oasis:names:tc:opendocument:xmlns:text:1.0" '
      'xmlns:draw="urn:oasis:names:tc:opendocument:xmlns:drawing:1.0" '
      'xmlns:fo="urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0" '
      'xmlns:svg="urn:oasis:names:tc:opendocument:xmlns:svg-compatible:1.0" '
      'xmlns:presentation="urn:oasis:names:tc:opendocument:xmlns:presentation:1.0"')
MASTER = '<style:master-page style:name="Default" style:page-layout-name="PM1"/>'
NOTES_MASTER = ('<style:master-page style:name="Default" style:page-layout-name="PM1"><presentation:notes>'
                '<draw:page-thumbnail presentation:class="page" svg:x="2cm" svg:y="2cm" svg:width="14cm" svg:height="10cm"/>'
                '<draw:frame presentation:class="notes" svg:x="2cm" svg:y="14cm" svg:width="17cm" svg:height="10cm">'
                '<draw:text-box/></draw:frame></presentation:notes></style:master-page>')
STYLES = (f'<?xml version="1.0" encoding="UTF-8"?><office:document-styles {NS} office:version="1.2">'
          '<office:automatic-styles><style:page-layout style:name="PM1">'
          '<style:page-layout-properties fo:page-width="28cm" fo:page-height="21cm"/></style:page-layout>'
          '</office:automatic-styles><office:master-styles>{master}</office:master-styles></office:document-styles>')
MANIFEST = ('<?xml version="1.0" encoding="UTF-8"?><manifest:manifest '
            'xmlns:manifest="urn:oasis:names:tc:opendocument:xmlns:manifest:1.0" manifest:version="1.2">'
            '<manifest:file-entry manifest:full-path="/" manifest:media-type="application/vnd.oasis.opendocument.presentation"/>'
            '<manifest:file-entry manifest:full-path="content.xml" manifest:media-type="text/xml"/>'
            '<manifest:file-entry manifest:full-path="styles.xml" manifest:media-type="text/xml"/></manifest:manifest>')
NOTES = ('<presentation:notes><draw:frame><draw:text-box><text:p>Note</text:p></draw:text-box></draw:frame>'
         '</presentation:notes>')


def odp(path, master):
    content = (f'<?xml version="1.0" encoding="UTF-8"?><office:document-content {NS} office:version="1.2">'
               '<office:body><office:presentation><draw:page draw:name="p1" draw:master-page-name="Default">'
               '<draw:frame svg:x="2cm" svg:y="2cm" svg:width="10cm" svg:height="3cm"><draw:text-box>'
               f'<text:p>Slide</text:p></draw:text-box></draw:frame>{NOTES}</draw:page></office:presentation>'
               '</office:body></office:document-content>')
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('mimetype', 'application/vnd.oasis.opendocument.presentation', compress_type=zipfile.ZIP_STORED)
        z.writestr('META-INF/manifest.xml', MANIFEST)
        z.writestr('content.xml', content)
        z.writestr('styles.xml', STYLES.format(master=master))


out = sys.argv[1]
os.makedirs(out, exist_ok=True)
odp(os.path.join(out, 'notes-bareframe.odp'), MASTER)
odp(os.path.join(out, 'notesmaster-bareframe.odp'), NOTES_MASTER)
