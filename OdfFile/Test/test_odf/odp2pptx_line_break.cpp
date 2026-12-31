// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// text:line-break in shape text written by the ODF -> DrawingML converter (pptx_text_context.cpp): the text on both
// sides of the break is kept, in order, with one a:br between.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
std::wstring slide_xml()
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/line_break.fodp");
    if (dir.empty())
        return L"";
    return read_part(dir, L"ppt/slides/slide1.xml");
}

// The paragraph that holds `first` must hold `first`, then one a:br, then `second`.
void expect_break_between(const std::wstring & xml, const std::wstring & first, const std::wstring & second)
{
    const size_t a = xml.find(L">" + first + L"</a:t>");
    ASSERT_NE(a, std::wstring::npos) << "missing text: " << std::string(first.begin(), first.end());
    const size_t start = xml.rfind(L"<a:p>", a);
    const size_t end = xml.find(L"</a:p>", a);
    ASSERT_NE(start, std::wstring::npos);
    ASSERT_NE(end, std::wstring::npos);
    const std::wstring para = xml.substr(start, end - start);
    const size_t first_pos = para.find(L">" + first + L"</a:t>");
    const size_t br = para.find(L"<a:br");
    const size_t second_pos = para.find(L">" + second + L"</a:t>");
    ASSERT_NE(br, std::wstring::npos) << "missing a:br";
    ASSERT_NE(second_pos, std::wstring::npos) << "missing text: " << std::string(second.begin(), second.end());
    EXPECT_LT(first_pos, br);
    EXPECT_LT(br, second_pos);
    EXPECT_EQ(br, para.rfind(L"<a:br"));
}
} // namespace

TEST(OdpToPptxLineBreak, BreakInsideSpanKeepsBothLines)
{
    const std::wstring xml = slide_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed";
    EXPECT_TRUE(is_well_formed(xml));
    expect_break_between(xml, L"Alpha one", L"Alpha two");
    // The text after the break keeps the span's formatting.
    const size_t text = xml.find(L">Alpha two</a:t>");
    ASSERT_NE(text, std::wstring::npos);
    const size_t run = xml.rfind(L"<a:r>", text);
    ASSERT_NE(run, std::wstring::npos);
    EXPECT_NE(xml.substr(run, text - run).find(L"b=\"1\""), std::wstring::npos) << "text after the break is not bold";
}

TEST(OdpToPptxLineBreak, BreakBetweenPlainTextKeepsBothLines)
{
    const std::wstring xml = slide_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed";
    expect_break_between(xml, L"Bravo one", L"Bravo two");
}

TEST(OdpToPptxLineBreak, PlainTextAfterSpanAndBreakIsKept)
{
    const std::wstring xml = slide_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed";
    expect_break_between(xml, L"Charlie one", L"Charlie two");
}

TEST(OdpToPptxLineBreak, BreakBetweenSpansIsUnchanged)
{
    const std::wstring xml = slide_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed";
    expect_break_between(xml, L"Delta one", L"Delta two");
}

TEST(OdpToPptxLineBreak, BreaksAtParagraphStartAreKept)
{
    const std::wstring xml = slide_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed";
    const size_t text = xml.find(L">Echo</a:t>");
    ASSERT_NE(text, std::wstring::npos) << "missing text: Echo";
    const size_t start = xml.rfind(L"<a:p>", text);
    ASSERT_NE(start, std::wstring::npos);
    const std::wstring before = xml.substr(start, text - start);
    size_t breaks = 0;
    for (size_t pos = before.find(L"<a:br"); pos != std::wstring::npos; pos = before.find(L"<a:br", pos + 1))
        ++breaks;
    EXPECT_EQ(breaks, 2u);
}

TEST(OdpToPptxLineBreak, TextAfterFieldAndBreakIsKept)
{
    const std::wstring xml = slide_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed";
    const size_t text = xml.find(L">Foxtrot</a:t>");
    ASSERT_NE(text, std::wstring::npos) << "missing text: Foxtrot";
    const size_t start = xml.rfind(L"<a:p>", text);
    ASSERT_NE(start, std::wstring::npos);
    const std::wstring before = xml.substr(start, text - start);
    const size_t field = before.find(L"<a:fld");
    const size_t br = before.find(L"<a:br");
    ASSERT_NE(field, std::wstring::npos) << "missing a:fld";
    ASSERT_NE(br, std::wstring::npos) << "missing a:br";
    EXPECT_LT(field, br);
}
