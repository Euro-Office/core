// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of rows after a long run of empty rows. LibreOffice writes every gap of more than 3840 empty
// rows as one repeated row element; the converter skips the rest of the table after such a run, but rows with content
// must still be written.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// The fixture has five sheets:
	// 1 "Gap": A1 "top"; rows 2-5000 one row element with two empty cells, repeated 4999 times; B5001 "after";
	//   rows 5002-5004 one row element with two empty cells of a fill style, repeated 3 times; A5005 the number 7;
	//   rows 5006-5007 one row element with "x" in A, repeated 2 times
	// 2 "PastEnd": A1 "a"; rows 2-1048575 one empty row element repeated 1048574 times; A1048576 "edge", the last row
	//   of an XLSX sheet; A1048577 "beyond", past it
	// 3 "Huge": A1 "x"; one empty row element repeated 4294967295 times, the largest 32-bit count; one row element with
	//   "y" in A, repeated 2 times, past the last row
	// 4 "Bare": A1 "x"; one row element without cells or style repeated 4294967295 times; "y" in A, repeated 2 times
	// 5 "Tail": A1 "x"; one row element without cells repeated 1048570 times (rows 2-1048571); "z" in A, repeated 10 times
	//   from row 1048572: rows 1048572-1048576 exist, the other 5 repetitions are past the last row
	std::wstring converted_part(const std::wstring& part)
	{
		static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/sheet_rows_after_empty_run.ods");
		return dir.empty() ? std::wstring() : read_part(dir, part);
	}

	std::wstring sheet_xml(int sheet)
	{
		return converted_part(L"xl/worksheets/sheet" + std::to_wstring(sheet) + L".xml");
	}

	// The <row> element with r="row", empty if none.
	std::wstring row_xml(const std::wstring& sheet, int row)
	{
		const size_t pos = sheet.find(L"<row r=\"" + std::to_wstring(row) + L"\"");
		if (pos == std::wstring::npos)
			return std::wstring();
		const size_t self_closing = sheet.find(L"/>", pos);
		const size_t start_end = sheet.find(L">", pos);
		if (start_end != std::wstring::npos && self_closing + 1 == start_end)
			return sheet.substr(pos, start_end - pos + 1);
		const size_t end = sheet.find(L"</row>", pos);
		return end == std::wstring::npos ? std::wstring() : sheet.substr(pos, end + 6 - pos);
	}

	// The number of <row> elements of the sheet.
	size_t row_count(const std::wstring& sheet)
	{
		size_t rows = 0;
		for (size_t pos = sheet.find(L"<row "); pos != std::wstring::npos; pos = sheet.find(L"<row ", pos + 1))
			rows++;
		return rows;
	}

	// The text of shared string number index, empty if there is none.
	std::wstring shared_string(int index)
	{
		const std::wstring strings = converted_part(L"xl/sharedStrings.xml");
		size_t pos = 0;
		for (int i = 0; i <= index; i++)
		{
			pos = strings.find(L"<si>", pos);
			if (pos == std::wstring::npos)
				return std::wstring();
			pos += 4;
		}
		const size_t end = strings.find(L"</si>", pos);
		if (end == std::wstring::npos)
			return std::wstring();
		const std::wstring si = strings.substr(pos, end - pos);
		const size_t t = si.find(L"<t");
		const size_t t_begin = t == std::wstring::npos ? std::wstring::npos : si.find(L">", t);
		const size_t t_end = si.find(L"</t>");
		if (t_begin == std::wstring::npos || t_end == std::wstring::npos || t_end < t_begin)
			return std::wstring();
		return si.substr(t_begin + 1, t_end - t_begin - 1);
	}

	// The text of the shared string in cell ref of the row, "(none)" if the row has no such string cell.
	std::wstring string_cell(const std::wstring& row, const std::wstring& ref)
	{
		const size_t pos = row.find(L"<c r=\"" + ref + L"\"");
		if (pos == std::wstring::npos)
			return L"(none)";
		const size_t end = row.find(L"</c>", pos);
		const std::wstring cell = row.substr(pos, end == std::wstring::npos ? std::wstring::npos : end - pos);
		if (cell.find(L"t=\"s\"") == std::wstring::npos)
			return L"(none)";
		const size_t v = cell.find(L"<v>");
		const size_t v_end = cell.find(L"</v>");
		if (v == std::wstring::npos || v_end == std::wstring::npos)
			return L"(none)";
		return shared_string(std::stoi(cell.substr(v + 3, v_end - v - 3)));
	}
}

