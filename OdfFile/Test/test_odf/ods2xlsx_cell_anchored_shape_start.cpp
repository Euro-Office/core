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
	// D2  rectangle RectEndBefore at 0.5 cm / 0.3 cm, ends in D2 at 0.2 cm / 0.1 cm (end left of and above the start)
	// Lines, whose end cell is ignored:
	// B1  line LineFarBefore from -20 cm to -14.5 cm at -10 cm, ends in H9 at 1 cm / 0.2 cm (wholly before the sheet)
	// J1  line LineInJ1 from -17 cm to -11.5 cm at 0.2 cm, ends in H9 at 1 cm / 0.2 cm (end cell does not match)
	// H2  line LineUpRight from 0.5 cm / 1.2 cm to 1.5 cm / 0.2 cm, ends in H4 at 1.5 cm / 0.2 cm (end cell matches)
	// G9  line LineHidden from 0.5 cm / 0.2 cm to 0.5 cm / 3.7 cm, ends in G16 at 0.5 cm / 0.2 cm (crosses the hidden
	//     rows, which its coordinates count at their full height)
	// G10 line LineStartBelowHidden from 0.5 cm / 3.2 cm to 1.5 cm / 3.4 cm, ends in G16 at 1.5 cm / 0.4 cm (its start
	//     offset crosses the hidden rows)
	// A6  line LineFarOutside from 0.5 cm / 0.1 cm to 9999999999 cm / 9999999999 cm, ends in B7 at 1 cm / 0.2 cm (ends far
	//     right of and below the last cell an XLSX sheet can hold)
	// B12 line LineInHidden from 0.5 cm / 1.2 cm to 1.5 cm / 1.2 cm, ends in B14 at 1.5 cm / 0.2 cm (flat, held by a hidden
	//     row; its coordinates count the hidden rows at their full height)
	// H9  picture PictureAfterLine at 0.5 cm / 0.1 cm, 1 x 1 cm, ends in H16 at 1.5 cm / 0.1 cm (converted right after
	//     the G9 line; its size does not match its end cell, which decides as for every shape that is not a line)
	// Sheet2 has no table:table-column: B2 rectangle RectNoColumns at -1 cm / 0.1 cm, ends in B4 at 0 cm / 0.1 cm;
	// C2 rectangle RectNoColumnsInside at 1 cm / 0.1 cm, ends in C4 at 1.5 cm / 0.1 cm; D2 line LineNoColumns from
	// 0.5 cm / 0.1 cm to 1.5 cm / 0.6 cm, ends in D4 at 1.5 cm / 0.1 cm (its coordinates end in row 3, its end cell in row 4)
	// Sheet3 (columns 2 cm, rows 0.5 cm): A1 rectangle RectFarBelowCell at 0.5 cm / 9999999999 cm, 1 x 1 cm, no end
	// cell (lies far below the last row an XLSX sheet can hold)
	// Rows without a row height have the standard height of LibreOffice, 12.8 pt (0.4516 cm), on Sheet4 and Sheet6..8.
	// Sheet4 (columns 2 cm, rows without a row height): B2 rectangle RectNoRowHeights at 0.5 cm / 0.3 cm, ends in C3
	// at 0.5 cm / 0.1 cm; B2 line LineNoRowHeights from 0.5 cm / 0.3 cm to 2.5 cm / 1 cm, ends in D3 at 0.5 cm / 0.4 cm
	// (its coordinates end in C4, its end cell is D3)
	// Sheet5 (columns 2 cm, rows 0.5 cm): each at 0.5 cm / 0.1 cm, 1 x 1 cm, ends in row 4 at 1.5 cm / 0.1 cm:
	// B2 rectangle RectProtectSize (style:protect "size"), C2 rectangle RectProtectPosition (style:protect "position"),
	// D2 text frame FrameProtectSize (style:protect "position size"), E2 line LineProtectSize (style:protect "size") from
	// 0.5 cm / 0.1 cm to 1.5 cm / 1.1 cm
	// Sheet6 (columns 2 cm, rows 1..2 0.5 cm, rows 3..5 without a row height): B2 line LineIntoRowsWithoutHeight from
	// 0.5 cm / 0.3 cm to 1.5 cm / 1 cm, ends in C3 at 1.5 cm / 0.1 cm (starts in a row with a height, its coordinates
	// end below the rows that have one)
	// Sheet7 (columns 2 cm, rows 1..2 0.5 cm, rows 3..4 without a row height, rows 5..10 0.5 cm): B2 line
	// LineAcrossRowsWithoutHeight from 0.5 cm / 0.1 cm to 1.5 cm / 2.5 cm, ends in B7 at 1.5 cm / 0.096 cm; C2
	// rectangle RectAcrossRowsWithoutHeight at 0.5 cm / 0.1 cm, 1 x 2.4 cm, ends in C7 at 1.5 cm / 0.096 cm
	// Sheet8 (columns 2 cm, rows 1..3 without a row height, rows 4..10 0.5 cm): B2 rectangle RectBeforeSizedRows at
	// 0.5 cm / 0.3 cm, ends in C3 at 0.5 cm / 0.1 cm; C2 line LineBeforeSizedRows from 0.5 cm / 0.3 cm to 2.5 cm /
	// 0.55 cm, ends in D3 at 0.5 cm / 0.1 cm
	// Sheet9 (columns 2 cm, rows 1..2 0.5 cm, rows 3..4 of height 0): B2 rectangle RectZeroHeightRows at
	// 0.5 cm / 0.3 cm, 2 x 0.5 cm, and B2 line LineZeroHeightRows from 0.5 cm / 0.3 cm to 2.5 cm / 0.8 cm, both end
	// in C4 at 0.5 cm / 0.1 cm
	// Except for RectPlain, LineUpRight, LineInHidden, LineNoColumns, LineNoRowHeights, LineIntoRowsWithoutHeight,
	// the Sheet5 shapes and the Sheet7 and Sheet8 shapes other than RectBeforeSizedRows, no shape's start is its end
	// minus its size, so a start derived that way fails these tests (RectClampTop only vertically). RectPlain and
	// LineUpRight guard documents whose sizes match; the other lines check where a line's start and end come from
	// (its coordinates, or its cells where they have no size); the Sheet5 shapes only check editAs. The expected
	// positions on Sheet4 and Sheet6..8 are those LibreOffice writes when it saves the fixture as XLSX. LibreOffice
	// stores a row of 0.5 cm as 283 twips (0.4992 cm), so some of its offsets are 0.001 cm larger than those computed
	// with 0.5 cm in the comments below.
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

	// The editAs attribute of an anchor element from anchor_of, empty if it has none.
	std::wstring edit_as(const std::wstring& anchor)
	{
		const std::wstring attr = L"editAs=\"";
		const size_t tag_end = anchor.find(L'>');
		const size_t pos = anchor.find(attr);
		if (pos == std::wstring::npos || pos > tag_end)
			return std::wstring();
		const size_t begin = pos + attr.size();
		const size_t end = anchor.find(L'"', begin);
		if (end == std::wstring::npos)
			return std::wstring();
		return anchor.substr(begin, end - begin);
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

TEST(OdsToXlsxCellAnchoredShapeStart, StartAboveTheSheetIsClamped)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// Horizontally the offset fits A1; vertically the start lies above the sheet and starts at the top of row 1.
	// The shape spans from its start to its end cell; its svg:height is not used
	const std::wstring anchor = anchor_of(xml, L"RectClampTop");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 0, 0.2, 0, 0.0);
	expect_position(anchor, L"to", 0, 1.0, 1, 0.2);
}

