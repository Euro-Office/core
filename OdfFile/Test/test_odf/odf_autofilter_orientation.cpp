// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX: the top/bottom N value of a database range filter.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// sheet_autofilter_orientation.ods, one database range per sheet:
	// 1 Orient:  B3:E9 with table:orientation="column" and field 1 = East (field 1 + row 3 = column D)
	// 2 TopHex:  A1:C5, field 2 top "0x10" values
	// 3 TopFrac: A1:C5, field 2 top "12.7" percent
	// All three become table parts (xl/tables/table1-3.xml).
	const std::wstring& xlsx_dir()
	{
		static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/sheet_autofilter_orientation.ods");
		return dir;
	}

	std::wstring auto_filter(const std::wstring& part)
	{
		if (xlsx_dir().empty())
			return L"(conversion failed)";
		const std::wstring xml = read_part(xlsx_dir(), part);
		const size_t begin = xml.find(L"<autoFilter");
		if (begin == std::wstring::npos)
			return L"(none)";
		const size_t end = xml.find(L"</autoFilter>", begin);
		if (end == std::wstring::npos)
			return xml.substr(begin, xml.find(L">", begin) + 1 - begin);
		return xml.substr(begin, end + 13 - begin);
	}
}

// The N of top/bottom N is written as an integer, whatever form of number the source has.
TEST(OdsToXlsx, AutoFilterTopValueWrittenAsInteger)
{
	EXPECT_EQ(auto_filter(L"xl/tables/table2.xml"),
		L"<autoFilter ref=\"A1:C5\"><filterColumn colId=\"2\"><top10 val=\"16\"/></filterColumn></autoFilter>");
	EXPECT_EQ(auto_filter(L"xl/tables/table3.xml"),
		L"<autoFilter ref=\"A1:C5\"><filterColumn colId=\"2\"><top10 percent=\"1\" val=\"12\"/></filterColumn></autoFilter>");
}
