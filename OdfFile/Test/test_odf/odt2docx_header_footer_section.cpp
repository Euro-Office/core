// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX conversion of a header and a footer whose text sits in a
// text:section. DOCX has no sections inside a header: the text is written as
// it is, and the body's w:sectPr refers to the header and the footer.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
// Value of an attribute of the element that starts at 'from'.
std::wstring attribute(const std::wstring& xml, size_t from, const std::wstring& name)
{
    const size_t end = xml.find(L'>', from);
    const size_t at  = xml.find(L" " + name + L"=\"", from);
    if (end == std::wstring::npos || at == std::wstring::npos || at > end)
        return L"";
    const size_t begin = at + name.size() + 3;
    return xml.substr(begin, xml.find(L'"', begin) - begin);
}

size_t count(const std::wstring& xml, const std::wstring& what)
{
    size_t n = 0;
    for (size_t at = xml.find(what); at != std::wstring::npos; at = xml.find(what, at + 1))
        n++;
    return n;
}

// The part a reference of the given kind in 'sectPr' points to, or "" without one.
std::wstring referenced_part(const std::wstring& dir, const std::wstring& sectPr, const std::wstring& kind)
{
    const size_t ref = sectPr.find(L"<w:" + kind + L"Reference ");
    if (ref == std::wstring::npos)
        return L"";
    const std::wstring rels = read_part(dir, L"word/_rels/document.xml.rels");
    const size_t rel        = rels.find(L"Id=\"" + attribute(sectPr, ref, L"r:id") + L"\"");
    if (rel == std::wstring::npos)
        return L"";
    return read_part(dir, L"word/" + attribute(rels, rels.rfind(L'<', rel), L"Target"));
}

class OdtToDocxHeaderFooterSection : public ::testing::Test
{
protected:
    void SetUp() override
    {
        // master page Standard: header and footer text in a text:section; master page B: a plain header
        dir = convert_odf_to_ooxml_dir(L"ExampleFiles/header_footer_section.odt");
        ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";
        document = read_part(dir, L"word/document.xml");
        ASSERT_FALSE(document.empty()) << "word/document.xml is missing";
    }

    std::wstring dir;
    std::wstring document;
};
}

// The body is one section on Standard, with Standard's header and footer.
TEST_F(OdtToDocxHeaderFooterSection, BodyRefersToHeaderAndFooter)
{
    ASSERT_EQ(count(document, L"<w:sectPr"), 1u) << document;
    const size_t at           = document.find(L"<w:sectPr");
    const std::wstring sectPr = document.substr(at, document.find(L"</w:sectPr>", at) - at);

    const std::wstring header = referenced_part(dir, sectPr, L"header");
    const std::wstring footer = referenced_part(dir, sectPr, L"footer");
    EXPECT_NE(header.find(L">A-HEADER</w:t>"), std::wstring::npos) << sectPr;
    EXPECT_NE(footer.find(L">A-FOOTER</w:t>"), std::wstring::npos) << sectPr;
}

// No header or footer part holds a w:sectPr (B's header got the one of the
// section in Standard's header).
TEST_F(OdtToDocxHeaderFooterSection, NoSectionPropertiesInHeaderParts)
{
    const std::wstring rels = read_part(dir, L"word/_rels/document.xml.rels");
    size_t parts            = 0;
    for (size_t at = rels.find(L"<Relationship "); at != std::wstring::npos; at = rels.find(L"<Relationship ", at + 1))
    {
        const std::wstring target = attribute(rels, at, L"Target");
        if (target.compare(0, 6, L"header") != 0 && target.compare(0, 6, L"footer") != 0)
            continue;
        const std::wstring part = read_part(dir, L"word/" + target);
        EXPECT_TRUE(is_well_formed(part)) << target;
        EXPECT_EQ(part.find(L"<w:sectPr"), std::wstring::npos) << target << ": " << part;
        parts++;
    }
    EXPECT_GE(parts, 3u) << rels; // Standard's header and footer, B's header
}
