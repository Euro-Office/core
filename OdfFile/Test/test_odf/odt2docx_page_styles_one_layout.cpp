// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX: master pages that share one page layout and differ in their headers or footers. Each of them needs
// a section of its own, or the pages of the second one show the headers of the first.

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

// The default header every section shows, in document order: the text of its own default header part, or the
// one of the section before it when it has none (Word's inheritance).
std::vector<std::wstring> shown_headers(const std::wstring& odt)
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

    std::wstring header;
    for (size_t at = document.find(L"<w:sectPr"); at != std::wstring::npos;
         at = document.find(L"<w:sectPr", at + 1))
    {
        const std::wstring sectPr = document.substr(at, document.find(L"</w:sectPr>", at) - at);
        for (size_t ref = sectPr.find(L"<w:headerReference "); ref != std::wstring::npos;
             ref = sectPr.find(L"<w:headerReference ", ref + 1))
        {
            if (attribute(sectPr, ref, L"w:type") != L"default")
                continue;
            const size_t rel = rels.find(L"Id=\"" + attribute(sectPr, ref, L"r:id") + L"\"");
            if (rel == std::wstring::npos)
            {
                ADD_FAILURE() << "reference without relationship in " << sectPr;
                continue;
            }
            header = text_of(read_part(dir, L"word/" + attribute(rels, rels.rfind(L'<', rel), L"Target")));
        }
        result.push_back(header);
    }
    return result;
}
}

// A, B, A, N1, N2, A on one page layout. A and B have headers, N1 and N2 have none: N1 and N2 share a section,
// which shows no header.
TEST(OdtToDocxPageStylesOneLayout, EachPageStyleKeepsItsHeader)
{
    const std::vector<std::wstring> all = shown_headers(L"ExampleFiles/page_styles_one_layout.odt");
    ASSERT_EQ(all.size(), 5u);
    EXPECT_EQ(all[0], L"HDR-A");
    EXPECT_EQ(all[1], L"HDR-B");
    EXPECT_EQ(all[2], L"HDR-A");
    EXPECT_EQ(all[3], L"");
    EXPECT_EQ(all[4], L"HDR-A");
}
