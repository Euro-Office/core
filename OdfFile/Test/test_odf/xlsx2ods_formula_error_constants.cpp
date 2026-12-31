// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS formulas: an error constant (#REF!, #NUM!, ...) is written as it is. "REF" and "NUM" are also
// column names, so the reference patterns must not read #REF! as a sheet "#REF" or a cell [.REF].

#include "gtest/gtest.h"

#include "OdfFile/Formulas/formulasconvert.h"

#include <string>
#include <utility>
#include <vector>

namespace
{
using cpdoccore::formulasconvert::oox2odf_converter;

// OOXML formula, ODF formula
const std::vector<std::pair<std::wstring, std::wstring>> errors = {
	{L"#REF!", L"of:=#REF!"},
	{L"#NUM!", L"of:=#NUM!"},
	{L"#DIV/0!", L"of:=#DIV/0!"},
	{L"#N/A", L"of:=#N/A"},
	{L"#NAME?", L"of:=#NAME?"},
	{L"#NULL!", L"of:=#NULL!"},
	{L"#VALUE!", L"of:=#VALUE!"},
	{L"#GETTING_DATA", L"of:=#GETTING_DATA"},
	{L"#REF!+2", L"of:=#REF!+2"},
	{L"SUM(A1,#REF!)", L"of:=SUM([.A1];#REF!)"},
	{L"ROW(#REF!)", L"of:=ROW(#REF!)"},
	{L"ERROR.TYPE(#NUM!)", L"of:=ERROR.TYPE(#NUM!)"},
	{L"INDEX(#REF!,AT$6)<0", L"of:=INDEX(#REF!;[.AT$6])<0"},
	{L"IF(B1=#N/A,\"#REF!\",B1)", L"of:=IF([.B1]=#N/A;\"#REF!\";[.B1])"},
	{L"SUM({1,#REF!;#N/A,2})", L"of:=SUM({1;#REF!|#N/A;2})"},
	// the editor keeps the brackets of an ODF [#REF!] reference
	{L"[#REF!]", L"of:=[#REF!]"},
	{L"VLOOKUP(C2,[#REF!],D$1,0)", L"of:=VLOOKUP([.C2];[#REF!];[.D$1];0)"},
	{L"data!#REF!", L"of:=[data.#REF!]"},
	// some programs write the error in lower case; it is written back in upper case
	{L"#ref!", L"of:=#REF!"},
	{L"data!#ref!", L"of:=[data.#REF!]"},
	{L"SUM(A1,#num!,#n/a)", L"of:=SUM([.A1];#NUM!;#N/A)"},
};

// References whose sheet or column is named like an error stay references.
const std::vector<std::pair<std::wstring, std::wstring>> references = {
	{L"REF!A1", L"of:=[REF.A1]"},
	{L"'REF'!A1", L"of:=['REF'.A1]"},
	{L"SUM(REF!B1:B3)", L"of:=SUM([REF.B1:REF.B3])"},
	{L"NUM1+REF1", L"of:=[.NUM1]+[.REF1]"},
	{L"ABC1", L"of:=[.ABC1]"},
};
}

TEST(XlsxToOdsFormulaErrorConstants, ErrorConstantIsKept)
{
	oox2odf_converter converter;
	for (const auto& formula : errors)
		EXPECT_EQ(formula.second, converter.convert_formula(formula.first)) << formula.first;
}

TEST(XlsxToOdsFormulaErrorConstants, ReferenceNamedLikeAnErrorIsKept)
{
	oox2odf_converter converter;
	for (const auto& formula : references)
		EXPECT_EQ(formula.second, converter.convert_formula(formula.first)) << formula.first;
}

// Conditional formatting rules have their own converter, without "of:=". It converts the text inside
// parentheses as references, so there #N/A and #DIV/0! were changed too.
TEST(XlsxToOdsFormulaErrorConstants, ConditionKeepsErrorConstant)
{
	oox2odf_converter converter;
	EXPECT_EQ(L"ISERROR(#REF!)+[.A1]", converter.convert_conditional_formula(L"ISERROR(#REF!)+A1"));
	EXPECT_EQ(L"IF([.A1]=#N/A;1;0)", converter.convert_conditional_formula(L"IF(A1=#N/A,1,0)"));
	EXPECT_EQ(L"IF([.A1]=#DIV/0!;1;0)", converter.convert_conditional_formula(L"IF(A1=#DIV/0!,1,0)"));
	EXPECT_EQ(L"[.A1]=#NUM!", converter.convert_conditional_formula(L"A1=#NUM!"));
	EXPECT_EQ(L"IF([.A1]=#N/A;1;0)", converter.convert_conditional_formula(L"IF(A1=#n/a,1,0)"));
}

// A defined name whose range was deleted refers to #REF! and is read as a formula
TEST(XlsxToOdsFormulaErrorConstants, NamedFormulaKeepsErrorConstant)
{
	oox2odf_converter converter;
	EXPECT_EQ(L"of:=#REF!", converter.convert_named_formula(L"#REF!"));
}
