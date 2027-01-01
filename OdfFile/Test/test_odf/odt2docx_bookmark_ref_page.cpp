// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX: a text:bookmark-ref that shows the page of its bookmark becomes a PAGEREF field.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	std::wstring document()
	{
		static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/bookmark_ref_page.odt");
		return dir.empty() ? std::wstring() : read_part(dir, L"word/document.xml");
	}
}

TEST(OdtToDocxBookmarkRef, PageFormatIsPageRef)
{
	const std::wstring xml = document();
	ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
	EXPECT_TRUE(is_well_formed(xml));
	EXPECT_NE(xml.find(L"<w:instrText>PAGEREF target \\h</w:instrText>"), std::wstring::npos);
	EXPECT_NE(xml.find(L"PAGENUM"), std::wstring::npos);
}

// The other formats keep their REF field.
TEST(OdtToDocxBookmarkRef, OtherFormatsStayRef)
{
	const std::wstring xml = document();
	ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
	EXPECT_NE(xml.find(L"<w:instrText>REF target \\h \\p</w:instrText>"), std::wstring::npos);
	EXPECT_NE(xml.find(L"<w:instrText>REF target \\h</w:instrText>"), std::wstring::npos);
	EXPECT_NE(xml.find(L"ABOVE"), std::wstring::npos);
	EXPECT_NE(xml.find(L"TARGETTEXT"), std::wstring::npos);
}
