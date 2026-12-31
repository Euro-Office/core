// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX formulas: each [...] reference is read on its own. A reference to another file
// (['file'#$Sheet1.A1]) or an error constant (#REF!) must not join the references before it.

#include "gtest/gtest.h"

#include "OdfFile/Formulas/formulasconvert.h"
#include "OdfFile/Reader/Converter/xlsxconversioncontext.h"

#include <string>
#include <unordered_map>

namespace
{
using cpdoccore::formulasconvert::odf2oox_converter;

const std::wstring source = L"'file:///tmp/base.ods'#";

// The external links are numbered per process, so take the number this source got.
std::wstring link_of_source(odf2oox_converter& converter)
{
	const std::wstring single = converter.convert(L"of:=[" + source + L"$Sheet1.A1]");
	const size_t open = single.find(L"'[");
	const size_t close = single.find(L"]Sheet1'!A1");
	if (open == std::wstring::npos || close == std::wstring::npos || close < open + 2)
		return L"";
	return single.substr(open + 2, close - open - 2);
}
}

// The external link numbers live in one table for the whole process. Each test leaves that table as it
// found it, so a document converted later in the same test program still gets its own links from 1.
class OdsFormulaReferenceBounds : public ::testing::Test
{
protected:
	void SetUp() override { saved_links = links(); }
	void TearDown() override { links() = saved_links; }

private:
	static std::unordered_map<std::wstring, int>& links()
	{
		return cpdoccore::oox::xlsx_conversion_context::mapExternalLink_;
	}
	std::unordered_map<std::wstring, int> saved_links;
};

TEST_F(OdsFormulaReferenceBounds, ExternalReferenceAlone)
{
	odf2oox_converter converter;
	const std::wstring link = link_of_source(converter);
	ASSERT_FALSE(link.empty());
	EXPECT_EQ(std::wstring::npos, link.find_first_not_of(L"0123456789")) << link;
}

TEST_F(OdsFormulaReferenceBounds, ReferenceBeforeExternalRangeIsKept)
{
	odf2oox_converter converter;
	const std::wstring link = link_of_source(converter);
	ASSERT_FALSE(link.empty());
	EXPECT_EQ(L"VLOOKUP(A2,'[" + link + L"]Sheet1'!A1:C36,2,0)",
			  converter.convert(L"of:=VLOOKUP([.A2];[" + source + L"$Sheet1.A1:.C36];2;0)"));
	EXPECT_EQ(L"IF(B2=0,\"\",VLOOKUP(A2,'[" + link + L"]Sheet1'!A1:B6,2,0))",
			  converter.convert(L"of:=IF([.B2]=0;\"\";VLOOKUP([.A2];[" + source + L"$Sheet1.A1:.B6];2;0))"));
}

TEST_F(OdsFormulaReferenceBounds, TwoExternalRangesShareTheLink)
{
	odf2oox_converter converter;
	const std::wstring link = link_of_source(converter);
	ASSERT_FALSE(link.empty());
	EXPECT_EQ(L"SUMIF('[" + link + L"]Sheet1'!C6:C8,\"yes\",'[" + link + L"]Sheet1'!D6:D8)",
			  converter.convert(L"of:=SUMIF([" + source + L"$Sheet1.C6:.C8];\"yes\";[" + source + L"$Sheet1.D6:.D8])"));
}

// [#REF!] is no file: the references around it keep their cells and no external link is made.
// The error itself is written as [#REF!], as before; only its neighbours are checked here.
TEST_F(OdsFormulaReferenceBounds, ErrorConstantIsNoSource)
{
	odf2oox_converter converter;
	const std::wstring lookup = converter.convert(L"of:=VLOOKUP([.C2];[#REF!];[.D$1];0)");
	EXPECT_EQ(0u, lookup.find(L"VLOOKUP(C2,")) << lookup;
	EXPECT_NE(std::wstring::npos, lookup.find(L",D$1,0)")) << lookup;
	EXPECT_EQ(std::wstring::npos, lookup.find(L"'[")) << lookup;

	const std::wstring compare = converter.convert(L"of:=IF([.M1]>[#REF!];[.E1]*10/[.L1];\"\")");
	EXPECT_EQ(0u, compare.find(L"IF(M1>")) << compare;
	EXPECT_NE(std::wstring::npos, compare.find(L",E1*10/L1,\"\")")) << compare;
	EXPECT_EQ(std::wstring::npos, compare.find(L"'[")) << compare;
}

TEST_F(OdsFormulaReferenceBounds, LocalReferenceBetweenExternalOnes)
{
	odf2oox_converter converter;
	const std::wstring link = link_of_source(converter);
	ASSERT_FALSE(link.empty());
	EXPECT_EQ(L"SUM('[" + link + L"]Sheet1'!A1,B1,'[" + link + L"]Sheet1'!C1)",
			  converter.convert(L"of:=SUM([" + source + L"$Sheet1.A1];[.B1];[" + source + L"$Sheet1.C1])"));
}

// An error constant outside brackets has a # too and must not end a file name either.
TEST_F(OdsFormulaReferenceBounds, UnbracketedErrorConstantIsNoSource)
{
	odf2oox_converter converter;
	EXPECT_EQ(L"A1+#N/A+B1", converter.convert(L"of:=[.A1]+#N/A+[.B1]"));
	EXPECT_EQ(L"IFERROR(A1,#N/A)+B1", converter.convert(L"of:=IFERROR([.A1];#N/A)+[.B1]"));
}
