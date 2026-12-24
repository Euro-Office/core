#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Euro-Office contributors
# SPDX-License-Identifier: AGPL-3.0-only
"""Builds the minimal PPTX fixture of pptx_custgeom_handles.cpp; argv[1] = output dir.

mixed_handles.pptx: one slide with one shape whose custom geometry has an a:ahLst
that mixes a:ahXY and a:ahPolar (xy adj1, polar adj2, xy adj3), as the presets
mathNotEqual, blockArc or circularArrow do when they are written out as custom
geometry.
"""
import os
import sys
import zipfile

A = 'xmlns:a="http://schemas.openxmlformats.org/drawingml/2006/main"'
R = 'xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships"'
P = 'xmlns:p="http://schemas.openxmlformats.org/presentationml/2006/main"'
PR = 'http://schemas.openxmlformats.org/package/2006/relationships'
OR = 'http://schemas.openxmlformats.org/officeDocument/2006/relationships'
CT = 'application/vnd.openxmlformats-officedocument.presentationml'
XML = '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n'

CUST_GEOM = (
    '<a:custGeom><a:avLst/>'
    '<a:gdLst><a:gd name="adj1" fmla="val 20000"/><a:gd name="adj2" fmla="val 5400000"/>'
    '<a:gd name="adj3" fmla="val 20000"/></a:gdLst>'
    '<a:ahLst>'
    '<a:ahXY gdRefY="adj1" minY="0" maxY="50000"><a:pos x="l" y="t"/></a:ahXY>'
    '<a:ahPolar gdRefAng="adj2" minAng="4200000" maxAng="6600000"><a:pos x="hc" y="t"/></a:ahPolar>'
    '<a:ahXY gdRefY="adj3" minY="0" maxY="50000"><a:pos x="r" y="b"/></a:ahXY>'
    '</a:ahLst>'
    '<a:cxnLst><a:cxn ang="0"><a:pos x="r" y="vc"/></a:cxn></a:cxnLst>'
    '<a:rect l="l" t="t" r="r" b="b"/>'
    '<a:pathLst><a:path w="100" h="100"><a:moveTo><a:pt x="0" y="0"/></a:moveTo>'
    '<a:lnTo><a:pt x="100" y="0"/></a:lnTo><a:lnTo><a:pt x="100" y="100"/></a:lnTo><a:close/></a:path></a:pathLst>'
    '</a:custGeom>')

EMPTY_TREE = ('<p:cSld><p:spTree><p:nvGrpSpPr><p:cNvPr id="1" name=""/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr>'
              '<p:grpSpPr/>{shapes}</p:spTree></p:cSld>')
SHAPE = ('<p:sp><p:nvSpPr><p:cNvPr id="2" name="Shape 1"/><p:cNvSpPr/><p:nvPr/></p:nvSpPr>'
         '<p:spPr><a:xfrm><a:off x="1000000" y="1000000"/><a:ext cx="3000000" cy="2000000"/></a:xfrm>'
         + CUST_GEOM + '</p:spPr></p:sp>')

THEME = (XML + f'<a:theme {A} name="Theme"><a:themeElements>'
         '<a:clrScheme name="C"><a:dk1><a:srgbClr val="000000"/></a:dk1><a:lt1><a:srgbClr val="FFFFFF"/></a:lt1>'
         '<a:dk2><a:srgbClr val="1F497D"/></a:dk2><a:lt2><a:srgbClr val="EEECE1"/></a:lt2>'
         '<a:accent1><a:srgbClr val="4F81BD"/></a:accent1><a:accent2><a:srgbClr val="C0504D"/></a:accent2>'
         '<a:accent3><a:srgbClr val="9BBB59"/></a:accent3><a:accent4><a:srgbClr val="8064A2"/></a:accent4>'
         '<a:accent5><a:srgbClr val="4BACC6"/></a:accent5><a:accent6><a:srgbClr val="F79646"/></a:accent6>'
         '<a:hlink><a:srgbClr val="0000FF"/></a:hlink><a:folHlink><a:srgbClr val="800080"/></a:folHlink></a:clrScheme>'
         '<a:fontScheme name="F"><a:majorFont><a:latin typeface="Arial"/><a:ea typeface=""/><a:cs typeface=""/></a:majorFont>'
         '<a:minorFont><a:latin typeface="Arial"/><a:ea typeface=""/><a:cs typeface=""/></a:minorFont></a:fontScheme>'
         '<a:fmtScheme name="S"><a:fillStyleLst>' + '<a:solidFill><a:schemeClr val="phClr"/></a:solidFill>' * 3 +
         '</a:fillStyleLst><a:lnStyleLst>' + '<a:ln w="9525"><a:solidFill><a:schemeClr val="phClr"/></a:solidFill></a:ln>' * 3 +
         '</a:lnStyleLst><a:effectStyleLst>' + '<a:effectStyle><a:effectLst/></a:effectStyle>' * 3 +
         '</a:effectStyleLst><a:bgFillStyleLst>' + '<a:solidFill><a:schemeClr val="phClr"/></a:solidFill>' * 3 +
         '</a:bgFillStyleLst></a:fmtScheme></a:themeElements></a:theme>')

