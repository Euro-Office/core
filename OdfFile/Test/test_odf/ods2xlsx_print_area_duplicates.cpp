// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of print areas that an ODS also holds as sheet-local named ranges called
// "_xlnm.Print_Area" (XLSX -> ODS conversions write the print area both as table:print-ranges and as such a
// named range). Each sheet gets exactly one _xlnm.Print_Area defined name: table:print-ranges when the sheet has
// it, else the named range. No second definition and no renamed copy (_xlnm.Print_Area_1, ...) is written, so
// saving such a file again does not add a name per sheet each time.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// The fixture has five sheets, each with A1 "x" and a sheet-local named range "_xlnm.Print_Area"
	// (range-usable-as print-range):
	// 1 "First"  print-ranges A1:B2, named range A1:B2 (the same area);
	// 2 "Second" print-ranges A1:C3, named range A1:A1 (out of date), plus a named range "Total" B1:B2;
	// 3 "Third"  no print-ranges, named range A1:B2;
	// 4 "Fourth" no print-ranges, named range A1:C1;
	// 5 "Fifth"  print-ranges A1:D4, named range A1:A1 spelled "_xlnm.print_area".
	std::wstring workbook()
	{
		static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/sheet_print_area_duplicates.ods");
		return dir.empty() ? std::wstring() : read_part(dir, L"xl/workbook.xml");
	}

	size_t count(const std::wstring& xml, const std::wstring& what)
	{
		size_t n = 0;
		for (size_t pos = xml.find(what); pos != std::wstring::npos; pos = xml.find(what, pos + what.size()))
			n++;
		return n;
	}

	std::wstring print_area_start(int index)
	{
		return L"<definedName name=\"_xlnm.Print_Area\" localSheetId=\"" + std::to_wstring(index) + L"\">";
	}

	// The text of the first _xlnm.Print_Area defined name of sheet index (0-based), empty if there is none.
	std::wstring print_area(int index)
	{
		const std::wstring xml = workbook();
		const std::wstring start = print_area_start(index);
		const size_t pos = xml.find(start);
		if (pos == std::wstring::npos)
			return std::wstring();
		const size_t end = xml.find(L"</definedName>", pos);
		return end == std::wstring::npos ? std::wstring() : xml.substr(pos + start.size(), end - pos - start.size());
	}
}

TEST(OdsToXlsx, PrintAreaIsDefinedOncePerSheet)
{
	const std::wstring xml = workbook();
	ASSERT_FALSE(xml.empty());
	EXPECT_EQ(count(xml, print_area_start(0)), 1u) << xml;
	EXPECT_EQ(count(xml, print_area_start(1)), 1u) << xml;
	EXPECT_EQ(count(xml, print_area_start(2)), 1u) << xml;
	EXPECT_EQ(count(xml, print_area_start(3)), 1u) << xml;
	EXPECT_EQ(count(xml, print_area_start(4)), 1u) << xml;
	EXPECT_EQ(xml.find(L"_xlnm.Print_Area_"), std::wstring::npos) << xml;
	// built-in names are case-insensitive: "_xlnm.print_area" is the same name
	EXPECT_EQ(xml.find(L"_xlnm.print_area"), std::wstring::npos) << xml;
}

TEST(OdsToXlsx, PrintAreaPrefersTablePrintRanges)
{
	ASSERT_FALSE(workbook().empty());
	EXPECT_EQ(print_area(0), L"First!$A$1:$B$2");
	// table:print-ranges wins over the out-of-date named range
	EXPECT_EQ(print_area(1), L"Second!$A$1:$C$3");
	EXPECT_EQ(print_area(4), L"Fifth!$A$1:$D$4");
}

TEST(OdsToXlsx, PrintAreaComesFromTheNamedRangeWithoutTablePrintRanges)
{
	ASSERT_FALSE(workbook().empty());
	// every sheet keeps its own print area, not only the first such sheet
	EXPECT_EQ(print_area(2), L"Third!$A$1:$B$2");
	EXPECT_EQ(print_area(3), L"Fourth!$A$1:$C$1");
}

TEST(OdsToXlsx, OtherSheetLocalNamesNextToThePrintAreaStay)
{
	const std::wstring xml = workbook();
	ASSERT_FALSE(xml.empty());
	EXPECT_NE(xml.find(L"<definedName name=\"Total\" localSheetId=\"1\">Second!$B$1:$B$2</definedName>"),
			  std::wstring::npos)
		<< xml;
}
