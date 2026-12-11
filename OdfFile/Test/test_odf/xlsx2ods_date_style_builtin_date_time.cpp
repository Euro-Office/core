// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: the built-in number format 22 (m/d/yy h:mm, Excel's default for a date with a time) must become a
// date style with month, day, year, hours and minutes. It was written as a time style that started with minutes and
// held "d" and "yy" as text, so 2024-01-02 09:05 showed as "5/d/yy 9:05".

#include "gtest/gtest.h"

#include "common.h"

#include <map>
#include <string>
#include <vector>

namespace
{
	// Every element of the given kind (e.g. L"date-style") in the part, from its start tag to its end tag.
	std::vector<std::wstring> data_styles(const std::wstring& xml, const std::wstring& kind)
	{
		std::vector<std::wstring> styles;
		const std::wstring start = L"<number:" + kind + L" ";
		const std::wstring stop = L"</number:" + kind + L">";
		size_t pos = 0;
		while ((pos = xml.find(start, pos)) != std::wstring::npos)
		{
			const size_t end = xml.find(stop, pos);
			if (end == std::wstring::npos)
				break;
			styles.push_back(xml.substr(pos, end - pos));
			pos = end;
		}
		return styles;
	}

	// The date and time fields of a data style in order, e.g. "month day year".
	std::string fields(const std::wstring& style)
	{
		static const std::vector<std::wstring> names = {L"month", L"day", L"year", L"hours", L"minutes", L"seconds"};
		std::string result;
		for (size_t pos = style.find(L"<number:", 1); pos != std::wstring::npos; pos = style.find(L"<number:", pos + 1))
		{
			const size_t name_end = style.find_first_of(L" />", pos + 8);
			const std::wstring name = style.substr(pos + 8, name_end - pos - 8);
			for (const std::wstring& n : names)
			{
				if (n == name)
				{
					result += (result.empty() ? "" : " ") + std::string(name.begin(), name.end());
					break;
				}
			}
		}
		return result;
	}

	// True when a number:text element of the style holds a letter, such as the "d" and "yy" of a misread date.
	bool has_letter_text(const std::wstring& style)
	{
		const std::wstring open = L"<number:text>";
		for (size_t pos = style.find(open); pos != std::wstring::npos; pos = style.find(open, pos + 1))
		{
			const size_t start = pos + open.size();
			const size_t end = style.find(L'<', start);
			for (size_t i = start; i < end && i < style.size(); ++i)
			{
				const wchar_t c = style[i];
				if ((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z'))
					return true;
			}
		}
		return false;
	}
}

TEST(XlsxToOds, DateStyleBuiltinDateTime)
{
	// A1 2024-01-02 09:05 under built-in 22 (m/d/yy h:mm), A2 2024-01-02 under built-in 14 (mm-dd-yy),
	// A3 09:05 under built-in 20 (h:mm)
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/date_style_builtin_date_time.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";

	std::map<std::string, int> dates, times;
	int letter_times = 0;
	std::wstring cells;
	for (const std::wstring part : {L"styles.xml", L"content.xml"})
	{
		const std::wstring xml = read_part(dir, part);
		for (const std::wstring& style : data_styles(xml, L"date-style"))
			++dates[fields(style)];
		for (const std::wstring& style : data_styles(xml, L"time-style"))
		{
			++times[fields(style)];
			if (has_letter_text(style))
				++letter_times;
		}
		if (part == std::wstring(L"content.xml"))
			cells = xml;
	}
	std::string all;
	for (const auto& f : dates)
		all += "\n  date: " + f.first + " x" + std::to_string(f.second);
	for (const auto& f : times)
		all += "\n  time: " + f.first + " x" + std::to_string(f.second);

	// A1: a date style with the time, not a time style that starts with minutes
	EXPECT_EQ(dates["month day year hours minutes"], 1) << all;
	EXPECT_EQ(times["minutes hours minutes"], 0) << all;
	EXPECT_EQ(letter_times, 0) << all;
	// A2 and A3 did not change
	EXPECT_EQ(dates["month day year"], 1) << all;
	EXPECT_EQ(times["hours minutes"], 1) << all;
	// the value of A1 keeps its date and time; only the hour is checked, because the writer cuts the
	// serial 45293.378472... to 09:04:59 instead of rounding it to 09:05:00, which is not this test's subject
	EXPECT_NE(cells.find(L"office:date-value=\"2024-01-02T09:0"), std::wstring::npos);
}