TEST(OdsToXlsx, RowsWithContentAfterLongEmptyRunAreKept)
{
	const std::wstring sheet = sheet_xml(1);
	ASSERT_FALSE(sheet.empty());
	EXPECT_TRUE(is_well_formed(sheet));

	EXPECT_EQ(string_cell(row_xml(sheet, 1), L"A1"), L"top");
	// The text after the gap stays in its row.
	const std::wstring after = row_xml(sheet, 5001);
	ASSERT_FALSE(after.empty());
	EXPECT_EQ(string_cell(after, L"B5001"), L"after");
	// The number after the empty styled rows stays in its row too.
	const std::wstring number = row_xml(sheet, 5005);
	ASSERT_FALSE(number.empty());
	EXPECT_NE(number.find(L"<c r=\"A5005\""), std::wstring::npos);
	EXPECT_NE(number.find(L"<v>7</v>"), std::wstring::npos);
	// A repeated row with content after the gap is written once per row.
	EXPECT_EQ(string_cell(row_xml(sheet, 5006), L"A5006"), L"x");
	EXPECT_EQ(string_cell(row_xml(sheet, 5007), L"A5007"), L"x");
	// The empty rows of the gap get no row elements, as before, and neither do the empty rows with a cell style after
	// it (their format is not kept).
	EXPECT_TRUE(row_xml(sheet, 2).empty());
	EXPECT_TRUE(row_xml(sheet, 5000).empty());
	EXPECT_TRUE(row_xml(sheet, 5002).empty());
	EXPECT_TRUE(row_xml(sheet, 5004).empty());
}

TEST(OdsToXlsx, RowsPastTheLastSheetRowAreSkipped)
{
	const std::wstring sheet = sheet_xml(2);
	ASSERT_FALSE(sheet.empty());
	EXPECT_TRUE(is_well_formed(sheet));

	EXPECT_EQ(string_cell(row_xml(sheet, 1), L"A1"), L"a");
	// The last row of the sheet is still written, the row after it is not.
	EXPECT_EQ(string_cell(row_xml(sheet, 1048576), L"A1048576"), L"edge");
	EXPECT_TRUE(row_xml(sheet, 1048577).empty());
	EXPECT_EQ(sheet.find(L"1048577"), std::wstring::npos);
}

TEST(OdsToXlsx, HugeEmptyRowRepeatStopsAtTheLastSheetRow)
{
	const std::wstring sheet = sheet_xml(3);
	ASSERT_FALSE(sheet.empty());
	EXPECT_TRUE(is_well_formed(sheet));

	EXPECT_EQ(string_cell(row_xml(sheet, 1), L"A1"), L"x");
	// The rows after the huge run start past the last sheet row and are skipped; the row counter does not wrap, so they
	// are not written over the first rows either.
	size_t rows = 0;
	for (size_t pos = sheet.find(L"<row "); pos != std::wstring::npos; pos = sheet.find(L"<row ", pos + 1))
		rows++;
	EXPECT_EQ(rows, 1u);
	EXPECT_EQ(sheet.find(L"r=\"0\""), std::wstring::npos);
	EXPECT_EQ(sheet.find(L"r=\"-"), std::wstring::npos);
}

TEST(OdsToXlsx, RowsAfterARunWithoutCellsPastTheLastSheetRowAreSkipped)
{
	const std::wstring sheet = sheet_xml(4);
	ASSERT_FALSE(sheet.empty());
	EXPECT_TRUE(is_well_formed(sheet));

	EXPECT_EQ(string_cell(row_xml(sheet, 1), L"A1"), L"x");
	// A run of rows without cells ends at the last sheet row too; the rows after it are not written past it.
	EXPECT_EQ(row_count(sheet), 1u);
	EXPECT_EQ(sheet.find(L"1048577"), std::wstring::npos);
}

TEST(OdsToXlsx, RepeatedRowWithContentStopsAtTheLastSheetRow)
{
	const std::wstring sheet = sheet_xml(5);
	ASSERT_FALSE(sheet.empty());
	EXPECT_TRUE(is_well_formed(sheet));

	EXPECT_EQ(string_cell(row_xml(sheet, 1), L"A1"), L"x");
	// The repetitions up to the last sheet row are written, the ones past it are not.
	EXPECT_EQ(string_cell(row_xml(sheet, 1048572), L"A1048572"), L"z");
	EXPECT_EQ(string_cell(row_xml(sheet, 1048576), L"A1048576"), L"z");
	EXPECT_EQ(row_count(sheet), 6u);
	EXPECT_EQ(sheet.find(L"1048577"), std::wstring::npos);
}
