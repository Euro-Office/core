// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// A sheet with table:print="false" (and no print ranges) is not printed by LibreOffice. XLSX has no such flag, so
// ODS -> XLSX marks the sheet with the hidden sheet-local defined name _EuroOffice_NoPrint,
// which the spreadsheet editor reads when it prints, and XLSX -> ODS turns it back into
// table:print="false".

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	size_t count(const std::wstring& xml, const std::wstring& text)
	{
		size_t n = 0;
		for (size_t pos = xml.find(text); pos != std::wstring::npos; pos = xml.find(text, pos + text.size()))
			++n;
		return n;
	}

	// The <table:table ...> start tag of the sheet with this name, or "" if there is none.
	std::wstring table_tag(const std::wstring& xml, const std::wstring& name)
	{
		const size_t attr = xml.find(L"table:name=\"" + name + L"\"");
		if (attr == std::wstring::npos)
			return L"";
		const size_t start = xml.rfind(L"<table:table ", attr);
		if (start == std::wstring::npos)
			return L"";
		return xml.substr(start, xml.find(L">", attr) - start);
	}
}

// The fixture has four sheets: "Printed" (no table:print), "NotPrinted" (table:print="false"),
// "PrintedToo" (table:print="true") and "RangeOnly" (table:print="false" with
// table:print-ranges, which LibreOffice prints).
TEST(OdsToXlsxSheetNotPrinted, MarksOnlyTheSheetNotPrinted)
{
	const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/sheet_not_printed.ods");
	ASSERT_FALSE(dir.empty()) << "ODS -> XLSX conversion failed";
	const std::wstring workbook = read_part(dir, L"xl/workbook.xml");
	ASSERT_FALSE(workbook.empty());

	EXPECT_EQ(count(workbook, L"_EuroOffice_NoPrint"), 1u) << workbook;
	EXPECT_NE(workbook.find(L"<definedName name=\"_EuroOffice_NoPrint\" localSheetId=\"1\" hidden=\"1\">TRUE</definedName>"),
			  std::wstring::npos) << workbook;
	EXPECT_NE(workbook.find(L"<definedName name=\"_xlnm.Print_Area\" localSheetId=\"3\""), std::wstring::npos) << workbook;
}

// The other direction: the marked sheet gets table:print="false" and the name is not kept as a
// named expression.
TEST(XlsxToOdsSheetNotPrinted, RestoresTablePrint)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/sheet_not_printed.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";
	const std::wstring xml = read_part(dir, L"content.xml");
	ASSERT_FALSE(xml.empty());
	EXPECT_TRUE(is_well_formed(xml));

	const std::wstring printed = table_tag(xml, L"Printed");
	const std::wstring not_printed = table_tag(xml, L"NotPrinted");
	ASSERT_FALSE(printed.empty()) << xml;
	ASSERT_FALSE(not_printed.empty()) << xml;
	EXPECT_EQ(printed.find(L"table:print=\""), std::wstring::npos) << printed;
	EXPECT_NE(not_printed.find(L"table:print=\"false\""), std::wstring::npos) << not_printed;
	EXPECT_EQ(xml.find(L"_EuroOffice_NoPrint"), std::wstring::npos);
}
