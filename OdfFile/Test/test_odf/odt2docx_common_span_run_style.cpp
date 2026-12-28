// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX conversion of a span with a common character style in a paragraph without own text
// properties: the run gets the character style and nothing else, not the run properties of the
// style, paragraph or run that the converter wrote before it.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
std::wstring document()
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/common_span_run_style.odt");
    return dir.empty() ? std::wstring() : read_part(dir, L"word/document.xml");
}

// The w:r element that holds the given text.
std::wstring run_with(const std::wstring& xml, const std::wstring& text)
{
    const size_t at = xml.find(text);
    if (at == std::wstring::npos)
        return L"";
    const size_t begin = xml.rfind(L"<w:r>", at);
    const size_t end   = xml.find(L"</w:r>", at);
    if (begin == std::wstring::npos || end == std::wstring::npos)
        return L"";
    return xml.substr(begin, end + 6 - begin);
}

bool has(const std::wstring& xml, const std::wstring& part)
{
    return xml.find(part) != std::wstring::npos;
}
}

// The first run of the body: the last character style of styles.xml (navy, underlined) must not leak.
TEST(OdtToDocxCommonSpanRunStyle, FirstRunTakesNothingFromTheLastStyle)
{
    const std::wstring xml = document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(xml));

    const std::wstring run = run_with(xml, L">First strong<");
    ASSERT_FALSE(run.empty()) << xml;
    EXPECT_TRUE(has(run, L"<w:rStyle ")) << run;
    EXPECT_FALSE(has(run, L"<w:u ")) << run;
    EXPECT_FALSE(has(run, L"<w:color ")) << run;
}

// A styled run after a paragraph with a bold, struck-through automatic span: no bold, no strike.
TEST(OdtToDocxCommonSpanRunStyle, RunTakesNothingFromTheRunBefore)
{
    const std::wstring xml = document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring run = run_with(xml, L">After auto<");
    ASSERT_FALSE(run.empty()) << xml;
    EXPECT_TRUE(has(run, L"<w:rStyle ")) << run;
    EXPECT_FALSE(has(run, L"<w:b/>")) << run;
    EXPECT_FALSE(has(run, L"<w:strike ")) << run;
}

// The automatic span itself keeps its own properties.
TEST(OdtToDocxCommonSpanRunStyle, AutomaticSpanKeepsItsProperties)
{
    const std::wstring xml = document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring run = run_with(xml, L">Auto bold<");
    ASSERT_FALSE(run.empty()) << xml;
    EXPECT_TRUE(has(run, L"<w:b/>")) << run;
    EXPECT_TRUE(has(run, L"<w:strike ")) << run;
}

// A character style without properties in an automatic paragraph still reaches the run.
TEST(OdtToDocxCommonSpanRunStyle, RunInAnAutomaticParagraphKeepsItsStyle)
{
    const std::wstring xml = document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring run = run_with(xml, L">Marked<");
    ASSERT_FALSE(run.empty()) << xml;
    EXPECT_TRUE(has(run, L"<w:rStyle ")) << run;
}

// The footnote reference run takes the citation body style; it must not take the bold, underlined,
// red automatic span written just before it in the same paragraph.
TEST(OdtToDocxCommonSpanRunStyle, NoteReferenceTakesNothingFromTheRunBefore)
{
    const std::wstring xml = document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring run = run_with(xml, L"<w:footnoteReference ");
    ASSERT_FALSE(run.empty()) << xml;
    EXPECT_TRUE(has(run, L"<w:rStyle ")) << run;
    EXPECT_FALSE(has(run, L"<w:b/>")) << run;
    EXPECT_FALSE(has(run, L"<w:u ")) << run;
    EXPECT_FALSE(has(run, L"<w:color ")) << run;
}

// After an automatic span whose parent is a character style, the next styled run gets exactly one
// w:rStyle, its own.
TEST(OdtToDocxCommonSpanRunStyle, RunAfterAStyledAutomaticSpanHasOneStyle)
{
    const std::wstring xml = document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring before = run_with(xml, L">Auto emphasis<");
    ASSERT_FALSE(before.empty()) << xml;
    EXPECT_TRUE(has(before, L"<w:rStyle ")) << before;

    const std::wstring run = run_with(xml, L">Strong again<");
    ASSERT_FALSE(run.empty()) << xml;
    const size_t first = run.find(L"<w:rStyle ");
    ASSERT_NE(first, std::wstring::npos) << run;
    EXPECT_EQ(run.find(L"<w:rStyle ", first + 1), std::wstring::npos) << run;
    EXPECT_FALSE(has(run, L"<w:color ")) << run;
}
