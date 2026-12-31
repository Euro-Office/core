// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of the page order. ODF's style:print-page-order is "ttb" (top to bottom, then the
// next columns) by default, like XLSX's pageOrder downThenOver; "ltr" is XLSX's overThenDown and was lost.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// The fixture, saved by LibreOffice: sheet 1 "Across" has a page style with print-page-order="ltr",
	// sheet 2 "Down" one with "ttb".
	std::wstring sheet_xml(int sheet)
	{
		static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/page_order.ods");
		if (dir.empty())
			return std::wstring();
		return read_part(dir, L"xl/worksheets/sheet" + std::to_wstring(sheet) + L".xml");
	}
}

TEST(OdsToXlsxPageOrder, AcrossThenDown)
{
	const std::wstring xml = sheet_xml(1);
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";
	EXPECT_TRUE(is_well_formed(xml));
	const size_t pos = xml.find(L"<pageSetup");
	ASSERT_NE(pos, std::wstring::npos) << "no pageSetup";
	const std::wstring tag = xml.substr(pos, xml.find(L">", pos) - pos);
	EXPECT_NE(tag.find(L" pageOrder=\"overThenDown\""), std::wstring::npos) << std::string(tag.begin(), tag.end());
}

// Control: the default order needs no attribute.
TEST(OdsToXlsxPageOrder, DownThenAcross)
{
	const std::wstring xml = sheet_xml(2);
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";
	EXPECT_EQ(xml.find(L"pageOrder"), std::wstring::npos);
}