TEST(OdsToXlsxCellAnchoredShapeStart, LineBeforeTheSheetCollapsesAtTheCorner)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// The line lies wholly 12.5 cm left of and 10 cm above the sheet. Its end cell H9 is ignored, so it is not
	// stretched over columns A..H and rows 1..9, and not moved next to H9 either: both ends clamp to A1
	const std::wstring anchor = anchor_of(xml, L"LineFarBefore");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 0, 0.0, 0, 0.0);
	expect_position(anchor, L"to", 0, 0.0, 0, 0.0);
	// and so does its size: nothing of it is left on the sheet. A shape of size 0 is written without <a:ext>
	EXPECT_NE(anchor.find(L"<a:xfrm>"), std::wstring::npos);
	EXPECT_EQ(anchor.find(L"<a:ext "), std::wstring::npos);
}

TEST(OdsToXlsxCellAnchoredShapeStart, LineFollowsItsCoordinatesNotItsEndCell)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// J1 starts at 18 cm: the line runs from 1 cm to 6.5 cm in row 1, 0.2 cm down. Its end cell H9 does not match
	// these coordinates and must not turn the horizontal line into a diagonal down to row 9
	const std::wstring anchor = anchor_of(xml, L"LineInJ1");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 0, 1.0, 0, 0.2);
	expect_position(anchor, L"to", 3, 0.5, 0, 0.2);
}

