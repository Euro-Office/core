// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: a reference into another workbook names that workbook before the sheet, and an absolute sheet
// keeps its $ after the workbook (['file:///C:/data/source.xlsx'#$Data.$A$1]). LibreOffice reads a $ before
// the workbook as #NAME?. The end of a range names the workbook too: a sheet without a workbook would be a
// sheet of the document itself.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	std::wstring convert_external_ranges()
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/external_link_range_source.xlsx");
		if (dir.empty())
			return L"";
		return read_part(dir, L"content.xml");
	}

	bool has_formula(const std::wstring& xml, const std::wstring& formula)
	{
		return xml.find(L"table:formula=\"" + formula + L"\"") != std::wstring::npos;
	}

	const std::wstring source = L"&apos;file:///C:/data/source.xlsx&apos;#";
}

class XlsxToOdsExternalRangeSource : public ::testing::Test
{
protected:
	static void SetUpTestSuite()
	{
		xml_ = new std::wstring(convert_external_ranges());
	}
	static void TearDownTestSuite()
	{
		delete xml_;
		xml_ = nullptr;
	}
	static std::wstring* xml_;
};

std::wstring* XlsxToOdsExternalRangeSource::xml_ = nullptr;

TEST_F(XlsxToOdsExternalRangeSource, ConvertsToWellFormedContent)
{
	ASSERT_FALSE(xml_->empty()) << "XLSX -> ODS conversion failed";
	EXPECT_TRUE(is_well_formed(*xml_));
}

// SUM([1]Data!A1:B2)
TEST_F(XlsxToOdsExternalRangeSource, RangeEndKeepsSource)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=SUM([" + source + L"Data.A1:" + source + L"Data.B2])"));
}

// SUM([1]Data!$A$1:$B$2)
TEST_F(XlsxToOdsExternalRangeSource, AbsoluteRangeKeepsDollarAfterSource)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=SUM([" + source + L"$Data.$A$1:" + source + L"$Data.$B$2])"));
}

// [1]Data!A1*2
TEST_F(XlsxToOdsExternalRangeSource, SingleCellNamesSource)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=[" + source + L"Data.A1]*2"));
}

// SUM('[1]Other Sheet'!A1:A3)
TEST_F(XlsxToOdsExternalRangeSource, QuotedSheetRangeEndKeepsSource)
{
	EXPECT_TRUE(has_formula(*xml_,
		L"of:=SUM([" + source + L"&apos;Other Sheet&apos;.A1:" + source + L"&apos;Other Sheet&apos;.A3])"));
}

// '[1]Other Sheet'!$B$1
TEST_F(XlsxToOdsExternalRangeSource, AbsoluteQuotedSheetKeepsDollarAfterSource)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=[" + source + L"$&apos;Other Sheet&apos;.$B$1]"));
}

// SUM(Sheet1!B1:B2): a reference into the same workbook is not touched.
TEST_F(XlsxToOdsExternalRangeSource, LocalRangeUnchanged)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=SUM([Sheet1.B1:Sheet1.B2])"));
}

// [2]Data!A1+[1]Data!A1: an index without an external link is left as it is, and the reference after it is still
// converted.
TEST_F(XlsxToOdsExternalRangeSource, UnknownIndexSkipped)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=[[2]Data.A1]+[" + source + L"Data.A1]"));
}

// The file name of the other workbook may contain a [n] of its own (Book[1].xlsx). The conversion finishes and the
// name is written once per cell address.
namespace
{
	const std::wstring source_with_index = L"&apos;file:///C:/data/Book[1].xlsx&apos;#";
}

class XlsxToOdsExternalNameWithIndex : public ::testing::Test
{
protected:
	static void SetUpTestSuite()
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/external_link_name_with_index.xlsx");
		xml_ = new std::wstring(dir.empty() ? L"" : read_part(dir, L"content.xml"));
	}
	static void TearDownTestSuite()
	{
		delete xml_;
		xml_ = nullptr;
	}
	static std::wstring* xml_;
};

std::wstring* XlsxToOdsExternalNameWithIndex::xml_ = nullptr;

TEST_F(XlsxToOdsExternalNameWithIndex, ConvertsToWellFormedContent)
{
	ASSERT_FALSE(xml_->empty()) << "XLSX -> ODS conversion failed";
	EXPECT_TRUE(is_well_formed(*xml_));
}

// SUM([1]Data!A1:B2)
TEST_F(XlsxToOdsExternalNameWithIndex, RangeNamesSourceOnBothEnds)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=SUM([" + source_with_index + L"Data.A1:" + source_with_index + L"Data.B2])"));
}

// [1]Data!$A$1*2
TEST_F(XlsxToOdsExternalNameWithIndex, AbsoluteCellNamesSourceOnce)
{
	EXPECT_TRUE(has_formula(*xml_, L"of:=[" + source_with_index + L"$Data.$A$1]*2"));
}
