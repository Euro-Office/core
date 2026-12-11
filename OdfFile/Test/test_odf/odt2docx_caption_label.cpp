// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX conversion of the text in front of a number sequence field
// (text:sequence), as in captions: "Figure <text:sequence>1</text:sequence>".
// The converter writes that label as a run of its own. It must keep the space
// between the label and the number (xml:space="preserve") and escape the
// label like any other text.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
std::wstring caption_document()
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/caption_label_text.odt");
    if (dir.empty())
        return L"";
    return read_part(dir, L"word/document.xml");
}
} // namespace

TEST(OdtToDocxCaptionLabel, SpaceBeforeNumberKept)
{
    const std::wstring xml = caption_document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";

    EXPECT_NE(xml.find(L"<w:t xml:space=\"preserve\">Figure </w:t>"), std::wstring::npos);
}

TEST(OdtToDocxCaptionLabel, LabelEscaped)
{
    const std::wstring xml = caption_document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";

    EXPECT_TRUE(is_well_formed(xml));
    EXPECT_NE(xml.find(L"<w:t xml:space=\"preserve\">R&amp;D &lt;draft&gt; </w:t>"), std::wstring::npos);
    EXPECT_NE(xml.find(L": Beta"), std::wstring::npos);
}

TEST(OdtToDocxCaptionLabel, FieldWithoutLabelUnchanged)
{
    const std::wstring xml = caption_document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";

    // The third caption has no text in front of its field: no extra run.
    const size_t gamma = xml.find(L": Gamma");
    ASSERT_NE(gamma, std::wstring::npos);
    const size_t previous_end = xml.rfind(L"</w:p>", gamma);
    ASSERT_NE(previous_end, std::wstring::npos);
    const std::wstring before = xml.substr(previous_end, gamma - previous_end);
    EXPECT_NE(before.find(L"SEQ Figure"), std::wstring::npos);
    EXPECT_EQ(before.find(L"Figure </w:t>"), std::wstring::npos);
}