TEST(OdsToXlsxCellAnchoredShapeStart, LineGoingUpKeepsItsAnchors)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// The line runs from H2 + 0.5 cm / 1.2 cm up to H2 + 1.5 cm / 0.2 cm: the anchor spans its bounding box,
	// H2 + 0.2 cm .. H4 + 0.2 cm, and the direction is kept as a vertical flip
	const std::wstring anchor = anchor_of(xml, L"LineUpRight");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 7, 0.5, 1, 0.2);
	expect_position(anchor, L"to", 7, 1.5, 3, 0.2);
	EXPECT_NE(anchor.find(L"flipV="), std::wstring::npos);
	EXPECT_EQ(anchor.find(L"flipH="), std::wstring::npos);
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

TEST(OdsToXlsxCellAnchoredShapeStart, LineAcrossHiddenRowsEndsAtItsCoordinates)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// The line runs 3.5 cm down from G9 + 0.2 cm. Its coordinates count the hidden rows 11..14 at their full height,
	// so it ends in G16 + 0.2 cm, not four rows further down
	const std::wstring anchor = anchor_of(xml, L"LineHidden");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 6, 0.5, 8, 0.2);
	expect_position(anchor, L"to", 6, 0.5, 15, 0.2);
}

TEST(OdsToXlsxCellAnchoredShapeStart, LineStartAcrossHiddenRows)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// The start offset of 3.2 cm from G10 crosses the hidden rows as well: G16 + 0.2 cm .. G16 + 0.4 cm
	const std::wstring anchor = anchor_of(xml, L"LineStartBelowHidden");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 6, 0.5, 15, 0.2);
	expect_position(anchor, L"to", 6, 1.5, 15, 0.4);
}

TEST(OdsToXlsxCellAnchoredShapeStart, PictureAfterALineEndsInItsEndCell)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// The picture is converted right after the G9 line and is not placed like a line: it ends in its end cell H16
	const std::wstring anchor = anchor_of(xml, L"PictureAfterLine");
	ASSERT_FALSE(anchor.empty());
	EXPECT_NE(anchor.find(L"<xdr:pic>"), std::wstring::npos);
	expect_position(anchor, L"from", 7, 0.5, 8, 0.1);
	expect_position(anchor, L"to", 7, 1.5, 15, 0.1);
}

TEST(OdsToXlsxCellAnchoredShapeStart, LinePastTheSheetEndsInItsLastCell)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";
	EXPECT_TRUE(is_well_formed(xml));

	const std::wstring anchor = anchor_of(xml, L"LineFarOutside");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 0, 0.5, 5, 0.1);
	// the end is clamped to the far corner of the last column (XFD) and row (1048576), as LibreOffice exports it; the
	// offsets are the size of the sheet's last column (2 cm) and row (0.5 cm)
	expect_position(anchor, L"to", 16383, 2.0, 1048575, 0.5);
}

TEST(OdsToXlsxCellAnchoredShapeStart, ShapeFarBelowTheSheetEndsInItsLastRow)
{
	const std::wstring xml = drawing_xml(L"xl/drawings/drawing3.xml");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";
	EXPECT_TRUE(is_well_formed(xml));

	// both corners are clamped to the far edge of the last row (1048576), as for a line past the sheet; the offset is
	// the size of the sheet's last row (0.5 cm)
	const std::wstring anchor = anchor_of(xml, L"RectFarBelowCell");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 0, 0.5, 1048575, 0.5);
	expect_position(anchor, L"to", 0, 1.5, 1048575, 0.5);
}

TEST(OdsToXlsxCellAnchoredShapeStart, ShapeOnRowsWithoutHeightStaysInTheSheet)
{
	const std::wstring xml = drawing_xml(L"xl/drawings/drawing4.xml");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";
	EXPECT_TRUE(is_well_formed(xml));

	// rows without a row height have the standard height: the shape starts in its cell B2 and ends in its end cell C3,
	// with both offsets, and no row lies outside the sheet
	const std::wstring anchor = anchor_of(xml, L"RectNoRowHeights");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 1, 0.5, 1, 0.3);
	expect_position(anchor, L"to", 2, 0.5, 2, 0.1);
}

