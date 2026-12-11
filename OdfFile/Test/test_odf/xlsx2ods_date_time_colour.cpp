// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: a date or time format that starts with a colour ([Red]d-mmm-yy, [Red]hh:mm) keeps its colour as
// fo:color, and the letters of the colour are no date or time parts.

#include "gtest/gtest.h"

#include "common.h"

#include <algorithm>
#include <cwctype>
#include <string>
#include <vector>

namespace
{
	// Every number:date-style and number:time-style of styles.xml.
	std::vector<std::wstring> date_time_styles(const std::wstring& file = L"ExampleFiles/date_time_colour.xlsx")
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(file);
		if (dir.empty())
			return {};

		const std::wstring xml = read_part(dir, L"styles.xml");
		EXPECT_TRUE(is_well_formed(xml));

		std::vector<std::wstring> styles;
		for (const std::wstring kind : {L"date-style", L"time-style"})
		{
			const std::wstring open = L"<number:" + kind + L" ";
			const std::wstring close = L"</number:" + kind + L">";
			for (size_t pos = xml.find(open); pos != std::wstring::npos; pos = xml.find(open, pos + 1))
			{
				const size_t end = xml.find(close, pos);
				if (end != std::wstring::npos)
					styles.push_back(xml.substr(pos, end + close.size() - pos));
			}
		}
		return styles;
	}

	size_t count(const std::wstring& xml, const std::wstring& piece)
	{
		size_t n = 0;
		for (size_t pos = xml.find(piece); pos != std::wstring::npos; pos = xml.find(piece, pos + 1))
			++n;
		return n;
	}

	// The text of all number:text elements of a style, in lower case.
	std::wstring texts(const std::wstring& style)
	{
		std::wstring result;
		const std::wstring open = L"<number:text>";
		for (size_t pos = style.find(open); pos != std::wstring::npos; pos = style.find(open, pos + 1))
		{
			const size_t start = pos + open.size();
			const size_t end = style.find(L"</number:text>", start);
			if (end != std::wstring::npos)
				result += style.substr(start, end - start);
		}
		std::transform(result.begin(), result.end(), result.begin(), ::towlower);
		return result;
	}

	// The styles with the given colour.
	std::vector<std::wstring> with_color(const std::vector<std::wstring>& styles, const std::wstring& color)
	{
		std::vector<std::wstring> result;
		for (const std::wstring& style : styles)
			if (style.find(L"fo:color=\"" + color + L"\"") != std::wstring::npos)
				result.push_back(style);
		return result;
	}
}

// [Red]d-mmm-yy, [Red]hh:mm, [Magenta]d-mmm: no part of the colour name is written as text ("]") or as a day, hours
// or minutes.
TEST(XlsxToOdsDateTimeColour, ColourIsNoPartOfTheDate)
{
	const std::vector<std::wstring> styles = date_time_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	for (const std::wstring& style : styles)
	{
		EXPECT_EQ(style.find(L"]</number:text>"), std::wstring::npos) << style;
		EXPECT_EQ(style.find(L"[</number:text>"), std::wstring::npos) << style;
		EXPECT_LE(count(style, L"<number:day"), 1u) << style;
		EXPECT_LE(count(style, L"<number:hours"), 1u) << style;
	}
}

// [Red]d-mmm-yy: a red date style with day, month name and year. The red style with hours ([Red]hh:mm) is checked
// by RedHoursAndMinutes.
TEST(XlsxToOdsDateTimeColour, RedDate)
{
	const std::vector<std::wstring> red = with_color(date_time_styles(), L"#ff0000");

	int found = 0;
	for (const std::wstring& style : red)
	{
		if (style.find(L"<number:date-style ") != 0 || style.find(L"<number:hours") != std::wstring::npos)
			continue;
		++found;
		EXPECT_EQ(count(style, L"<number:day"), 1u) << style;
		EXPECT_NE(style.find(L"number:textual=\"true\""), std::wstring::npos) << style;
		EXPECT_EQ(count(style, L"<number:year"), 1u) << style;
		EXPECT_EQ(style.find(L"<number:minutes"), std::wstring::npos) << style;
	}
	EXPECT_EQ(found, 1);
}

// [Red]hh:mm: a red style with hours and minutes and no day (the "d" of "Red" was written as a day before). It may be a
// date style: hh:mm has only two parts, which the type detection does not take for a time, with or without a colour.
TEST(XlsxToOdsDateTimeColour, RedHoursAndMinutes)
{
	const std::vector<std::wstring> red = with_color(date_time_styles(), L"#ff0000");

	int found = 0;
	for (const std::wstring& style : red)
	{
		if (style.find(L"<number:hours") == std::wstring::npos)
			continue;
		++found;
		EXPECT_EQ(count(style, L"<number:hours"), 1u) << style;
		EXPECT_EQ(count(style, L"<number:minutes"), 1u) << style;
		EXPECT_EQ(style.find(L"<number:day"), std::wstring::npos) << style;
	}
	EXPECT_EQ(found, 1);
}

