// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX: a master page whose page layout is for right (left) pages only (style:page-usage) starts on a right
// (left) page: its section starts on an odd (even) page (w:type oddPage, evenPage), also where the same master page
// is named again. A continuous section inside its pages (after a text section) stays continuous.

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
}

// INTRO in Standard; CHAPTER in Chapter (right pages), with a text section of two columns; BACK in Standard; VERSO
// and VERSO-AGAIN in Verso (left pages).
TEST(OdtToDocxPageUsage, RightAndLeftPagesStartOddAndEvenSections)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/page_usage_right_left.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";
    const std::wstring document = read_part(dir, L"word/document.xml");
    ASSERT_TRUE(is_well_formed(document));

    std::vector<std::wstring> types;
    for (size_t at = document.find(L"<w:sectPr"); at != std::wstring::npos; at = document.find(L"<w:sectPr", at + 1))
    {
        const size_t type = document.find(L"<w:type ", at);
        types.push_back(type == std::wstring::npos || type > document.find(L"</w:sectPr>", at) ? L"" :
                        attribute(document, type, L"w:val"));
    }
    ASSERT_EQ(types.size(), 6u);
    EXPECT_EQ(types[1], L"oddPage");
    EXPECT_EQ(types[2], L"continuous");
    EXPECT_EQ(types[3], L"continuous");
    EXPECT_EQ(types[4], L"evenPage");
    EXPECT_EQ(types[5], L"evenPage");
}
