// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: the digit counts of a number style come from the 0 placeholders
// of the format code. Zeros inside a locale tag ([$-10409]) or inside quoted
// text are literal characters and must not be counted.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// The number:number element of the number style with the given name, or "".
	std::wstring number_element(const std::wstring& xml, const std::wstring& name)
	{
		const size_t pos = xml.find(L"<number:number-style style:name=\"" + name + L"\"");
		if (pos == std::wstring::npos)
			return L"";
		const size_t end = xml.find(L"</number:number-style>", pos);
		if (end == std::wstring::npos)
			return L"";
		const size_t number = xml.find(L"<number:number ", pos);
		if (number == std::wstring::npos || number > end)
			return L"";
		return xml.substr(number, xml.find(L">", number) - number);
	}
}

TEST(XlsxToOds, NumberFormatLiteralZerosAreNoDigits)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/number_literal_zeros.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";
	const std::wstring xml = read_part(dir, L"styles.xml");
	ASSERT_FALSE(xml.empty());

	// NF10001 = [$-10409]#,##0.00
	const std::wstring tag = number_element(xml, L"NF10001");
	ASSERT_FALSE(tag.empty());
	EXPECT_NE(tag.find(L"number:min-integer-digits=\"1\""), std::wstring::npos) << tag;
	EXPECT_NE(tag.find(L"number:decimal-places=\"2\""), std::wstring::npos) << tag;
	EXPECT_NE(tag.find(L"number:grouping=\"true\""), std::wstring::npos) << tag;

	// NF10002 = [$-3000401]0
	const std::wstring tag_only = number_element(xml, L"NF10002");
	ASSERT_FALSE(tag_only.empty());
	EXPECT_NE(tag_only.find(L"number:min-integer-digits=\"1\""), std::wstring::npos) << tag_only;
	EXPECT_NE(tag_only.find(L"number:decimal-places=\"0\""), std::wstring::npos) << tag_only;

	// NF10003 = 0.00" 00"
	const std::wstring quoted = number_element(xml, L"NF10003");
	ASSERT_FALSE(quoted.empty());
	EXPECT_NE(quoted.find(L"number:min-integer-digits=\"1\""), std::wstring::npos) << quoted;
	EXPECT_NE(quoted.find(L"number:decimal-places=\"2\""), std::wstring::npos) << quoted;
}
