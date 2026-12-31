// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX conversion of list paragraphs that start with a styled span: the list label (the paragraph mark) takes
// the span's formatting, the other runs of the paragraph and later paragraphs with the same style do not.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
// The fixture's automatic paragraph style P1 sets font-weight normal. Its list paragraphs start with a span T1 (bold,
// colour C00000) or T2 (italic, colour 2E75B6); after the list, one more paragraph uses P1.
class OdtToDocxListFirstSpanStyle : public ::testing::Test
{
protected:
    static void SetUpTestSuite()
    {
        const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/list_first_span_style.odt");
        if (!dir.empty())
            document_ = new std::wstring(read_part(dir, L"word/document.xml"));
    }
    static void TearDownTestSuite()
    {
        delete document_;
        document_ = nullptr;
    }
    void SetUp() override
    {
        ASSERT_NE(document_, nullptr) << "ODT -> DOCX conversion failed";
        ASSERT_FALSE(document_->empty()) << "word/document.xml is missing";
    }

    static std::wstring* document_;
};

std::wstring* OdtToDocxListFirstSpanStyle::document_ = nullptr;

size_t last_of(const std::wstring& xml, size_t pos, const wchar_t* a, const wchar_t* b)
{
    const size_t pa = xml.rfind(a, pos);
    const size_t pb = xml.rfind(b, pos);
    if (pa == std::wstring::npos) return pb;
    if (pb == std::wstring::npos) return pa;
    return pa > pb ? pa : pb;
}

// The w:r element that holds Text.
std::wstring run_with(const std::wstring& xml, const std::wstring& text)
{
    const size_t pos = xml.find(L">" + text + L"<");
    if (pos == std::wstring::npos) return L"";
    const size_t start = last_of(xml, pos, L"<w:r>", L"<w:r ");
    const size_t end = xml.find(L"</w:r>", pos);
    if (start == std::wstring::npos || end == std::wstring::npos) return L"";
    return xml.substr(start, end - start);
}

// The run properties of the paragraph mark (w:pPr/w:rPr) of the paragraph that holds Text.
std::wstring mark_of(const std::wstring& xml, const std::wstring& text)
{
    const size_t pos = xml.find(L">" + text + L"<");
    if (pos == std::wstring::npos) return L"";
    const size_t start = last_of(xml, pos, L"<w:p>", L"<w:p ");
    if (start == std::wstring::npos) return L"";
    const size_t ppr = xml.find(L"<w:pPr>", start);
    const size_t ppr_end = xml.find(L"</w:pPr>", start);
    if (ppr == std::wstring::npos || ppr_end == std::wstring::npos || ppr_end > pos) return L"";
    const size_t rpr = xml.find(L"<w:rPr>", ppr);
    if (rpr == std::wstring::npos || rpr > ppr_end) return L"";
    return xml.substr(rpr, ppr_end - rpr);
}

bool has(const std::wstring& xml, const wchar_t* part)
{
    return xml.find(part) != std::wstring::npos;
}

const wchar_t kBold[] = L"<w:b/>";
const wchar_t kItalic[] = L"<w:i />";
const wchar_t kRed[] = L"<w:color w:val=\"C00000\"";
const wchar_t kBlue[] = L"<w:color w:val=\"2E75B6\"";

// The label taking the first span's formatting is the converter's existing behaviour, kept unchanged here. LibreOffice
// formats the label from the paragraph's own attributes instead; a later change to match it would rightly update this test.
TEST_F(OdtToDocxListFirstSpanStyle, ListLabelTakesTheFirstSpanFormatting)
{
    const std::wstring mark = mark_of(*document_, L"BOLDFIRST ");
    EXPECT_TRUE(has(mark, kBold)) << "paragraph mark: " << mark;
    EXPECT_TRUE(has(mark, kRed)) << "paragraph mark: " << mark;

    const std::wstring run = run_with(*document_, L"BOLDFIRST ");
    EXPECT_TRUE(has(run, kBold)) << run;
    EXPECT_TRUE(has(run, kRed)) << run;
}

TEST_F(OdtToDocxListFirstSpanStyle, TextAfterTheFirstSpanKeepsTheParagraphFormatting)
{
    const std::wstring run = run_with(*document_, L"AFTERBOLD");
    ASSERT_FALSE(run.empty()) << "no run with AFTERBOLD";
    EXPECT_FALSE(has(run, kBold)) << run;
    EXPECT_FALSE(has(run, kRed)) << run;
}

TEST_F(OdtToDocxListFirstSpanStyle, UnstyledSpanAfterTheFirstSpanKeepsTheParagraphFormatting)
{
    const std::wstring run = run_with(*document_, L"INPLAINSPAN");
    ASSERT_FALSE(run.empty()) << "no run with INPLAINSPAN";
    EXPECT_FALSE(has(run, kBold)) << run;
    EXPECT_FALSE(has(run, kRed)) << run;
}

TEST_F(OdtToDocxListFirstSpanStyle, FirstSpanKeepsItsOwnFormatting)
{
    const std::wstring run = run_with(*document_, L"ITALICFIRST ");
    EXPECT_TRUE(has(run, kItalic)) << run;
    EXPECT_TRUE(has(run, kBlue)) << run;
}

// Each list label takes the formatting of its own first span only, not that of earlier paragraphs with the same style.
TEST_F(OdtToDocxListFirstSpanStyle, ListLabelTakesOnlyItsOwnFirstSpanFormatting)
{
    const std::wstring mark = mark_of(*document_, L"ITALICFIRST ");
    EXPECT_TRUE(has(mark, kItalic)) << "paragraph mark: " << mark;
    EXPECT_TRUE(has(mark, kBlue)) << "paragraph mark: " << mark;
    EXPECT_FALSE(has(mark, kBold)) << "paragraph mark: " << mark;
    EXPECT_FALSE(has(mark, kRed)) << "paragraph mark: " << mark;

    const std::wstring run = run_with(*document_, L"AFTERITALIC");
    ASSERT_FALSE(run.empty()) << "no run with AFTERITALIC";
    EXPECT_FALSE(has(run, kBold)) << run;
    EXPECT_FALSE(has(run, kItalic)) << run;
    EXPECT_FALSE(has(run, kBlue)) << run;
}

TEST_F(OdtToDocxListFirstSpanStyle, LaterParagraphWithTheSameStyleKeepsItsFormatting)
{
    const std::wstring run = run_with(*document_, L"LATERPARAGRAPH");
    ASSERT_FALSE(run.empty()) << "no run with LATERPARAGRAPH";
    for (const wchar_t* leaked : {kBold, kItalic, kRed, kBlue})
        EXPECT_FALSE(has(run, leaked)) << run;

    const std::wstring mark = mark_of(*document_, L"LATERPARAGRAPH");
    for (const wchar_t* leaked : {kBold, kItalic, kRed, kBlue})
        EXPECT_FALSE(has(mark, leaked)) << "paragraph mark: " << mark;
}
} // namespace
