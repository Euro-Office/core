// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX: a master page that names another one as the next style (style:next-style-name) is used for one
// page only. Where LibreOffice saved its page breaks (text:soft-page-break), the page style chain is frozen into
// sections: the section of a page style ends with the last element before the one with the soft page break, so
// that the page after the break begins in the section of the next page style.

#include "gtest/gtest.h"

#include "common.h"

#include <algorithm>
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

// Every section of the document in order, as "<text of the default header> | <first word of the paragraph that
// ends the section>", the final section of the body with "(body)".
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

    std::wstring header; // a section without a default header shows the one before it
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
        // the paragraph that holds this w:sectPr in its w:pPr, if any
        const size_t para = document.rfind(L"<w:p>", at);
        const size_t para_attr = document.rfind(L"<w:p ", at);
        const size_t start = (para == std::wstring::npos) ? para_attr :
            (para_attr == std::wstring::npos ? para : (std::max)(para, para_attr));
        const size_t para_end = (start == std::wstring::npos) ? std::wstring::npos : document.find(L"</w:p>", start);
        std::wstring end = L"(body)";
        if (para_end != std::wstring::npos && para_end > at)
        {
            end = text_of(document.substr(start, para_end - start));
            end = end.substr(0, end.find(L' '));
        }
        result.push_back(header + L" | " + end);
    }
    return result;
}
}

// First Page -> Right Page <-> Left Page, each with its own margins. The soft page breaks are inside CH-04,
// between CH-06 and CH-07, twice inside CH-09 and inside CH-11. The cover keeps its page style, and every section
// ends before the element that the next page starts in. CH-09 runs over three pages: its section is the one of its
// second page, and the page style chain goes on by both of its breaks, so the break in CH-11 starts no section.
TEST(OdtToDocxPageStyleChain, SectionsFollowTheSoftPageBreaks)
{
    const std::vector<std::wstring> all = sections(L"ExampleFiles/page_style_chain_soft_breaks.odt");
    ASSERT_EQ(all.size(), 4u);
    EXPECT_EQ(all[0], L"HDR-FIRST | CH-03");
    EXPECT_EQ(all[1], L"HDR-RIGHT | CH-06");
    EXPECT_EQ(all[2], L"HDR-LEFT | CH-08");
    EXPECT_EQ(all[3], L"HDR-RIGHT | (body)");
}

// A page style that names itself as the next style goes on at every soft page break: one section.
TEST(OdtToDocxPageStyleChain, PageStyleThatFollowsItselfStartsNoSection)
{
    const std::vector<std::wstring> all = sections(L"ExampleFiles/page_style_self_next_soft_breaks.odt");
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0], L"HDR-BODY | (body)");
}
