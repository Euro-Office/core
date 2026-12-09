// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of shapes that sit in a table cell and have an end cell (table:end-cell-address). Their
// svg:x and svg:y are the offset from the top-left corner of the cell that holds them, so the XLSX anchor must start
// in that cell. The start must not be derived from the end cell minus the shape size: the two differ when rows
// between the cells are hidden.

#include "gtest/gtest.h"

#include "common.h"

#include <cstdlib>
#include <string>

namespace
{
	// The fixture: columns 2 cm wide, rows 0.5 cm high; rows 11..14 are hidden in a closed row group.
	// C9  rectangle RectHidden at 1 cm / 0.2 cm, ends in C16 at 1.8 cm / 0.2 cm (hidden rows in between)
	// E9  text frame FrameHidden at 0.5 cm / 0.1 cm, ends in E16 at 1.5 cm / 0.1 cm (hidden rows in between)
	// G2  rectangle RectPlain at 0.5 cm / 0.1 cm, ends in G4 at 1.5 cm / 0.1 cm (no hidden rows)
	// I2  rectangle RectNegative at -1 cm / -0.3 cm, ends in I3 at 0 cm / 0.2 cm (offset left of and above its cell)
	// J2  rectangle RectRoll at 0.5 cm / 0.7 cm, ends in J5 at 1.5 cm / 0.1 cm (offset below its 0.5 cm row)
	// B12 rectangle RectInHidden at 0.5 cm / 0.1 cm, ends in B13 at 1 cm / 0.2 cm (held by a hidden row)
	// A1  rectangle RectClampTop at 0.2 cm / -0.3 cm, ends in A2 at 1 cm / 0.2 cm (starts above the sheet)
	// B1  line LineFarBefore from -20 cm to -14.5 cm at -10 cm, ends in H9 at 1 cm / 0.2 cm (starts far before the sheet)
	// D2  rectangle RectEndBefore at 0.5 cm / 0.3 cm, ends in D2 at 0.2 cm / 0.1 cm (end left of and above the start)
	// Sheet2 has no table:table-column: B2 rectangle RectNoColumns at -1 cm / 0.1 cm, ends in B4 at 0 cm / 0.1 cm;
	// C2 rectangle RectNoColumnsInside at 1 cm / 0.1 cm, ends in C4 at 1.5 cm / 0.1 cm
	// Except for RectPlain, no shape's size equals the distance between its start and its end, so a start derived
	// from the end minus the size fails these tests. Only on an axis where the start lies before the sheet
	// (RectClampTop vertically, LineFarBefore on both axes) is the start the end minus the size.
	std::wstring drawing_xml(const std::wstring& part = L"xl/drawings/drawing1.xml")
	{
		static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/sheet_cell_anchored_shape_start.ods");
		if (dir.empty())
			return std::wstring();
		return read_part(dir, part);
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

TEST(OdsToXlsxCellAnchoredShapeStart, ShapeStartsInItsCellAcrossHiddenRows)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";
	EXPECT_TRUE(is_well_formed(xml));

	const std::wstring anchor = anchor_of(xml, L"RectHidden");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 2, 1.0, 8, 0.2);
	expect_position(anchor, L"to", 2, 1.8, 15, 0.2);
}

TEST(OdsToXlsxCellAnchoredShapeStart, FrameStartsInItsCellAcrossHiddenRows)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	const std::wstring anchor = anchor_of(xml, L"FrameHidden");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 4, 0.5, 8, 0.1);
	expect_position(anchor, L"to", 4, 1.5, 15, 0.1);
}

TEST(OdsToXlsxCellAnchoredShapeStart, ShapeWithoutHiddenRowsKeepsItsAnchors)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	const std::wstring anchor = anchor_of(xml, L"RectPlain");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 6, 0.5, 1, 0.1);
	expect_position(anchor, L"to", 6, 1.5, 3, 0.1);
}

TEST(OdsToXlsxCellAnchoredShapeStart, NegativeOffsetStartsBeforeItsCell)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	const std::wstring anchor = anchor_of(xml, L"RectNegative");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 7, 1.0, 0, 0.2);
	expect_position(anchor, L"to", 8, 0.0, 2, 0.2);
}

TEST(OdsToXlsxCellAnchoredShapeStart, OffsetBelowItsRowStartsInTheNextRow)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	const std::wstring anchor = anchor_of(xml, L"RectRoll");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 9, 0.5, 2, 0.2);
	expect_position(anchor, L"to", 9, 1.5, 4, 0.1);
}

TEST(OdsToXlsxCellAnchoredShapeStart, SheetWithoutColumnsConverts)
{
	const std::wstring xml = drawing_xml(L"xl/drawings/drawing2.xml");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	const std::wstring anchor = anchor_of(xml, L"RectNoColumns");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 0, 0.0, 1, 0.1);

	const std::wstring inside = anchor_of(xml, L"RectNoColumnsInside");
	ASSERT_FALSE(inside.empty());
	expect_position(inside, L"from", 2, 1.0, 1, 0.1);
}

TEST(OdsToXlsxCellAnchoredShapeStart, ShapeInAHiddenRowStartsInThatRow)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	const std::wstring anchor = anchor_of(xml, L"RectInHidden");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 1, 0.5, 11, 0.1);
	EXPECT_LE(value(anchor, L"from", L"row"), value(anchor, L"to", L"row"));
}

TEST(OdsToXlsxCellAnchoredShapeStart, StartAboveTheSheetKeepsItsSize)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// Horizontally the offset fits A1; vertically the start lies above the sheet, so it is the end (row 2 at
	// 0.2 cm = 0.7 cm) minus the 0.5 cm height
	const std::wstring anchor = anchor_of(xml, L"RectClampTop");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 0, 0.2, 0, 0.2);
	expect_position(anchor, L"to", 0, 1.0, 1, 0.2);
}

TEST(OdsToXlsxCellAnchoredShapeStart, StartFarBeforeTheSheetKeepsItsSize)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// The start lies 18 cm left of and 10 cm above the sheet. It must not be clamped to A1, which would stretch the
	// line over columns A..H and rows 1..9: the start is the end (15 cm / 4.2 cm) minus the 5.5 cm x 0 cm size
	const std::wstring anchor = anchor_of(xml, L"LineFarBefore");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 4, 1.5, 8, 0.2);
	expect_position(anchor, L"to", 7, 1.0, 8, 0.2);
}

TEST(OdsToXlsxCellAnchoredShapeStart, ReversedShapeKeepsItsSize)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// The end (D2 0.2 cm / 0.1 cm) is left of and above the start (D2 0.5 cm / 0.3 cm): start and end swap
	const std::wstring anchor = anchor_of(xml, L"RectEndBefore");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 3, 0.2, 1, 0.1);
	expect_position(anchor, L"to", 3, 0.5, 1, 0.3);
}