TEST(OdsToXlsxCellAnchoredShapeStart, LineInAHiddenRowStaysFlat)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// The flat line runs 1.2 cm below the start of the hidden row 12. Its coordinates count the hidden rows at their
	// full height, so both ends lie in row 14 at 0.2 cm; keeping the start in row 12 would tilt it across rows 12..14
	const std::wstring anchor = anchor_of(xml, L"LineInHidden");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 1, 0.5, 13, 0.2);
	expect_position(anchor, L"to", 1, 1.5, 13, 0.2);
}

TEST(OdsToXlsxCellAnchoredShapeStart, LineOnRowsWithoutHeightEndsAtItsCoordinates)
{
	const std::wstring xml = drawing_xml(L"xl/drawings/drawing4.xml");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// Rows without a row height have the standard height, so the line's coordinates are measured in cells on both
	// axes: from B2 + 0.3 cm, 0.7 cm down to 0.097 cm into row 4 (B2 starts at 0.452 cm, row 4 at 1.355 cm), and
	// 2 cm right to C + 0.5 cm, not to its end cell D3
	const std::wstring anchor = anchor_of(xml, L"LineNoRowHeights");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 1, 0.5, 1, 0.3);
	expect_position(anchor, L"to", 2, 0.5, 3, 0.097);
}

TEST(OdsToXlsxCellAnchoredShapeStart, LineOnSheetWithoutColumnsEndsInItsEndCell)
{
	const std::wstring xml = drawing_xml(L"xl/drawings/drawing2.xml");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// Without table:table-column elements the columns have no size: horizontally the line starts in its cell D2 and
	// ends in its end cell D4. Vertically the rows have a size and the coordinates decide: D2 + 0.1 cm .. D3 + 0.1 cm,
	// not the end cell's row 4
	const std::wstring anchor = anchor_of(xml, L"LineNoColumns");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 3, 0.5, 1, 0.1);
	EXPECT_EQ(value(anchor, L"to", L"col"), 3);
	EXPECT_EQ(value(anchor, L"to", L"row"), 2);
	EXPECT_NEAR(value(anchor, L"to", L"rowOff"), 0.1 * emu_per_cm, tolerance);
}

TEST(OdsToXlsxCellAnchoredShapeStart, LineIntoRowsWithoutHeightEndsAtItsCoordinates)
{
	const std::wstring xml = drawing_xml(L"xl/drawings/drawing6.xml");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// The line starts in row 2, which has a height, and its coordinates end below it in the rows without a row height,
	// which have the standard height: 0.7 cm down from B2 + 0.3 cm (0.8 cm from the top) is 1.5 cm, 0.048 cm into
	// row 4 (row 3 starts at 1 cm, row 4 at 1.452 cm; LibreOffice: 0.049 cm), not in the end cell C3 and not after
	// the last row of the sheet.
	// Horizontally the coordinates decide as well: B + 1.5 cm, not the end cell's column C
	const std::wstring anchor = anchor_of(xml, L"LineIntoRowsWithoutHeight");
	ASSERT_FALSE(anchor.empty());
	expect_position(anchor, L"from", 1, 0.5, 1, 0.3);
	expect_position(anchor, L"to", 1, 1.5, 3, 0.049);
}

TEST(OdsToXlsxCellAnchoredShapeStart, LineAcrossRowsWithoutHeightEndsAtItsCoordinates)
{
	const std::wstring xml = drawing_xml(L"xl/drawings/drawing7.xml");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// Rows 3..4 without a row height lie between rows with one and count with the standard height: 2.4 cm down from
	// B2 + 0.1 cm (0.6 cm from the top) is 3 cm, 0.097 cm into row 7 (row 7 starts at 2.903 cm; LibreOffice:
	// 0.099 cm), not two rows lower
	const std::wstring line = anchor_of(xml, L"LineAcrossRowsWithoutHeight");
	ASSERT_FALSE(line.empty());
	expect_position(line, L"from", 1, 0.5, 1, 0.1);
	expect_position(line, L"to", 1, 1.5, 6, 0.099);

	// the rectangle of the same size ends in its end cell C7
	const std::wstring rect = anchor_of(xml, L"RectAcrossRowsWithoutHeight");
	ASSERT_FALSE(rect.empty());
	expect_position(rect, L"from", 2, 0.5, 1, 0.1);
	expect_position(rect, L"to", 2, 1.5, 6, 0.096);
}

