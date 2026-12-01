// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX: a master page used for one page that hands over to one that repeats ("First Page" -> "Standard")
// and differs from it only in its headers and footers is one section with a title page (w:titlePg), as in
// LibreOffice's DOCX export: no section break at the page break, which the layout may put elsewhere.

#include "gtest/gtest.h"

#include "common.h"

#include <string>
#include <vector>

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

// The text of all w:t elements.
std::wstring text_of(const std::wstring& xml)
{
    std::wstring text;
    for (size_t at = xml.find(L"<w:t"); at != std::wstring::npos; at = xml.find(L"<w:t", at + 1))
    {
        if (xml[at + 4] != L'>' && xml[at + 4] != L' ')
            continue; // w:tab, w:tbl, ...
        const size_t begin = xml.find(L'>', at) + 1;
        text += xml.substr(begin, xml.find(L"</w:t>", begin) - begin);
    }
    return text;
}

// Every section as "<header references as type=text> [titlePg] left=<w:left>", in document order.
std::vector<std::wstring> sections(const std::wstring& odt)
{
    std::vector<std::wstring> result;
    const std::wstring dir = convert_odf_to_ooxml_dir(odt);
    if (dir.empty())
    {
        ADD_FAILURE() << "ODT -> DOCX conversion failed";
        return result;
    }
    const std::wstring document = read_part(dir, L"word/document.xml");
    const std::wstring rels     = read_part(dir, L"word/_rels/document.xml.rels");
    EXPECT_TRUE(is_well_formed(document));

    for (size_t at = document.find(L"<w:sectPr"); at != std::wstring::npos;
         at = document.find(L"<w:sectPr", at + 1))
    {
        const std::wstring sectPr = document.substr(at, document.find(L"</w:sectPr>", at) - at);
        std::wstring refs;
        for (size_t ref = sectPr.find(L"<w:headerReference "); ref != std::wstring::npos;
             ref = sectPr.find(L"<w:headerReference ", ref + 1))
        {
            const size_t rel = rels.find(L"Id=\"" + attribute(sectPr, ref, L"r:id") + L"\"");
            if (rel == std::wstring::npos)
            {
                ADD_FAILURE() << "reference without relationship in " << sectPr;
                continue;
            }
            refs += attribute(sectPr, ref, L"w:type") + L"=" +
                text_of(read_part(dir, L"word/" + attribute(rels, rels.rfind(L'<', rel), L"Target"))) + L" ";
        }
        if (sectPr.find(L"<w:titlePg") != std::wstring::npos)
            refs += L"titlePg ";
        const size_t margins = sectPr.find(L"<w:pgMar");
        refs += L"left=" + (margins == std::wstring::npos ? L"" : attribute(sectPr, margins, L"w:left"));
        result.push_back(refs);
    }
    return result;
}
}

// Both pages have headers and the same geometry: one section, the first page with the header of "First Page".
TEST(OdtToDocxTitlePage, FirstPageAndFollowingAreOneSection)
{
    const std::vector<std::wstring> all = sections(L"ExampleFiles/title_page_chain.odt");
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0], L"first=HDR-FIRST default=HDR-STANDARD titlePg left=1134");
}

// "First Page" has no header and a top margin as high as the header area of "Standard": the first page shows an
// empty header.
TEST(OdtToDocxTitlePage, FirstPageWithoutHeader)
{
    const std::vector<std::wstring> all = sections(L"ExampleFiles/title_page_chain_no_first_header.odt");
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0], L"default=HDR-STANDARD first= titlePg left=1134");
}

// Other side margins on the first page: no title page, the chain is frozen into sections at the soft page break.
TEST(OdtToDocxTitlePage, OtherMarginsKeepTwoSections)
{
    const std::vector<std::wstring> all = sections(L"ExampleFiles/title_page_chain_other_margins.odt");
    ASSERT_EQ(all.size(), 2u);
    EXPECT_EQ(all[0], L"default=HDR-FIRST left=2268");
    EXPECT_EQ(all[1], L"default=HDR-STANDARD left=1134");
}
