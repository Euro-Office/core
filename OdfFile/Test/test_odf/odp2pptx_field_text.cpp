// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// Text fields that DrawingML has no field type for are written by the ODF -> DrawingML converter as the text they
// were saved with (paragraph_elements.cpp, pptx_convert): an author field only when it is fixed (no text:fixed counts
// as fixed, as LibreOffice reads it), a user or database field only when it is displayed, a user-defined field with
// the current value of its document property when there is one. Each check includes the text before the field, so it
// also proves the text landed in the right paragraph.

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
    EXPECT_TRUE(has_text(xml, L"Name: Fixed Author"));
    EXPECT_TRUE(has_text(xml, L"Initials: FXA"));
}

TEST(OdpToPptxFieldText, VariableAuthorFieldsWriteNoSavedText)
{
    const std::wstring xml = slide_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed";
    EXPECT_TRUE(has_text(xml, L"Current:"));
    EXPECT_FALSE(has_text(xml, L"Saved User"));
    EXPECT_FALSE(has_text(xml, L"SVU"));
}

TEST(OdpToPptxFieldText, AuthorFieldsWithoutFixedKeepTheirText)
{
    const std::wstring xml = slide_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed";
    EXPECT_TRUE(has_text(xml, L"Unmarked: Unmarked Name UMI"));
}

TEST(OdpToPptxFieldText, SenderUserAndDatabaseFieldsKeepTheirText)
{
    const std::wstring xml = slide_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed";
    EXPECT_TRUE(has_text(xml, L"Sender: Sender First Sender Company Sender City"));
    EXPECT_TRUE(has_text(xml, L"User: User Value"));
    EXPECT_TRUE(has_text(xml, L"Data: Db Shown"));
}

TEST(OdpToPptxFieldText, HiddenUserAndDatabaseFieldsWriteNoText)
{
    const std::wstring xml = slide_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed";
    // The shown field of the same paragraph is there, so the hidden one was dropped on its own.
    EXPECT_TRUE(has_text(xml, L"User: User Value"));
    EXPECT_FALSE(has_text(xml, L"Hidden Value"));
    EXPECT_TRUE(has_text(xml, L"Data: Db Shown"));
    EXPECT_FALSE(has_text(xml, L"Db Hidden"));
}

TEST(OdpToPptxFieldText, UserDefinedFieldShowsTheDocumentProperty)
{
    // A packaged file: the document properties are read from its meta.xml.
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/field_text_meta.odp");
    ASSERT_FALSE(dir.empty()) << "ODP -> PPTX conversion failed";
    const std::wstring xml = read_part(dir, L"ppt/slides/slide1.xml");
    ASSERT_FALSE(xml.empty()) << "no slide1.xml";
    EXPECT_TRUE(is_well_formed(xml));
    // "Custom" has a value in office:meta, "Missing" has none and keeps its saved text.
    EXPECT_TRUE(has_text(xml, L"Property: Meta Value Stored Value"));
    EXPECT_FALSE(has_text(xml, L"Custom Value"));
}

TEST(OdpToPptxFieldText, ReferenceListAndSheetFieldsKeepTheirText)
{
    const std::wstring xml = slide_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed";
    EXPECT_TRUE(has_text(xml, L"See Sequence One"));
    EXPECT_TRUE(has_text(xml, L"See Bookmark Text"));
    EXPECT_TRUE(has_text(xml, L"Pick Choice Two"));
    EXPECT_TRUE(has_text(xml, L"Sheet Sheet Text"));
}