MASTER = (XML + f'<p:sldMaster {A} {R} {P}>' + EMPTY_TREE.format(shapes='') +
          '<p:clrMap bg1="lt1" tx1="dk1" bg2="lt2" tx2="dk2" accent1="accent1" accent2="accent2" accent3="accent3" '
          'accent4="accent4" accent5="accent5" accent6="accent6" hlink="hlink" folHlink="folHlink"/>'
          '<p:sldLayoutIdLst><p:sldLayoutId id="2147483649" r:id="rId1"/></p:sldLayoutIdLst></p:sldMaster>')
LAYOUT = (XML + f'<p:sldLayout {A} {R} {P} type="blank">' + EMPTY_TREE.format(shapes='') +
          '<p:clrMapOvr><a:masterClrMapping/></p:clrMapOvr></p:sldLayout>')
SLIDE = (XML + f'<p:sld {A} {R} {P}>' + EMPTY_TREE.format(shapes=SHAPE) +
         '<p:clrMapOvr><a:masterClrMapping/></p:clrMapOvr></p:sld>')
PRESENTATION = (XML + f'<p:presentation {A} {R} {P}>'
                '<p:sldMasterIdLst><p:sldMasterId id="2147483648" r:id="rId1"/></p:sldMasterIdLst>'
                '<p:sldIdLst><p:sldId id="256" r:id="rId2"/></p:sldIdLst>'
                '<p:sldSz cx="9144000" cy="6858000"/><p:notesSz cx="6858000" cy="9144000"/></p:presentation>')


def rels(*items):
    return (XML + f'<Relationships xmlns="{PR}">' +
            ''.join(f'<Relationship Id="rId{i + 1}" Type="{OR}/{t}" Target="{target}"/>' for i, (t, target) in enumerate(items)) +
            '</Relationships>')


CONTENT_TYPES = (XML + '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
                 '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
                 '<Default Extension="xml" ContentType="application/xml"/>'
                 f'<Override PartName="/ppt/presentation.xml" ContentType="{CT}.presentation.main+xml"/>'
                 f'<Override PartName="/ppt/slideMasters/slideMaster1.xml" ContentType="{CT}.slideMaster+xml"/>'
                 f'<Override PartName="/ppt/slideLayouts/slideLayout1.xml" ContentType="{CT}.slideLayout+xml"/>'
                 f'<Override PartName="/ppt/slides/slide1.xml" ContentType="{CT}.slide+xml"/>'
                 '<Override PartName="/ppt/theme/theme1.xml" '
                 'ContentType="application/vnd.openxmlformats-officedocument.theme+xml"/></Types>')


def pptx(path, slide):
    parts = {
        '[Content_Types].xml': CONTENT_TYPES,
        '_rels/.rels': rels(('officeDocument', 'ppt/presentation.xml')),
        'ppt/presentation.xml': PRESENTATION,
        'ppt/_rels/presentation.xml.rels': rels(('slideMaster', 'slideMasters/slideMaster1.xml'),
                                                ('slide', 'slides/slide1.xml'), ('theme', 'theme/theme1.xml')),
        'ppt/slideMasters/slideMaster1.xml': MASTER,
        'ppt/slideMasters/_rels/slideMaster1.xml.rels': rels(('slideLayout', '../slideLayouts/slideLayout1.xml'),
                                                             ('theme', '../theme/theme1.xml')),
        'ppt/slideLayouts/slideLayout1.xml': LAYOUT,
        'ppt/slideLayouts/_rels/slideLayout1.xml.rels': rels(('slideMaster', '../slideMasters/slideMaster1.xml')),
        'ppt/slides/slide1.xml': slide,
        'ppt/slides/_rels/slide1.xml.rels': rels(('slideLayout', '../slideLayouts/slideLayout1.xml')),
        'ppt/theme/theme1.xml': THEME,
    }
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
        for name, data in parts.items():
            info = zipfile.ZipInfo(name, date_time=(2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(info, data)


if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.abspath(__file__))
    pptx(os.path.join(out, 'mixed_handles.pptx'), SLIDE)
