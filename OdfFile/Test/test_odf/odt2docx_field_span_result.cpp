// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX conversion of page number, page count, time and date fields whose result is held in text:span
// children (the ODT writer of this converter saves fields that way). The result must stay the field's text:
// in the body the stored result is what the editor shows. Before, these children were skipped and the fields
// came out empty.

#include "gtest/gtest.h"
#include "common.h"

#include <string>
#include <vector>

namespace
{
std::wstring document()
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/field_span_result.odt");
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

std::vector<std::wstring> paragraph_texts()
{
    std::vector<std::wstring> texts;
    for (const auto& p : elements(document(), L"w:p"))
        texts.push_back(text(p));
    return texts;
}

bool has_paragraph(const std::wstring& expected)
{
    for (const auto& t : paragraph_texts())
        if (t == expected) return true;
    return false;
}

// The text between the "separate" and "end" marks of the first field with this instruction: the field result.
std::wstring field_result(const std::wstring& instruction)
{
    for (const auto& p : elements(document(), L"w:p"))
    {
        const size_t instr = p.find(L"<w:instrText>" + instruction + L"</w:instrText>");
        if (instr == std::wstring::npos) continue;
        const size_t separate = p.find(L"w:fldCharType=\"separate\"", instr);
        const size_t end = p.find(L"w:fldCharType=\"end\"", separate);
        if (separate == std::wstring::npos || end == std::wstring::npos) return std::wstring();
        return text(p.substr(separate, end - separate));
    }
    return std::wstring();
}
}

TEST(OdtToDocxFieldSpanResult, ConversionSucceeds)
{
    const std::wstring xml = document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(xml));
}

TEST(OdtToDocxFieldSpanResult, PageNumberAndPageCountKeepTheirResult)
{
    EXPECT_TRUE(has_paragraph(L"Page 7 of 9 end")) << document();
}

TEST(OdtToDocxFieldSpanResult, TimeKeepsItsResult)
{
    EXPECT_TRUE(has_paragraph(L"At 15:17:27 end")) << document();
}

TEST(OdtToDocxFieldSpanResult, DateKeepsItsResult)
{
    EXPECT_TRUE(has_paragraph(L"On 12/08/09 end")) << document();
}

TEST(OdtToDocxFieldSpanResult, PlainTextResultIsUnchanged)
{
    EXPECT_TRUE(has_paragraph(L"Plain 3 end")) << document();
}

TEST(OdtToDocxFieldSpanResult, SpanTextIsTheFieldResult)
{
    EXPECT_EQ(field_result(L"PAGE"), L"7") << document();
}

TEST(OdtToDocxFieldSpanResult, SeveralSpansAreJoined)
{
    EXPECT_TRUE(has_paragraph(L"Parts 12 end")) << document();
}

TEST(OdtToDocxFieldSpanResult, TextAroundASpanIsKept)
{
    EXPECT_TRUE(has_paragraph(L"Mixed 123 end")) << document();
}

TEST(OdtToDocxFieldSpanResult, SpanTextIsEncodedOnce)
{
    EXPECT_TRUE(has_paragraph(L"Amp A&amp;B end")) << document();
}
