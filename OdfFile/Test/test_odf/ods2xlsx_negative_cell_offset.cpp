// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of shapes that sit in a table cell with a negative svg:x or svg:y. The offset is measured from
// the top-left corner of that cell, so a negative one starts the shape in a cell before it: the XLSX anchor must go
// back over as many cells as the offset covers, and stop at the first cell of the sheet.

#include "gtest/gtest.h"

#include "common.h"

#include <cstdlib>
#include <string>

namespace
{
	// sheet_negative_cell_offset.ods: columns A..J 2 cm wide (one table:table-column with a repeat count), rows 0.5 cm
	// high, 12 cells per row. Shapes in cells, without an end cell:
	// C3 RectBack        at -1 cm / -0.2 cm, 1 x 1 cm (one cell back)
	// E6 RectBackTwo     at -3 cm / -0.7 cm, 1 x 1 cm (two cells back)
	// B2 RectFar         at -5 cm / -1.2 cm, 6 x 2 cm (left of and above the sheet)
	// L2 RectPastColumns at -1 cm / 0.1 cm,  1 x 1 cm (in a column after the last table:table-column)
	// G2 RectPositive    at 0.5 cm / 0.1 cm, 1 x 1 cm
	// C2 RectEndPastColumns at 0.5 cm / 0.1 cm, end cell L4 at -1 cm / 0.1 cm (end in a column after the last one)
	// sheet_negative_cell_offset_no_columns.ods: no table:table-column, B2 RectNoColumns at -1 cm / 0.1 cm, 1 x 1 cm,
	// C2 RectEndNoColumns at 0.5 cm / 0.1 cm, end cell D4 at -1 cm / 0.1 cm
	// sheet_negative_cell_offset_hidden_rows.ods: columns A..D 2 cm wide, rows 1..9 0.5 cm high, rows 3 and 7..9 hidden:
	// C4 RectOverHidden and C8 RectInHiddenEnd at 0.5 cm / -0.2 cm, 1 x 1 cm; C5 RectEndPastVisible at 0.5 cm / 0.1 cm,
	// end cell C6 (the last visible row), end offset 1.5 cm / 1 cm; D9 RectEndFarBelow at 0.5 cm / 0.1 cm,
	// end cell D2000000 (below the last row of an XLSX sheet), end offset 1 cm / 0.1 cm
	// sheet_negative_cell_offset_no_row_heights.ods: columns A..D 2 cm wide, 5 rows without a style (standard height):
	// C3 RectNoRowHeights at 0.5 cm / -0.2 cm, 1 x 1 cm
	std::wstring drawing_xml(const std::wstring& file)
	{
		const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/" + file);
		if (dir.empty())
			return std::wstring();
		return read_part(dir, L"xl/drawings/drawing1.xml");
	}

	const std::wstring& columns_xml()
	{
		static const std::wstring xml = drawing_xml(L"sheet_negative_cell_offset.ods");
		return xml;
	}

	// The anchor element that holds the shape with this name, empty if none.
	std::wstring anchor_of(const std::wstring& xml, const std::wstring& name)
	{
		const size_t pos = xml.find(L"name=\"" + name + L"\"");
		if (pos == std::wstring::npos)
			return std::wstring();
		const size_t begin = xml.rfind(L"<xdr:twoCellAnchor", pos);
		const size_t end = xml.find(L"</xdr:twoCellAnchor>", pos);
		if (begin == std::wstring::npos || end == std::wstring::npos)
			return std::wstring();
		return xml.substr(begin, end - begin);
	}

	// Text of the first <xdr:tag> after the start of the <xdr:part> element (part is "from" or "to"), -1 if none.
	long value(const std::wstring& anchor, const std::wstring& part, const std::wstring& tag)
	{
		const size_t start = anchor.find(L"<xdr:" + part + L">");
		if (start == std::wstring::npos)
			return -1;
		const std::wstring open = L"<xdr:" + tag + L">";
		const size_t pos = anchor.find(open, start);
		if (pos == std::wstring::npos)
			return -1;
		return std::wcstol(anchor.c_str() + pos + open.size(), nullptr, 10);
	}