TEST(OdsToXlsxCellAnchoredShapeStart, ShapesInRowsWithoutHeightBeforeSizedRowsEndInTheirRow)
{
	const std::wstring xml = drawing_xml(L"xl/drawings/drawing8.xml");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// Rows 1..3 have no row height and rows 4..10 have one. The rectangle ends in its end cell C3 + 0.1 cm, and not at
	// the start of row 4, the first row with a height
	const std::wstring rect = anchor_of(xml, L"RectBeforeSizedRows");
	ASSERT_FALSE(rect.empty());
	expect_position(rect, L"from", 1, 0.5, 1, 0.3);
	expect_position(rect, L"to", 2, 0.5, 2, 0.1);

	// The line's coordinates end 0.25 cm below C2 + 0.3 cm, 0.099 cm into row 3 (row 3 starts at 0.903 cm), and 2 cm
	// right in D + 0.5 cm
	const std::wstring line = anchor_of(xml, L"LineBeforeSizedRows");
	ASSERT_FALSE(line.empty());
	expect_position(line, L"from", 2, 0.5, 1, 0.3);
	expect_position(line, L"to", 3, 0.5, 2, 0.099);
}

TEST(OdsToXlsxCellAnchoredShapeStart, ShapesOnRowsOfHeightZeroStayInTheSheet)
{
	const std::wstring xml = drawing_xml(L"xl/drawings/drawing9.xml");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// The last rows of the sheet have a height of 0, so a position in them cannot be measured in cells: the rectangle
	// and the line start in their cell B2 at their offset and end in their end cell C4, and no row of their anchors
	// lies outside the sheet
	for (const wchar_t* name : {L"RectZeroHeightRows", L"LineZeroHeightRows"})
	{
		const std::wstring anchor = anchor_of(xml, name);
		ASSERT_FALSE(anchor.empty());
		expect_position(anchor, L"from", 1, 0.5, 1, 0.3);
		EXPECT_EQ(value(anchor, L"to", L"col"), 2);
		EXPECT_NEAR(value(anchor, L"to", L"colOff"), 0.5 * emu_per_cm, tolerance);
		EXPECT_EQ(value(anchor, L"to", L"row"), 3);
	}
}

TEST(OdsToXlsxCellAnchoredShapeStart, ShapeWithAnEndCellResizesWithItsCells)
{
	const std::wstring xml = drawing_xml();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// LibreOffice reads a shape with an end cell (table:end-cell-address) as anchored "to cell (resize with cell)"; in
	// XLSX that is editAs="twoCell" (the size follows the from and to cells), for shapes, text frames, lines and pictures
	for (const std::wstring name : {L"RectPlain", L"RectHidden", L"FrameHidden", L"LineUpRight", L"PictureAfterLine"})
	{
		const std::wstring anchor = anchor_of(xml, name);
		ASSERT_FALSE(anchor.empty()) << std::string(name.begin(), name.end());
		EXPECT_EQ(edit_as(anchor), L"twoCell") << std::string(name.begin(), name.end());
	}
}

TEST(OdsToXlsxCellAnchoredShapeStart, ShapeWithoutAnEndCellKeepsItsSize)
{
	const std::wstring xml = drawing_xml(L"xl/drawings/drawing3.xml");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// a shape in a cell without an end cell is anchored "to cell": it moves with its cell but keeps its size
	const std::wstring anchor = anchor_of(xml, L"RectFarBelowCell");
	ASSERT_FALSE(anchor.empty());
	EXPECT_EQ(edit_as(anchor), L"oneCell");
}

TEST(OdsToXlsxCellAnchoredShapeStart, ShapeWithAProtectedSizeKeepsItsSize)
{
	const std::wstring xml = drawing_xml(L"xl/drawings/drawing5.xml");
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	// LibreOffice 6.0 and older wrote an end cell for every shape in a cell; LibreOffice reads an end cell together with
	// a protected size as anchored "to cell", which keeps its size: oneCell. Protecting only the position does not
	// change the anchor, and a line stays "to cell (resize with cell)" also with a protected size.
	for (const std::wstring name : {L"RectProtectSize", L"FrameProtectSize"})
	{
		const std::wstring anchor = anchor_of(xml, name);
		ASSERT_FALSE(anchor.empty()) << std::string(name.begin(), name.end());
		EXPECT_EQ(edit_as(anchor), L"oneCell") << std::string(name.begin(), name.end());
	}
	for (const std::wstring name : {L"RectProtectPosition", L"LineProtectSize"})
	{
		const std::wstring anchor = anchor_of(xml, name);
		ASSERT_FALSE(anchor.empty()) << std::string(name.begin(), name.end());
		EXPECT_EQ(edit_as(anchor), L"twoCell") << std::string(name.begin(), name.end());
	}
}
