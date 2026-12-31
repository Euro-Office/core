// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX conversion of text:modification-date and text:modification-time. They are written as plain text
// runs holding the result stored in the document. Before, the result read from the document went into members
// of the base classes (text:date, text:time) that the conversion did not use, so the fields came out empty.

#include "gtest/gtest.h"
#include "common.h"

#include <string>
#include <vector>

namespace
{
std::wstring document()
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/modification_field_result.odt");
    return dir.empty() ? std::wstring() : read_part(dir, L"word/document.xml");
}

bool starts_tag(const std::wstring& xml, size_t pos, const std::wstring& tag)
{
    const size_t end = pos + tag.size();
    return xml.compare(pos, tag.size(), tag) == 0 && end < xml.size() && (xml[end] == L'>' || xml[end] == L' ');
}

// The elements <outer ...>...</outer>, in document order. Fits this fixture only: no nesting of outer.
std::vector<std::wstring> elements(const std::wstring& xml, const std::wstring& outer)
{
    std::vector<std::wstring> items;
    const std::wstring open = L"<" + outer, close = L"</" + outer + L">";
    size_t pos = 0;
    while ((pos = xml.find(open, pos)) != std::wstring::npos)
    {
        if (!starts_tag(xml, pos, open)) { pos += open.size(); continue; }
        const size_t end = xml.find(close, pos);
        if (end == std::wstring::npos) break;
        items.push_back(xml.substr(pos, end + close.size() - pos));
        pos = end;
    }
    return items;
}

// The text of a paragraph: its <w:t> parts joined.
std::wstring text(const std::wstring& paragraph)
{
    std::wstring result;
    for (const auto& t : elements(paragraph, L"w:t"))
    {
        const size_t open_end = t.find(L'>');
        result += t.substr(open_end + 1, t.size() - open_end - 1 - 6);
    }
    return result;
}

bool has_paragraph(const std::wstring& expected)
{
    for (const auto& p : elements(document(), L"w:p"))
        if (text(p) == expected) return true;
    return false;
}
}

TEST(OdtToDocxModificationFieldResult, ConversionSucceeds)
{
    const std::wstring xml = document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(xml));
}

TEST(OdtToDocxModificationFieldResult, ModificationDateKeepsItsResult)
{
    EXPECT_TRUE(has_paragraph(L"Changed 06.03.2024 end")) << document();
}

TEST(OdtToDocxModificationFieldResult, ModificationTimeKeepsItsResult)
{
    EXPECT_TRUE(has_paragraph(L"At 15:14:21 end")) << document();
}

TEST(OdtToDocxModificationFieldResult, FixedModificationDateKeepsItsResult)
{
    EXPECT_TRUE(has_paragraph(L"Fixed 10. Nov 2008 end")) << document();
}

TEST(OdtToDocxModificationFieldResult, ResultIsEncodedOnce)
{
    EXPECT_TRUE(has_paragraph(L"Amp A&amp;B end")) << document();
}

TEST(OdtToDocxModificationFieldResult, DateIsUnchanged)
{
    EXPECT_TRUE(has_paragraph(L"On 12/08/09 end")) << document();
}
