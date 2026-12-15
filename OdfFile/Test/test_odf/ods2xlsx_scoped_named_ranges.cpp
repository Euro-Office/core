// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of named ranges and expressions that use the same name in different scopes (the
// workbook and one or more sheets). ODF and OOXML both allow that, and a formula on a sheet uses its sheet's
// name first. Each name keeps its spelling with its localSheetId, so the formulas that use it still find it;
// only a repeat in the same scope or the name of a database range gets a suffix.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// The fixture has two sheets:
	// workbook: named range X = One.A1:A2, named expression Rate = 2, named range Z_1 = One.A1:B1,
	//           database range Data = One.A1:B2;
	// 1 "One": named ranges Y = B1, Z = B1, Z = B2 (a repeat in the same scope), Data = A2, Z_1 = A1:A2;
	// 2 "Two": named ranges X = A1:A2, Y = B1, named expression Rate = 3.
	std::wstring workbook()
	{
		static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/scoped_named_ranges.ods");
		return dir.empty() ? std::wstring() : read_part(dir, L"xl/workbook.xml");
	}

	size_t count(const std::wstring& xml, const std::wstring& what)
	{
		size_t n = 0;
		for (size_t pos = xml.find(what); pos != std::wstring::npos; pos = xml.find(what, pos + what.size()))
			n++;
		return n;
	}

	// The whole <definedName> element for name in the given scope (-1 = workbook).
	std::wstring defined_name(const std::wstring& name, int sheet, const std::wstring& value)
	{
		std::wstring xml = L"<definedName name=\"" + name + L"\"";
		if (sheet >= 0)
			xml += L" localSheetId=\"" + std::to_wstring(sheet) + L"\"";
		return xml + L">" + value + L"</definedName>";
	}
}

TEST(OdsToXlsx, SheetNameKeepsTheSpellingOfAWorkbookName)
{
	const std::wstring xml = workbook();
	ASSERT_FALSE(xml.empty());
	EXPECT_NE(xml.find(defined_name(L"X", -1, L"One!$A$1:$A$2")), std::wstring::npos) << xml;
	EXPECT_NE(xml.find(defined_name(L"X", 1, L"Two!$A$1:$A$2")), std::wstring::npos) << xml;
	EXPECT_NE(xml.find(defined_name(L"Rate", -1, L"2")), std::wstring::npos) << xml;
	EXPECT_NE(xml.find(defined_name(L"Rate", 1, L"3")), std::wstring::npos) << xml;
	EXPECT_EQ(xml.find(L"\"X_1\""), std::wstring::npos) << xml;
	EXPECT_EQ(xml.find(L"\"Rate_1\""), std::wstring::npos) << xml;
}

TEST(OdsToXlsx, SameNameOnTwoSheetsIsKeptOnBoth)
{
	const std::wstring xml = workbook();
	ASSERT_FALSE(xml.empty());
	EXPECT_NE(xml.find(defined_name(L"Y", 0, L"One!$B$1")), std::wstring::npos) << xml;
	EXPECT_NE(xml.find(defined_name(L"Y", 1, L"Two!$B$1")), std::wstring::npos) << xml;
	EXPECT_EQ(xml.find(L"\"Y_1\""), std::wstring::npos) << xml;
}

TEST(OdsToXlsx, RepeatedNameInOneScopeIsStillRenamed)
{
	const std::wstring xml = workbook();
	ASSERT_FALSE(xml.empty());
	EXPECT_NE(xml.find(defined_name(L"Z", 0, L"One!$B$1")), std::wstring::npos) << xml;
	EXPECT_NE(xml.find(defined_name(L"Z_1", 0, L"One!$B$2")), std::wstring::npos) << xml;
}

TEST(OdsToXlsx, SheetNameOfADatabaseRangeIsStillRenamed)
{
	const std::wstring xml = workbook();
	ASSERT_FALSE(xml.empty());
	// the database range keeps its name and counts as a table name, which no defined name may repeat
	EXPECT_NE(xml.find(defined_name(L"Data", -1, L"One!A1:B2")), std::wstring::npos) << xml;
	EXPECT_NE(xml.find(defined_name(L"Data_1", 0, L"One!$A$2")), std::wstring::npos) << xml;
}

TEST(OdsToXlsx, SuffixedNameIsNotRepeatedByALaterName)
{
	const std::wstring xml = workbook();
	ASSERT_FALSE(xml.empty());
	// the second "Z" on One becomes "Z_1"; One's own "Z_1" then needs another suffix
	EXPECT_EQ(count(xml, L"<definedName name=\"Z_1\" localSheetId=\"0\">"), 1u) << xml;
	EXPECT_NE(xml.find(defined_name(L"Z_1", 0, L"One!$B$2")), std::wstring::npos) << xml;
	EXPECT_NE(xml.find(defined_name(L"Z_1_1", 0, L"One!$A$1:$A$2")), std::wstring::npos) << xml;
	EXPECT_NE(xml.find(defined_name(L"Z_1", -1, L"One!$A$1:$B$1")), std::wstring::npos) << xml;
}
