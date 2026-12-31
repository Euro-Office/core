// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of sheet names in references. ODF allows sheet names with symbols without quotes (Sheet-A.A1) and
// separates the ranges of a print area with spaces; an OOXML reference needs quotes around every sheet name that is not
// a plain word, and joins ranges with ',' (a space is the intersection operator). Pivot tables name their source sheet in
// a plain attribute, without those quotes.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// The fixture has five sheets, each with A1 "x" and a print range:
	// 1 "Sheet-A" A1:B2; 2 "Data_(2)" A1:C3; 3 "Two Areas" A1:B2 and A5:B6; 4 "Plain" A1:A3; 5 "2024" A1:A2
	std::wstring workbook()
	{
		static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/sheet_print_area_names.ods");
		return dir.empty() ? std::wstring() : read_part(dir, L"xl/workbook.xml");
	}

	// The text of the _xlnm.Print_Area defined name of sheet index (0-based), empty if there is none.
	std::wstring print_area(int index)
	{
		const std::wstring xml = workbook();
		const std::wstring start = L"<definedName name=\"_xlnm.Print_Area\" localSheetId=\"" + std::to_wstring(index) + L"\">";
		const size_t pos = xml.find(start);
		if (pos == std::wstring::npos)
			return std::wstring();
		const size_t end = xml.find(L"</definedName>", pos);
		return end == std::wstring::npos ? std::wstring() : xml.substr(pos + start.size(), end - pos - start.size());
	}
}

TEST(OdsToXlsx, PrintAreaQuotesSheetNamesThatAreNotPlainWords)
{
	ASSERT_FALSE(workbook().empty());
	EXPECT_EQ(print_area(0), L"&apos;Sheet-A&apos;!$A$1:$B$2");
	EXPECT_EQ(print_area(1), L"&apos;Data_(2)&apos;!$A$1:$C$3");
	EXPECT_EQ(print_area(4), L"&apos;2024&apos;!$A$1:$A$2");
	// a plain name stays without quotes
	EXPECT_EQ(print_area(3), L"Plain!$A$1:$A$3");
}

TEST(OdsToXlsx, PrintAreaWithTwoRangesIsAUnion)
{
	ASSERT_FALSE(workbook().empty());
	EXPECT_EQ(print_area(2), L"&apos;Two Areas&apos;!$A$1:$B$2,&apos;Two Areas&apos;!$A$5:$B$6");
}

// The fixture has three data pilots, each with its source sheet and its own target sheet: "Übersicht" -> "Ausgabe"
// (ODF writes the names bare), "Data Src" -> "Out 1" and "Bob's" -> "Bob's Out" (quoted in ODF, the apostrophe doubled).
TEST(OdsToXlsx, PivotSourceSheetNameHasNoQuotes)
{
	const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/sheet_pivot_source_names.ods");
	ASSERT_FALSE(dir.empty());
	const std::wstring cache1 = read_part(dir, L"xl/pivotCache/pivotCacheDefinition1.xml");
	const std::wstring cache2 = read_part(dir, L"xl/pivotCache/pivotCacheDefinition2.xml");
	const std::wstring cache3 = read_part(dir, L"xl/pivotCache/pivotCacheDefinition3.xml");
	EXPECT_NE(cache1.find(L"<worksheetSource ref=\"A1:B4\" sheet=\"\u00DCbersicht\"/>"), std::wstring::npos) << cache1;
	EXPECT_NE(cache2.find(L"<worksheetSource ref=\"A1:B4\" sheet=\"Data Src\"/>"), std::wstring::npos) << cache2;
	EXPECT_NE(cache3.find(L"<worksheetSource ref=\"A1:B4\" sheet=\"Bob&apos;s\"/>"), std::wstring::npos) << cache3;
	// the pivot table on "Bob's Out" (sheet 6) is attached to its sheet
	EXPECT_NE(read_part(dir, L"xl/worksheets/_rels/sheet6.xml.rels").find(L"pivotTable3.xml"), std::wstring::npos);
}
