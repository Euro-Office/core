// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX: page number formats (style:num-format of the page layout) and restarts (style:page-number of the
// paragraph that names a master page) become w:pgNumType of the sections. OOXML restarts the page numbers only
// with a new section, so a restart within one page style starts one, and a section that restarts them starts a
// new page (w:type nextPage), as the master page does in ODF.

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

// w:pgNumType and w:type of every section in document order as "fmt=<w:fmt> start=<w:start> type=<w:type>".
std::vector<std::wstring> page_number_types(const std::wstring& odt)
{
    std::vector<std::wstring> result;
    const std::wstring dir = convert_odf_to_ooxml_dir(odt);
    if (dir.empty())
    {
        ADD_FAILURE() << "ODT -> DOCX conversion failed";
        return result;
    }
    const std::wstring document = read_part(dir, L"word/document.xml");
    EXPECT_TRUE(is_well_formed(document));

    for (size_t at = document.find(L"<w:sectPr"); at != std::wstring::npos;
         at = document.find(L"<w:sectPr", at + 1))
    {
        const std::wstring sectPr = document.substr(at, document.find(L"</w:sectPr>", at) - at);
        const size_t numbers = sectPr.find(L"<w:pgNumType");
        const size_t type = sectPr.find(L"<w:type ");
        result.push_back(L"fmt=" + (numbers == std::wstring::npos ? L"" : attribute(sectPr, numbers, L"w:fmt")) +
                         L" start=" + (numbers == std::wstring::npos ? L"" : attribute(sectPr, numbers, L"w:start")) +
                         L" type=" + (type == std::wstring::npos ? L"" : attribute(sectPr, type, L"w:val")));
    }
    return result;
}
}

// Front (roman) from FRONT without a restart; Standard (arabic) from BODY at 1 and from RESTART at 10, within
// the same page style; Appendix (letters) from APPENDIX without a restart.
TEST(OdtToDocxPageNumbers, FormatsAndRestarts)
{
    const std::vector<std::wstring> all = page_number_types(L"ExampleFiles/page_number_restarts.odt");
    ASSERT_EQ(all.size(), 4u);
    EXPECT_EQ(all[0], L"fmt=lowerRoman start= type=continuous");
    EXPECT_EQ(all[1], L"fmt= start=1 type=nextPage");
    EXPECT_EQ(all[2], L"fmt= start=10 type=nextPage");
    EXPECT_EQ(all[3], L"fmt=upperLetter start= type=continuous");
}
