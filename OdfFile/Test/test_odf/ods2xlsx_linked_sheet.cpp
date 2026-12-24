// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of a sheet linked to another file. LibreOffice writes table:table-source both for a
// sheet inserted as a link (an ordinary, visible sheet named like any other) and for the cached copy of an
// external sheet that formulas read (a table named 'url'#Sheet). Only the cached copy belongs in
// xl/externalLinks; the linked sheet must stay a worksheet with its content.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// The fixture has four tables:
	// "Data": A1 reads the external sheet ('file:///tmp/source.ods'#$Sheet1.A1), B1 reads Linked.A1
	// "Linked": a sheet linked to source.ods (table:table-source, mode copy-all), A1 = 42, B1 = "linked text"
	// "LinkedValues": a sheet linked to values.ods with mode copy-results-only, the mode LibreOffice also writes
	//                 for external caches, A1 = 99
	// "'file:///tmp/source.ods'#Sheet1": the cached external sheet, A1 = 7
	const std::wstring& converted_dir()
	{
		static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/ods_linked_sheet.ods");
		return dir;
	}

	std::wstring part(const std::wstring& name)
	{
		return converted_dir().empty() ? std::wstring() : read_part(converted_dir(), name);
	}

	size_t count(const std::wstring& text, const std::wstring& what)
	{
		size_t n = 0;
		for (size_t pos = text.find(what); pos != std::wstring::npos; pos = text.find(what, pos + what.size()))
			++n;
		return n;
	}
}

TEST(OdsToXlsxLinkedSheet, LinkedSheetIsKept)
{
	const std::wstring workbook = part(L"xl/workbook.xml");
	ASSERT_FALSE(workbook.empty()) << "ODS -> XLSX conversion failed";
	EXPECT_NE(workbook.find(L"<sheet name=\"Data\""), std::wstring::npos);
	EXPECT_NE(workbook.find(L"<sheet name=\"Linked\""), std::wstring::npos);
	EXPECT_NE(workbook.find(L"<sheet name=\"LinkedValues\""), std::wstring::npos);
	// The cached external sheet is not a worksheet.
	EXPECT_EQ(count(workbook, L"<sheet "), 3u);
}

TEST(OdsToXlsxLinkedSheet, LinkedSheetKeepsItsCells)
{
	const std::wstring sheet = part(L"xl/worksheets/sheet2.xml");
	ASSERT_FALSE(sheet.empty()) << "the linked sheet was not written";
	EXPECT_TRUE(is_well_formed(sheet));
	EXPECT_NE(sheet.find(L"<v>42</v>"), std::wstring::npos);
	EXPECT_NE(part(L"xl/sharedStrings.xml").find(L"linked text"), std::wstring::npos);
}

TEST(OdsToXlsxLinkedSheet, ResultsOnlyLinkedSheetKeepsItsCells)
{
	// The table mode does not tell a linked sheet from an external cache; only the name does.
	const std::wstring sheet = part(L"xl/worksheets/sheet3.xml");
	ASSERT_FALSE(sheet.empty()) << "the linked sheet with mode copy-results-only was not written";
	EXPECT_TRUE(is_well_formed(sheet));
	EXPECT_NE(sheet.find(L"<v>99</v>"), std::wstring::npos);
}

TEST(OdsToXlsxLinkedSheet, ExternalCacheStaysExternalLink)
{
	const std::wstring link = part(L"xl/externalLinks/externalLink1.xml");
	ASSERT_FALSE(link.empty()) << "the cached external sheet was not written as an external link";
	EXPECT_TRUE(is_well_formed(link));
	EXPECT_NE(link.find(L"<sheetName val=\"Sheet1\"/>"), std::wstring::npos);
	EXPECT_NE(link.find(L"<v>7</v>"), std::wstring::npos);
	// The linked sheets are not further external links.
	EXPECT_TRUE(part(L"xl/externalLinks/externalLink2.xml").empty());
}