// [Blue], [Green] and [Magenta] keep their colour; [Color10] is no colour of the default palette and is dropped, as
// is the colour of a format without one.
TEST(XlsxToOdsDateTimeColour, OtherColours)
{
	const std::vector<std::wstring> styles = date_time_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	const std::vector<std::wstring> blue = with_color(styles, L"#0000ff");
	ASSERT_EQ(blue.size(), 1u);
	EXPECT_EQ(count(blue[0], L"<number:day number:style=\"long\""), 1u) << blue[0];

	const std::vector<std::wstring> green = with_color(styles, L"#00ff00");
	ASSERT_EQ(green.size(), 1u);
	EXPECT_EQ(count(green[0], L"<number:hours"), 1u) << green[0];
	EXPECT_EQ(count(green[0], L"<number:day"), 1u) << green[0];

	const std::vector<std::wstring> magenta = with_color(styles, L"#ff00ff");
	ASSERT_EQ(magenta.size(), 1u);
	EXPECT_EQ(magenta[0].find(L"<number:minutes"), std::wstring::npos) << magenta[0];
	EXPECT_EQ(count(magenta[0], L"<number:day"), 1u) << magenta[0];

	EXPECT_EQ(std::count_if(styles.begin(), styles.end(),
					   [](const std::wstring& style) { return style.find(L"fo:color=") != std::wstring::npos; }),
			  5);
}

// [Red]hh:mm:ss has three time parts and is a time style, so its colour is written by the time-style path. "red" and
// "]" are no text of the style.
TEST(XlsxToOdsDateTimeColour, RedTimeStyle)
{
	const std::vector<std::wstring> styles = date_time_styles(L"ExampleFiles/date_time_colour_more.xlsx");
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	int found = 0;
	for (const std::wstring& style : styles)
	{
		if (style.find(L"<number:time-style ") != 0)
			continue;
		++found;
		EXPECT_NE(style.find(L"fo:color=\"#ff0000\""), std::wstring::npos) << style;
		EXPECT_EQ(count(style, L"<number:hours"), 1u) << style;
		EXPECT_EQ(count(style, L"<number:minutes"), 1u) << style;
		EXPECT_EQ(count(style, L"<number:seconds"), 1u) << style;
		EXPECT_EQ(texts(style).find(L"red"), std::wstring::npos) << style;
		EXPECT_EQ(texts(style).find(L"]"), std::wstring::npos) << style;
	}
	EXPECT_EQ(found, 1);
}

// [RED]d-mmm-yy (upper case), [$-409][Blue]d-mmm-yy (a locale in front of the colour) and [Green][Blue]dd.mm.yyyy (two
// colours: the first one is used) are date styles with their colour and day, month and year.
TEST(XlsxToOdsDateTimeColour, ColourCaseLocaleAndSecondColour)
{
	const std::vector<std::wstring> styles = date_time_styles(L"ExampleFiles/date_time_colour_more.xlsx");
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	for (const std::wstring& style : styles)
	{
		EXPECT_EQ(texts(style).find(L"]"), std::wstring::npos) << style;
		EXPECT_EQ(texts(style).find(L"$"), std::wstring::npos) << style;
	}

	std::vector<std::wstring> red;
	for (const std::wstring& style : with_color(styles, L"#ff0000"))
		if (style.find(L"<number:date-style ") == 0)
			red.push_back(style);
	ASSERT_EQ(red.size(), 1u);
	EXPECT_EQ(count(red[0], L"<number:day"), 1u) << red[0];
	EXPECT_NE(red[0].find(L"number:textual=\"true\""), std::wstring::npos) << red[0];
	EXPECT_EQ(count(red[0], L"<number:year"), 1u) << red[0];

	const std::vector<std::wstring> blue = with_color(styles, L"#0000ff");
	ASSERT_EQ(blue.size(), 1u);
	EXPECT_NE(blue[0].find(L"number:language=\"en\""), std::wstring::npos) << blue[0];
	EXPECT_EQ(count(blue[0], L"<number:day"), 1u) << blue[0];
	EXPECT_NE(blue[0].find(L"number:textual=\"true\""), std::wstring::npos) << blue[0];
	EXPECT_EQ(count(blue[0], L"<number:year"), 1u) << blue[0];

	const std::vector<std::wstring> green = with_color(styles, L"#00ff00");
	ASSERT_EQ(green.size(), 1u);
	EXPECT_EQ(count(green[0], L"<number:day number:style=\"long\""), 1u) << green[0];
	EXPECT_EQ(count(green[0], L"fo:color="), 1u) << green[0];
}

// [Red]mm/dd/yyyy, [Blue]mmm-yy, [Green]m/d/yyyy: with the colour removed, the date starts with m, which is the month
// (no hours come before it and no seconds after it), not minutes.
TEST(XlsxToOdsDateTimeColour, ColouredMonthFirstDates)
{
	const std::vector<std::wstring> styles = date_time_styles(L"ExampleFiles/date_time_colour_month_first.xlsx");
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	int found = 0;
	for (const std::wstring& style : styles)
	{
		if (style.find(L"fo:color=") == std::wstring::npos)
			continue;
		++found;
		EXPECT_EQ(count(style, L"<number:month"), 1u) << style;
		EXPECT_EQ(style.find(L"<number:minutes"), std::wstring::npos) << style;
		EXPECT_EQ(count(style, L"<number:year"), 1u) << style;
	}
	EXPECT_EQ(found, 3);
}
