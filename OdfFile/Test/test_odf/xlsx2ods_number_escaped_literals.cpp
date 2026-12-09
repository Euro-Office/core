// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: a character escaped with '\' inside the integer digits of a format
// code (#\ ##0.0 shows 1234.5 as "1 234.5") is a literal, and the digits after it
// still belong to the number. The number style keeps every digit and decimal
// place and carries the character as embedded text at its position.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// The number:number element, with its children, of the number style with the given name, or "".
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
		return xml.substr(number, end - number);
	}
}

TEST(XlsxToOds, NumberFormatEscapedLiteralsKeepDigits)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/number_escaped_literals.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";
	const std::wstring xml = read_part(dir, L"styles.xml");
	ASSERT_FALSE(xml.empty());

	// NF10001 = #\ ##0.0
	const std::wstring space = number_element(xml, L"NF10001");
	ASSERT_FALSE(space.empty());
	EXPECT_NE(space.find(L"number:min-integer-digits=\"1\""), std::wstring::npos) << space;
	EXPECT_NE(space.find(L"number:decimal-places=\"1\""), std::wstring::npos) << space;
	EXPECT_NE(space.find(L"<number:embedded-text number:position=\"3\"> </number:embedded-text>"), std::wstring::npos)
		<< space;

	// NF10002 = ###\ ###\ ##0.0
	const std::wstring spaces = number_element(xml, L"NF10002");
	ASSERT_FALSE(spaces.empty());
	EXPECT_NE(spaces.find(L"number:decimal-places=\"1\""), std::wstring::npos) << spaces;
	EXPECT_NE(spaces.find(L"<number:embedded-text number:position=\"6\"> </number:embedded-text>"), std::wstring::npos)
		<< spaces;
	EXPECT_NE(spaces.find(L"<number:embedded-text number:position=\"3\"> </number:embedded-text>"), std::wstring::npos)
		<< spaces;

	// NF10003 = 00\-00
	const std::wstring dash = number_element(xml, L"NF10003");
	ASSERT_FALSE(dash.empty());
	EXPECT_NE(dash.find(L"number:min-integer-digits=\"4\""), std::wstring::npos) << dash;
	EXPECT_NE(dash.find(L"number:decimal-places=\"0\""), std::wstring::npos) << dash;
	EXPECT_NE(dash.find(L"<number:embedded-text number:position=\"2\">-</number:embedded-text>"), std::wstring::npos)
		<< dash;
}
