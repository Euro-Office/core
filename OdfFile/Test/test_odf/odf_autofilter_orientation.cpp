// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// Filters of database ranges with table:orientation="column", in both directions, and the
// top/bottom N value written to XLSX. LibreOffice counts the field number of a filter on such a
// range from the first row of the range, not from its first column (ScXMLConditionContext adds
// the first row on import, XMLExportDatabaseRanges subtracts it on export); the filter still
// hides rows by the values of a column.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// sheet_autofilter_orientation.ods, one database range per sheet:
	// 1 Orient:  B3:E9 with table:orientation="column" and field 1 = East (field 1 + row 3 = column D)
	// 2 TopHex:  A1:C5, field 2 top "0x10" values
	// 3 TopFrac: A1:C5, field 2 top "12.7" percent
	// 4 TwoSorts: named ranges with sorts at A1:C5, D1:E5 and G1:H5
	// 5 HugeUp:   A3:D9 with table:orientation="column" and field 2147483647 (shift +2)
	// 6 HugeDown: D1:G7 with table:orientation="column" and field 2147483648 (shift -3)
	// Sheets 1-3 become table parts (xl/tables/table1-3.xml).
	const std::wstring& xlsx_dir()
	{
		static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/sheet_autofilter_orientation.ods");
		return dir;
	}

	std::wstring auto_filter(const std::wstring& part)
	{
		if (xlsx_dir().empty())
			return L"(conversion failed)";
		const std::wstring xml = read_part(xlsx_dir(), part);
		const size_t begin = xml.find(L"<autoFilter");
		if (begin == std::wstring::npos)
			return L"(none)";
		const size_t end = xml.find(L"</autoFilter>", begin);
		if (end == std::wstring::npos)
			return xml.substr(begin, xml.find(L">", begin) + 1 - begin);
		return xml.substr(begin, end + 13 - begin);
	}

	// xlsx_autofilter_column_sort.xlsx, one sheet autoFilter with a sort of columns per sheet:
	// 1 ColSort:     B3:E9, filter on colId 1 (column C) = East, columns sorted by row 4
	// 2 ColSortHigh: A5:D11, filter on colId 0 (column A) = apple, columns sorted by row 6
	const std::wstring& ods_content()
	{
		static const std::wstring xml = []()
		{
			const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/xlsx_autofilter_column_sort.xlsx");
			return dir.empty() ? std::wstring() : read_part(dir, L"content.xml");
		}();
		return xml;
	}

	// The autoFilter of the table part whose autoFilter has the given range.
	std::wstring auto_filter_with_ref(const std::wstring& ref)
	{
		for (int i = 1; i <= 10; ++i)
		{
			const std::wstring filter = auto_filter(L"xl/tables/table" + std::to_wstring(i) + L".xml");
			if (filter.find(L"<autoFilter ref=\"" + ref + L"\"") == 0)
				return filter;
		}
		return L"(none)";
	}

	// The table:database-range element whose range is on the given sheet.
	std::wstring database_range(const std::wstring& sheet)
	{
		const std::wstring& xml = ods_content();
		const size_t attr = xml.find(L"table:target-range-address=\"" + sheet + L".");
		if (attr == std::wstring::npos)
			return L"(none)";
		const size_t start = xml.rfind(L"<table:database-range ", attr);
		const size_t end = xml.find(L"</table:database-range>", attr);
		if (start == std::wstring::npos || end == std::wstring::npos)
			return L"(none)";
		return xml.substr(start, end - start);
	}
}

// Field 1 of B3:E9 with table:orientation="column" is column D (row 3 + 1), colId 2 of the range.
TEST(OdsToXlsx, AutoFilterColumnOrientationCountsFromFirstRow)
{
	const std::wstring filter = auto_filter(L"xl/tables/table1.xml");
	EXPECT_NE(filter.find(L"ref=\"B3:E9\""), std::wstring::npos) << filter;
	EXPECT_NE(filter.find(L"<filterColumn colId=\"2\"><filters><filter val=\"East\"/></filters></filterColumn>"),
		std::wstring::npos) << filter;
	EXPECT_EQ(filter.find(L"colId=\"1\""), std::wstring::npos) << filter;
}

