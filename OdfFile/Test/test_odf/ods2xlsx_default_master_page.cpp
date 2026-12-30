// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX: a sheet without a table style, or whose table style names no master page, is printed
// with the master page "Default", as in LibreOffice: its header, footer and page layout.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// The fixture has master pages "Default" (2 cm margins, header "Default header") and "Other"
	// (1 cm margins, header "Other header"), and one sheet per case:
	// 1 no table:style-name
	// 2 a table style without style:master-page-name
	// 3 a table style on "Other"
	std::wstring sheet_xml(int sheet)
	{
		static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/sheet_default_master_page.ods");
		if (dir.empty())
			return std::wstring();
		return read_part(dir, L"xl/worksheets/sheet" + std::to_wstring(sheet) + L".xml");
	}

	// pageMargins/@name in inches, or -1 if the element or the attribute is missing.
	double margin(const std::wstring& sheet, const std::wstring& name)
	{
		const size_t tag = sheet.find(L"<pageMargins ");
		if (tag == std::wstring::npos)
			return -1;
		const std::wstring key = L" " + name + L"=\"";
		const size_t pos = sheet.find(key, tag);
		if (pos == std::wstring::npos || pos > sheet.find(L">", tag))
			return -1;
		return std::stod(sheet.substr(pos + key.size()));
	}

	bool contains(const std::wstring& xml, const std::wstring& text)
	{
		return xml.find(text) != std::wstring::npos;
	}

	const double cm1 = 1 / 2.54;
}

TEST(OdsToXlsxDefaultMasterPage, SheetWithoutTableStyle)
{
	const std::wstring sheet = sheet_xml(1);
	ASSERT_FALSE(sheet.empty()) << "ODS -> XLSX conversion failed";
	EXPECT_TRUE(is_well_formed(sheet));

	EXPECT_TRUE(contains(sheet, L"Default header")) << sheet;
	EXPECT_NEAR(margin(sheet, L"left"), 2 * cm1, 1e-3);
}

TEST(OdsToXlsxDefaultMasterPage, TableStyleWithoutMasterPage)
{
	const std::wstring sheet = sheet_xml(2);
	ASSERT_FALSE(sheet.empty()) << "ODS -> XLSX conversion failed";
	EXPECT_TRUE(is_well_formed(sheet));

	EXPECT_TRUE(contains(sheet, L"Default header")) << sheet;
	EXPECT_NEAR(margin(sheet, L"left"), 2 * cm1, 1e-3);
}

// A master page named by the table style still wins.
TEST(OdsToXlsxDefaultMasterPage, TableStyleWithMasterPage)
{
	const std::wstring sheet = sheet_xml(3);
	ASSERT_FALSE(sheet.empty()) << "ODS -> XLSX conversion failed";
	EXPECT_TRUE(is_well_formed(sheet));

	EXPECT_TRUE(contains(sheet, L"Other header")) << sheet;
	EXPECT_FALSE(contains(sheet, L"Default header"));
	EXPECT_NEAR(margin(sheet, L"left"), cm1, 1e-3);
}
