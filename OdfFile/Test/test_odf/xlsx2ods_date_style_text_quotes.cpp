// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: quoted text ("Stand: ", " de ") and backslash-escaped characters (\-, \h) in a date format are literal
// text. Before, the date style writer read the letters inside them as date or time parts (the d of " de " became a
// day, the m of " um " a month or minutes, "Stand" seconds and a day) and wrote the quote marks into number:text.
// Separators between literal text and a last part (" yy) stay text, and the part keeps its length (yy is a short year).

#include "gtest/gtest.h"

#include "common.h"

#include <set>
#include <string>

namespace
{
	// The value of attribute name in the start tag tag, or "" when the tag has none.
	std::wstring attribute(const std::wstring& tag, const std::wstring& name)
	{
		const std::wstring key = L" " + name + L"=\"";
		const size_t pos = tag.find(key);
		if (pos == std::wstring::npos)
			return L"";
		const size_t start = pos + key.size();
		return tag.substr(start, tag.find(L'"', start) - start);
	}

	// The children of every number:date-style of the part in order, e.g. "'Stand: ' day:long '.' month:long": text in
	// single quotes, a textual month is "month-name", ":long" marks number:style="long".
	std::set<std::wstring> date_styles(const std::wstring& xml)
	{
		std::set<std::wstring> styles;
		size_t pos = 0;
		while ((pos = xml.find(L"<number:date-style ", pos)) != std::wstring::npos)
		{
			const size_t end = xml.find(L"</number:date-style>", pos);
			if (end == std::wstring::npos)
				break;
			const std::wstring style = xml.substr(pos, end - pos);
			std::wstring children;
			for (size_t p = style.find(L"<number:", 1); p != std::wstring::npos; p = style.find(L"<number:", p + 1))
			{
				const size_t name_end = style.find_first_of(L" />", p + 8);
				const std::wstring name = style.substr(p + 8, name_end - p - 8);
				const std::wstring tag = style.substr(p, style.find(L'>', p) - p + 1);
				std::wstring child;
				if (name == L"text")
				{
					const size_t text = p + tag.size();
					child = L"'" + style.substr(text, style.find(L"</number:text>", text) - text) + L"'";
				}
				else
				{
					child = name;
					if (name == L"month" && attribute(tag, L"number:textual") == L"true")
						child = L"month-name";
					if (attribute(tag, L"number:style") == L"long")
						child += L":long";
				}
				children += (children.empty() ? L"" : L" ") + child;
			}
			styles.insert(children);
			pos = end;
		}
		return styles;
	}

	std::string narrow(const std::wstring& text)
	{
		return std::string(text.begin(), text.end());
	}
}

TEST(XlsxToOds, DateStyleQuotedText)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/date_style_text_quotes.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";

	const std::wstring content = read_part(dir, L"content.xml");
	const std::wstring styles = read_part(dir, L"styles.xml");

	std::set<std::wstring> found = date_styles(content);
	for (const std::wstring& style : date_styles(styles))
		found.insert(style);
	std::string all;
	for (const std::wstring& style : found)
		all += "\n  " + narrow(style);

	const std::wstring expected[] = {
		L"'Stand: ' day:long '.' month:long '.' year:long",				// A1 "Stand: "dd.mm.yyyy
		L"day ' de ' month-name:long ' de ' year:long",					// A2 d" de "mmmm" de "yyyy
		L"'Datum ' month-name:long ' ' year:long",						// A3 "Datum "mmmm yyyy
		L"day:long '.' month:long '.' year:long ' um ' hours:long ':' minutes:long",	// A4 dd.mm.yyyy" um "hh:mm
		L"year:long '-' month:long '-' day:long",						// A5 yyyy\-mm\-dd
		L"day:long '.' month:long '.' year:long ' ' 'hh'",				// A6 dd\.mm\.yyyy \h\h
		L"day '. ' month-name:long ',' ' ' year",						// A7 d. mmmm"," yy
		L"month-name:long ' de' ' ' year:long",							// A8 mmmm" de" yyyy
	};
	for (const std::wstring& style : expected)
		EXPECT_EQ(found.count(style), 1u) << "missing date style " << narrow(style) << "; found:" << all;

	for (const std::wstring* part : {&styles, &content})
	{
		EXPECT_EQ(part->find(L"<number:text>&quot;"), std::wstring::npos) << "a number:text keeps its quote marks";
		EXPECT_EQ(part->find(L"&quot;</number:text>"), std::wstring::npos) << "a number:text keeps its quote marks";
		EXPECT_EQ(part->find(L"\\</number:text>"), std::wstring::npos) << "a number:text keeps a backslash";
		EXPECT_EQ(part->find(L"<number:text>\\"), std::wstring::npos) << "a number:text keeps a backslash";
	}
}

// XLSX -> ODS: hh, mm (minutes) and ss of a date format with a time show two digits. Before, the date style writer gave
// number:hours, number:minutes and number:seconds no number:style, so a saved 09:05:04 showed as 9:5:4. h, m and s
// stay short.
TEST(XlsxToOds, DateStyleTimePartsKeepTheirLength)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/date_style_time_parts.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";

	const std::wstring content = read_part(dir, L"content.xml");
	const std::wstring styles = read_part(dir, L"styles.xml");

	std::set<std::wstring> found = date_styles(content);
	for (const std::wstring& style : date_styles(styles))
		found.insert(style);
	std::string all;
	for (const std::wstring& style : found)
		all += "\n  " + narrow(style);

	const std::wstring expected[] = {
		L"day:long '.' month:long '.' year:long ' ' hours:long ':' minutes:long",						// A1 dd.mm.yyyy hh:mm
		L"year:long '-' month:long '-' day:long ' ' hours:long ':' minutes:long ':' seconds:long",	// A2 yyyy-mm-dd hh:mm:ss
		L"day '.' month '.' year:long ' ' hours ':' minutes ':' seconds",								// A3 d.m.yyyy h:m:s
		L"day:long '.' month:long '.' year:long ' ' hours ':' minutes:long",							// A4 dd.mm.yyyy h:mm
	};
	for (const std::wstring& style : expected)
		EXPECT_EQ(found.count(style), 1u) << "missing date style " << narrow(style) << "; found:" << all;
}
