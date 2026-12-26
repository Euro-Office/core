// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// Text fields that DrawingML has no field type for are written by the ODF -> DrawingML converter as the text they
// were saved with (paragraph_elements.cpp, pptx_convert), as LibreOffice Impress shows them: an author field only
// when it is fixed, a user field only when it is displayed.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
std::wstring slide_xml()
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/field_text.fodp");
    if (dir.empty())
        return L"";
    return read_part(dir, L"ppt/slides/slide1.xml");
}

bool has_text(const std::wstring & xml, const std::wstring & text)
{
    return xml.find(text) != std::wstring::npos;
}
} // namespace

TEST(OdpToPptxFieldText, FixedAuthorFieldsKeepTheirText)
{
    const std::wstring xml = slide_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed";
    EXPECT_TRUE(is_well_formed(xml));
    EXPECT_TRUE(has_text(xml, L"Fixed Author"));
    EXPECT_TRUE(has_text(xml, L"FXA"));
}

TEST(OdpToPptxFieldText, VariableAuthorFieldsWriteNoSavedText)
{
    const std::wstring xml = slide_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed";
    EXPECT_TRUE(has_text(xml, L"Current:"));
    EXPECT_FALSE(has_text(xml, L"Saved User"));
    EXPECT_FALSE(has_text(xml, L"SVU"));
}

TEST(OdpToPptxFieldText, SenderAndUserFieldsKeepTheirText)
{
    const std::wstring xml = slide_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed";
    EXPECT_TRUE(has_text(xml, L"Sender First"));
    EXPECT_TRUE(has_text(xml, L"Sender Company"));
    EXPECT_TRUE(has_text(xml, L"User Value"));
    EXPECT_TRUE(has_text(xml, L"Custom Value"));
}

TEST(OdpToPptxFieldText, HiddenUserFieldWritesNoText)
{
    const std::wstring xml = slide_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed";
    EXPECT_FALSE(has_text(xml, L"Hidden Value"));
}

TEST(OdpToPptxFieldText, ReferenceListAndSheetFieldsKeepTheirText)
{
    const std::wstring xml = slide_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed";
    EXPECT_TRUE(has_text(xml, L"Sequence One"));
    EXPECT_TRUE(has_text(xml, L"Bookmark Text"));
    EXPECT_TRUE(has_text(xml, L"Choice Two"));
    EXPECT_TRUE(has_text(xml, L"Sheet Text"));
}
