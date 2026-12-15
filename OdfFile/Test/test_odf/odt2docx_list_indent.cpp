// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX conversion of the indent of list paragraphs. In the ODF default
// label-width-and-position mode the paragraph margin is added to the list
// level's text:space-before and text:min-label-width, so nested levels keep
// their distance even if all paragraphs share one fo:margin-left. In the
// label-alignment mode the paragraph margin replaces the level indent.

#include "gtest/gtest.h"

#include "common.h"

#include <regex>
#include <string>

namespace
{
const std::wstring& package()
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/list_indent_legacy_mode.odt");
    return dir;
}

// Value of `attribute` on the w:ind of the paragraph with the given text, -1 if missing.
int indent(const std::wstring& text, const std::wstring& attribute, const std::wstring& part = L"word/document.xml")
{
    const std::wstring xml = read_part(package(), part);
    const size_t textPos = xml.find(L">" + text + L"<");
    const size_t paragraph = xml.rfind(L"<w:p>", textPos);
    if (textPos == std::wstring::npos || paragraph == std::wstring::npos)
        return -1;

    std::wsmatch m;
    const std::wstring pPr = xml.substr(paragraph, textPos - paragraph);
    if (!std::regex_search(pPr, m, std::wregex(L"<w:ind [^>]*" + attribute + L"=\"(-?\\d+)\"")))
        return -1;
    return std::stoi(m[1].str());
}
}

class OdtToDocxListIndent : public ::testing::Test
{
protected:
    void SetUp() override
    {
        ASSERT_FALSE(package().empty()) << "ODT -> DOCX conversion failed";
    }
};

// margin-left 0.5in + space-before 0.2961in / 0.7882in + min-label-width 0.1965in
TEST_F(OdtToDocxListIndent, LabelWidthAndPositionAddsParagraphMarginToLevel)
{
    EXPECT_EQ(indent(L"Legacy parent", L"w:start"), 1429);
    EXPECT_EQ(indent(L"Legacy child", L"w:start"), 2138);
    EXPECT_EQ(indent(L"Legacy parent", L"w:hanging"), 643);
    EXPECT_EQ(indent(L"Legacy child", L"w:hanging"), 643);
}

// A paragraph without a number in a list item has no hanging label
TEST_F(OdtToDocxListIndent, LabelWidthAndPositionContinuationHasNoHanging)
{
    EXPECT_EQ(indent(L"Legacy continuation", L"w:start"), 1429);
    EXPECT_EQ(indent(L"Legacy continuation", L"w:hanging"), 0);
}

// A note or shape in a list paragraph keeps its own margin
TEST_F(OdtToDocxListIndent, NestedTextInListKeepsParagraphMargin)
{
    EXPECT_EQ(indent(L"Legacy note", L"w:start", L"word/footnotes.xml"), 432);
    EXPECT_EQ(indent(L"Legacy note", L"w:hanging", L"word/footnotes.xml"), 0);
    EXPECT_EQ(indent(L"Legacy shape", L"w:start"), 432);
    EXPECT_EQ(indent(L"Legacy shape", L"w:hanging"), 0);
}

TEST_F(OdtToDocxListIndent, LabelAlignmentKeepsParagraphMargin)
{
    EXPECT_EQ(indent(L"Aligned parent", L"w:start"), 720);
    EXPECT_EQ(indent(L"Aligned child", L"w:start"), 720);
    EXPECT_EQ(indent(L"Aligned parent", L"w:hanging"), 360);
    EXPECT_EQ(indent(L"Aligned child", L"w:hanging"), 360);
}