// The N of top/bottom N is written as an integer, whatever form of number the source has.
TEST(OdsToXlsx, AutoFilterTopValueWrittenAsInteger)
{
	EXPECT_EQ(auto_filter(L"xl/tables/table2.xml"),
		L"<autoFilter ref=\"A1:C5\"><filterColumn colId=\"2\"><top10 val=\"16\"/></filterColumn></autoFilter>");
	EXPECT_EQ(auto_filter(L"xl/tables/table3.xml"),
		L"<autoFilter ref=\"A1:C5\"><filterColumn colId=\"2\"><top10 percent=\"1\" val=\"12\"/></filterColumn></autoFilter>");
}

// A sort of columns writes table:orientation="column": the filter on column C of B3:E9 then gets
// field number 0 (column C counted from row 3), the sort key row 4 field number 1.
TEST(XlsxToOds, ColumnSortShiftsFilterFields)
{
	ASSERT_FALSE(ods_content().empty()) << "XLSX -> ODS conversion failed";
	const std::wstring range = database_range(L"ColSort");
	EXPECT_NE(range.find(L"table:orientation=\"column\""), std::wstring::npos) << range;
	EXPECT_NE(range.find(L"<table:filter-condition table:field-number=\"0\" table:value=\"East\""), std::wstring::npos) << range;
	EXPECT_NE(range.find(L"<table:sort-by table:field-number=\"1\""), std::wstring::npos) << range;
}

// Column A of A5:D11 counted from row 5 would be field -4: the filter keeps its field number and
// the sort of columns is left out, so LibreOffice filters the right column.
TEST(XlsxToOds, ColumnSortLeftOutWhenFilterFieldCannotShift)
{
	ASSERT_FALSE(ods_content().empty()) << "XLSX -> ODS conversion failed";
	const std::wstring range = database_range(L"ColSortHigh");
	EXPECT_NE(range.find(L"<table:filter-condition table:field-number=\"0\" table:value=\"apple\""), std::wstring::npos) << range;
	EXPECT_EQ(range.find(L"table:orientation"), std::wstring::npos) << range;
	EXPECT_EQ(range.find(L"<table:sort"), std::wstring::npos) << range;
}

// Three named ranges with sorts on one sheet: one is the table part, the other two would each
// write a worksheet sortState. A worksheet has at most one: the first range keeps it.
TEST(OdsToXlsx, OneSortStatePerWorksheet)
{
	ASSERT_FALSE(xlsx_dir().empty()) << "ODS -> XLSX conversion failed";
	const std::wstring sheet = read_part(xlsx_dir(), L"xl/worksheets/sheet4.xml");
	size_t count = 0;
	for (size_t pos = sheet.find(L"<sortState"); pos != std::wstring::npos; pos = sheet.find(L"<sortState", pos + 1))
		count++;
	EXPECT_EQ(count, 1u) << sheet;
	EXPECT_NE(sheet.find(L"<sortState ref=\"D1:E5\""), std::wstring::npos) << sheet;
}

// A field number far beyond the range, shifted by the first row of a column-oriented range,
// names no column of the range: the autoFilter stays, without a filterColumn.
TEST(OdsToXlsx, AutoFilterHugeFieldNumberIgnored)
{
	ASSERT_FALSE(xlsx_dir().empty()) << "ODS -> XLSX conversion failed";
	const std::wstring up = auto_filter_with_ref(L"A3:D9");
	EXPECT_NE(up, L"(none)");
	EXPECT_EQ(up.find(L"filterColumn"), std::wstring::npos) << up;
	const std::wstring down = auto_filter_with_ref(L"D1:G7");
	EXPECT_NE(down, L"(none)");
	EXPECT_EQ(down.find(L"filterColumn"), std::wstring::npos) << down;
}
