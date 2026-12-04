// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: an m or mm in a date format is the month, unless hours come before it or seconds after it.
// Formats that start with the month (the built-in formats 14 mm-dd-yy and 17 mmm-yy, m/d/yy, mmmm yyyy) must
// become number:month, not number:minutes; h:mm and mm:ss keep their minutes. Letters in quoted text ("Stand: ")
// and escaped letters (\h) are no hours or seconds and do not decide between the month and minutes.

#include "gtest/gtest.h"

#include "common.h"

#include <map>
#include <string>
#include <vector>

namespace
{
	// Every number:date-style element of the part, from its start tag to its end tag.
	std::vector<std::wstring> date_styles(const std::wstring& xml)
	{
		std::vector<std::wstring> styles;
		size_t pos = 0;
		while ((pos = xml.find(L"<number:date-style ", pos)) != std::wstring::npos)
		{
			const size_t end = xml.find(L"</number:date-style>", pos);
			if (end == std::wstring::npos)
				break;
			styles.push_back(xml.substr(pos, end - pos));
			pos = end;
		}
		return styles;
	}

	// The date and time fields of a date style in order, e.g. "month day year"; a textual month is "month-name".
	std::string fields(const std::wstring& style)
	{
		static const std::vector<std::wstring> names = {L"month", L"day", L"year", L"hours", L"minutes", L"seconds"};
		std::string result;
		for (size_t pos = style.find(L"<number:", 1); pos != std::wstring::npos; pos = style.find(L"<number:", pos + 1))
		{
			const size_t name_end = style.find_first_of(L" />", pos + 8);
			const std::wstring name = style.substr(pos + 8, name_end - pos - 8);
			bool known = false;
			for (const std::wstring& n : names)
				known = known || n == name;
			if (!known)
				continue;
			std::string field(name.begin(), name.end());
			const std::wstring tag = style.substr(pos, style.find(L'>', pos) - pos);
			if (name == L"month" && tag.find(L"number:textual=\"true\"") != std::wstring::npos)
				field = "month-name";
			result += (result.empty() ? "" : " ") + field;
		}
		return result;
	}
}

TEST(XlsxToOds, DateStyleMonthFirst)
{
	// A1 built-in 14 (mm-dd-yy), A2 built-in 17 (mmm-yy), A3 mmmm yyyy, A4 mmm d, yyyy, A5 m/d/yy h:mm, A6 mm/dd/yyyy,
	// A7 dd/mm/yyyy, A8 yyyy-mm-dd hh:mm:ss, A9 d/m/yy mm:ss, A10 "Stand: "dd.mm.yyyy, A11 dd/mm/yyyy hh\hmm,
	// A12 "as of "dd/mm/yyyy
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/date_style_month_first.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";

	std::map<std::string, int> found;
	for (const std::wstring part : {L"styles.xml", L"content.xml"})
	{
		const std::wstring xml = read_part(dir, part);
		for (const std::wstring& style : date_styles(xml))
			++found[fields(style)];
	}
	std::string all;
	for (const auto& f : found)
		all += "\n  " + f.first + " x" + std::to_string(f.second);

	// A1 and A6, then A4
	EXPECT_EQ(found["month day year"], 2) << all;
	EXPECT_EQ(found["month-name day year"], 1) << all;
	// A2 and A3: the month name stays
	EXPECT_EQ(found["month-name year"], 2) << all;
	// A5: month first, minutes after the hours
	EXPECT_EQ(found["month day year hours minutes"], 1) << all;
	// A7 and A8 did not change: day or year first
	EXPECT_EQ(found["day month year"], 1) << all;
	EXPECT_EQ(found["year month day hours minutes seconds"], 1) << all;
	// A9: the month, then minutes before the seconds
	EXPECT_EQ(found["day month year minutes seconds"], 1) << all;
	// A10 and A12: the month after the day, whatever letters the quoted text before it holds; A7 too
	int day_month_year = 0;
	for (const auto& f : found)
	{
		const std::string end = "day month year";
		if (f.first.size() >= end.size() && f.first.compare(f.first.size() - end.size(), end.size(), end) == 0)
			day_month_year += f.second;
	}
	EXPECT_EQ(day_month_year, 3) << all;
	// A11: hh\hmm holds minutes after the hours
	EXPECT_EQ(found["day month year hours minutes"], 1) << all;

	// no date style starts with minutes, none shows a month between minutes and seconds or right after the hours,
	// and none shows minutes between the day and the year
	for (const auto& f : found)
	{
		EXPECT_NE(f.first.rfind("minutes", 0), 0u) << all;
		EXPECT_EQ(f.first.find("month seconds"), std::string::npos) << all;
		EXPECT_EQ(f.first.find("hours month"), std::string::npos) << all;
		EXPECT_EQ(f.first.find("day minutes year"), std::string::npos) << all;
	}
}
