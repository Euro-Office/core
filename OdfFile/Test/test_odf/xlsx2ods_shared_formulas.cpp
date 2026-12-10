// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: the cells of a shared formula get the first cell's formula, moved by their distance to that cell.
// Only cell references move; names, sheet names, function names and text stay as they are.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	std::wstring convert_shared_formulas()
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/shared_formula_followers.xlsx");
		if (dir.empty())
			return L"";
		return read_part(dir, L"content.xml");
	}

	bool has_formula(const std::wstring& xml, const std::wstring& formula)
	{
		return xml.find(L"table:formula=\"" + formula + L"\"") != std::wstring::npos;
	}
}

class XlsxToOdsSharedFormula : public ::testing::Test
{
protected:
	static void SetUpTestSuite()
	{
		xml_ = new std::wstring(convert_shared_formulas());
	}
	static void TearDownTestSuite()
	{
		delete xml_;
		xml_ = nullptr;
	}
	static std::wstring* xml_;
};

std::wstring* XlsxToOdsSharedFormula::xml_ = nullptr;

TEST_F(XlsxToOdsSharedFormula, ConvertsToWellFormedContent)
{
	ASSERT_FALSE(xml_->empty()) << "XLSX -> ODS conversion failed";
	EXPECT_TRUE(is_well_formed(*xml_));
}

// Index2+A2 down B2:B5: the defined name Index2 is not a cell reference.
TEST_F(XlsxToOdsSharedFormula, DefinedNameWithDigitsDoesNotMove)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=Index2+[.A3]"));
	EXPECT_TRUE(has_formula(*xml_, L"of:=Index2+[.A5]"));
}

// Sheet2!A2 down C2:C5: the sheet name ends in a digit.
TEST_F(XlsxToOdsSharedFormula, SheetNameWithDigitsDoesNotMove)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=[Sheet2.A3]"));
	EXPECT_TRUE(has_formula(*xml_, L"of:=[Sheet2.A5]"));
}

// A1001 down D2:D5: a row number with four digits moves by one per row.
TEST_F(XlsxToOdsSharedFormula, RowAbove999MovesByOne)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=[.A1002]"));
	EXPECT_TRUE(has_formula(*xml_, L"of:=[.A1004]"));
}

// LOG10(A2) down E2:E5: the function name keeps its digits.
TEST_F(XlsxToOdsSharedFormula, FunctionNameWithDigitsDoesNotMove)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=LOG10([.A3])"));
	EXPECT_TRUE(has_formula(*xml_, L"of:=LOG10([.A5])"));
}

// 'Q1 2024'!A2 down L2:L5: a quoted sheet name with digits.
TEST_F(XlsxToOdsSharedFormula, QuotedSheetNameWithDigitsDoesNotMove)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=[&apos;Q1 2024&apos;.A3]"));
	EXPECT_TRUE(has_formula(*xml_, L"of:=[&apos;Q1 2024&apos;.A5]"));
}

// Orders[Nr.1]*A2 down M2:M5: a table's structured reference is not a cell reference.
TEST_F(XlsxToOdsSharedFormula, StructuredReferenceDoesNotMove)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=Orders[Nr.1]*[.A3]"));
	EXPECT_TRUE(has_formula(*xml_, L"of:=Orders[Nr.1]*[.A5]"));
}

// SUM(A2:B3) down N2:N5: both ends of a range move.
TEST_F(XlsxToOdsSharedFormula, RangeMovesDown)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=SUM([.A3:.B4])"));
}

// $A2+A$1 along F7:H7: the absolute column stays, the relative column moves.
TEST_F(XlsxToOdsSharedFormula, AbsoluteColumnDoesNotMove)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=[.$A2]+[.B$1]"));
	EXPECT_TRUE(has_formula(*xml_, L"of:=[.$A2]+[.C$1]"));
}

// SUM(A:A) along F9:G9: a whole column moves sideways.
TEST_F(XlsxToOdsSharedFormula, WholeColumnMovesSideways)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=SUM([.B:.B])"));
}

// A2*10 over G2:H3: a cell below and to the right moves in both directions.
TEST_F(XlsxToOdsSharedFormula, BlockMovesInBothDirections)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=[.B2]*10"));
	EXPECT_TRUE(has_formula(*xml_, L"of:=[.A3]*10"));
	EXPECT_TRUE(has_formula(*xml_, L"of:=[.B3]*10"));
}

// A2&"A2" along I8:K8: the text "A2" is not a reference.
TEST_F(XlsxToOdsSharedFormula, TextDoesNotMove)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=[.B2]&amp;&quot;A2&quot;"));
	EXPECT_TRUE(has_formula(*xml_, L"of:=[.C2]&amp;&quot;A2&quot;"));
}