	const long emu_per_cm = 360000;
	const long tolerance = emu_per_cm / 100; // x2t converts through points

	void expect_position(const std::wstring& anchor, const std::wstring& part, long col, double colOff_cm, long row,
						 double rowOff_cm)
	{
		const std::string where(part.begin(), part.end());
		EXPECT_EQ(value(anchor, part, L"col"), col) << where;
		EXPECT_NEAR(value(anchor, part, L"colOff"), colOff_cm * emu_per_cm, tolerance) << where;
		EXPECT_EQ(value(anchor, part, L"row"), row) << where;
		EXPECT_NEAR(value(anchor, part, L"rowOff"), rowOff_cm * emu_per_cm, tolerance) << where;
	}
}

TEST(OdsToXlsxNegativeCellOffset, OneCellBack)
{
	const std::wstring& xml = columns_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";
	EXPECT_TRUE(is_well_formed(xml));

	const std::wstring anchor = anchor_of(xml, L"RectBack");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 1, 1.0, 1, 0.3);
	expect_position(anchor, L"to", 2, 0.0, 3, 0.3);
}

TEST(OdsToXlsxNegativeCellOffset, TwoCellsBack)
{
	const std::wstring& xml = columns_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	const std::wstring anchor = anchor_of(xml, L"RectBackTwo");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 2, 1.0, 3, 0.3);
	expect_position(anchor, L"to", 3, 0.0, 5, 0.3);
}

TEST(OdsToXlsxNegativeCellOffset, StartBeforeTheSheetIsClamped)
{
	const std::wstring& xml = columns_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// The shape starts 3 cm left of and 0.7 cm above the sheet: it moves to the top-left corner of A1 and keeps its
	// size of 6 x 2 cm (columns are 2 cm wide, rows 0.5 cm high)
	const std::wstring anchor = anchor_of(xml, L"RectFar");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 0, 0.0, 0, 0.0);
	EXPECT_NEAR(value(anchor, L"to", L"col") * 2 * emu_per_cm + value(anchor, L"to", L"colOff"), 6 * emu_per_cm,
				tolerance);
	EXPECT_NEAR(value(anchor, L"to", L"row") * emu_per_cm / 2 + value(anchor, L"to", L"rowOff"), 2 * emu_per_cm,
				tolerance);
}

TEST(OdsToXlsxNegativeCellOffset, CellAfterTheLastColumnElement)
{
	const std::wstring& xml = columns_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// Columns after the last table:table-column have the width of the last one
	const std::wstring anchor = anchor_of(xml, L"RectPastColumns");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 10, 1.0, 1, 0.1);

	// The end is 22 cm from the left edge: column 10 at 2 cm and column 11 at 0 cm are the same place
	EXPECT_NEAR(value(anchor, L"to", L"col") * 2 * emu_per_cm + value(anchor, L"to", L"colOff"), 22 * emu_per_cm,
				tolerance);
	EXPECT_EQ(value(anchor, L"to", L"row"), 3);
}

TEST(OdsToXlsxNegativeCellOffset, PositiveOffsetIsUnchanged)
{
	const std::wstring& xml = columns_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	const std::wstring anchor = anchor_of(xml, L"RectPositive");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 6, 0.5, 1, 0.1);
	expect_position(anchor, L"to", 6, 1.5, 3, 0.1);
}

TEST(OdsToXlsxNegativeCellOffset, SheetWithoutColumnsConverts)
{
	const std::wstring xml = drawing_xml(L"sheet_negative_cell_offset_no_columns.ods");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";
	EXPECT_TRUE(is_well_formed(xml));

	// Without table:table-column no column has a width, so the start goes back to the first column
	const std::wstring anchor = anchor_of(xml, L"RectNoColumns");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 0, 0.0, 1, 0.1);
}

TEST(OdsToXlsxNegativeCellOffset, EndCellAfterTheLastColumnElement)
{
	const std::wstring& xml = columns_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// The end goes back from column 11 (after the last table:table-column) by half a column of 2 cm
	const std::wstring anchor = anchor_of(xml, L"RectEndPastColumns");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 2, 0.5, 1, 0.1);
	expect_position(anchor, L"to", 10, 1.0, 3, 0.1);
}

