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
	EXPECT_TRUE(has_formula(*xml_, L"of:=Index2+[.A2]"));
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

// $A2+A$1 down F2:F5: the absolute row stays.
TEST_F(XlsxToOdsSharedFormula, AbsoluteRowDoesNotMove)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=[.$A4]+[.A$1]"));
}

// A2*10 over G2:H3: a cell below and to the right moves in both directions.
TEST_F(XlsxToOdsSharedFormula, BlockMovesInBothDirections)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=[.B2]*10"));
	EXPECT_TRUE(has_formula(*xml_, L"of:=[.A3]*10"));
	EXPECT_TRUE(has_formula(*xml_, L"of:=[.B3]*10"));
}

// A2&"A2" along I2:K2: the text "A2" is not a reference.
TEST_F(XlsxToOdsSharedFormula, TextDoesNotMove)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=[.B2]&amp;&quot;A2&quot;"));
	EXPECT_TRUE(has_formula(*xml_, L"of:=[.C2]&amp;&quot;A2&quot;"));
}