TEST(OdsToXlsxNegativeCellOffset, EndCellInSheetWithoutColumns)
{
	const std::wstring xml = drawing_xml(L"sheet_negative_cell_offset_no_columns.ods");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// The end path converts too. No column has a width, so only the rows are checked: the end stays in row 4.
	const std::wstring anchor = anchor_of(xml, L"RectEndNoColumns");
	ASSERT_FALSE(anchor.empty());
	EXPECT_EQ(value(anchor, L"to", L"row"), 3);
	EXPECT_NEAR(value(anchor, L"to", L"rowOff"), 0.1 * emu_per_cm, tolerance);
}

TEST(OdsToXlsxNegativeCellOffset, EndAfterHiddenRowsAtTheEnd)
{
	const std::wstring xml = drawing_xml(L"sheet_negative_cell_offset_hidden_rows.ods");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";
	EXPECT_TRUE(is_well_formed(xml));

	// The shape sits in row 8, one of the hidden rows 7 to 9 at the end of the sheet: the start goes back to row 6,
	// the last visible one
	const std::wstring anchor = anchor_of(xml, L"RectInHiddenEnd");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 2, 0.5, 5, 0.3);

	// The end is after the hidden rows, which have no height: the row after them
	expect_position(anchor, L"to", 2, 1.5, 9, 0.0);
}

TEST(OdsToXlsxNegativeCellOffset, EndPastTheLastVisibleRow)
{
	const std::wstring xml = drawing_xml(L"sheet_negative_cell_offset_hidden_rows.ods");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";
	EXPECT_TRUE(is_well_formed(xml));

	// The end cell C6 is the last visible row, and its end offset of 1 cm reaches past its 0.5 cm into the hidden rows 7
	// to 9 at the end of the sheet, which have no height: the end is at the bottom of row 6 (the top of row 7), not at
	// the top of row 6
	const std::wstring anchor = anchor_of(xml, L"RectEndPastVisible");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 2, 0.5, 4, 0.1);
	expect_position(anchor, L"to", 2, 1.5, 6, 0.0);
}

TEST(OdsToXlsxNegativeCellOffset, EndCellBelowTheSheetAfterHiddenRows)
{
	const std::wstring xml = drawing_xml(L"sheet_negative_cell_offset_hidden_rows.ods");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";
	EXPECT_TRUE(is_well_formed(xml));

	// The end cell D2000000 lies after the hidden rows at the end of the sheet and below its last row (1048576): the
	// end stays in that last row, not in row 2000000
	const std::wstring anchor = anchor_of(xml, L"RectEndFarBelow");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"to", 3, 1.0, 1048575, 0.0);
}

TEST(OdsToXlsxNegativeCellOffset, SheetWithoutRowHeights)
{
	const std::wstring xml = drawing_xml(L"sheet_negative_cell_offset_no_row_heights.ods");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";
	EXPECT_TRUE(is_well_formed(xml));

	// No table:table-row has a style, so no row has a height: the rows count with the standard height of LibreOffice,
	// 12.8 pt. The start goes back from row 2 into row 1, the end lies 1 cm further down in row 3
	const double row_cm = 12.8 / 72 * 2.54;
	const std::wstring anchor = anchor_of(xml, L"RectNoRowHeights");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 2, 0.5, 1, row_cm - 0.2);
	expect_position(anchor, L"to", 2, 1.5, 3, row_cm - 0.2 + 1.0 - 2 * row_cm);
}

TEST(OdsToXlsxNegativeCellOffset, BackOverAHiddenRow)
{
	const std::wstring xml = drawing_xml(L"sheet_negative_cell_offset_hidden_rows.ods");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// The shape is in row 4 at -0.2 cm. Row 3 is hidden and has no height, so the start goes back over it into
	// row 2, 0.3 cm below its top; the end is 1 cm further down, in row 5
	const std::wstring anchor = anchor_of(xml, L"RectOverHidden");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 2, 0.5, 1, 0.3);
	expect_position(anchor, L"to", 2, 1.5, 4, 0.3);
}
