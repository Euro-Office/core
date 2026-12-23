// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: time formats in upper case (HH:MM:SS, h:mm:ss AM/PM, the built-in
// formats 18 and 19) and the AM/PM marker. The time parts must become number:hours,
// number:minutes, number:seconds and one number:am-pm, not number:text with the
// letters of the format code.

#include "gtest/gtest.h"

#include "common.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
	// Every number:time-style and number:date-style element of the part, from its start tag to its end tag.
	std::vector<std::wstring> time_and_date_styles(const std::wstring& xml)
	{
		std::vector<std::wstring> styles;
		for (const std::wstring kind : {L"time-style", L"date-style"})
		{
			size_t pos = 0;
			while ((pos = xml.find(L"<number:" + kind + L" ", pos)) != std::wstring::npos)
			{
				const size_t end = xml.find(L"</number:" + kind + L">", pos);
				if (end == std::wstring::npos)
					break;
				styles.push_back(xml.substr(pos, end - pos));
				pos = end;
			}
		}
		return styles;
	}

	// The texts of the number:text children, in order.
	std::vector<std::wstring> texts(const std::wstring& style)
	{
		std::vector<std::wstring> result;
		const std::wstring open = L"<number:text>";
		size_t pos = 0;
		while ((pos = style.find(open, pos)) != std::wstring::npos)
		{
			pos += open.size();
			const size_t end = style.find(L"</number:text>", pos);
			if (end == std::wstring::npos)
				break;
			result.push_back(style.substr(pos, end - pos));
			pos = end;
		}
		return result;
	}
}

TEST(XlsxToOds, TimeStyleUpperCaseAndAmPm)
{
	// A1 HH:MM:SS, A2 built-in 19 (h:mm:ss AM/PM), A3 h:mm am/pm (lower case: a time or a date style, with one am-pm either way),
	// A4 HH:MM:SS "Std UTC"
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/time_style_am_pm.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";
	const std::wstring xml = read_part(dir, L"styles.xml");
	ASSERT_FALSE(xml.empty());

	const std::vector<std::wstring> styles = time_and_date_styles(xml);
	ASSERT_GE(styles.size(), 4u);

	int am_pm = 0, long_seconds_24h = 0, literal = 0;
	for (const std::wstring& style : styles)
	{
		const std::wstring tag = style.substr(0, style.find(L'>') + 1);

		if (style.find(L"UTC") != std::wstring::npos || style.find(L"utc") != std::wstring::npos)
		{
			// the letters of a literal stay text as they are: "Std" is no seconds field, "UTC" keeps its case, and the
			// quoted run is one text
			++literal;
			const std::string name(tag.begin(), tag.end());
			EXPECT_NE(style.find(L"<number:text>Std UTC</number:text>"), std::wstring::npos) << name;
			size_t seconds = 0;
			const std::wstring field = L"<number:seconds";
			for (size_t pos = style.find(field); pos != std::wstring::npos; pos = style.find(field, pos + 1))
				++seconds;
			EXPECT_EQ(seconds, 1u) << name;
			for (const std::wstring& text : texts(style))
				EXPECT_EQ(text.find(L'"'), std::wstring::npos) << "text '" << std::string(text.begin(), text.end()) << "' in " << name;
			continue;
		}

		// only separators are text: no letters of the format code and no "/" of AM/PM
		for (const std::wstring& text : texts(style))
			EXPECT_TRUE(text == L":" || text == L" ") << "text '" << std::string(text.begin(), text.end()) << "' in "
														<< std::string(tag.begin(), tag.end());
		EXPECT_EQ(style.find(L"</number:text><number:text>"), std::wstring::npos)
			<< "adjacent number:text in " << std::string(tag.begin(), tag.end());
		EXPECT_NE(style.find(L"<number:hours"), std::wstring::npos) << std::string(tag.begin(), tag.end());
		EXPECT_NE(style.find(L"<number:minutes"), std::wstring::npos) << std::string(tag.begin(), tag.end());

		if (style.find(L"<number:am-pm") != std::wstring::npos)
			++am_pm;
		else if (style.find(L"<number:hours number:style=\"long\"") != std::wstring::npos &&
				 style.find(L"<number:seconds number:style=\"long\"") != std::wstring::npos)
			++long_seconds_24h;
	}
	// h:mm:ss AM/PM and h:mm am/pm keep their marker, HH:MM:SS is hours, minutes and seconds
	EXPECT_EQ(am_pm, 2);
	EXPECT_EQ(long_seconds_24h, 1);
	EXPECT_EQ(literal, 1);
}

TEST(XlsxToOds, TimeStyleQuotedAndEscapedLetters)
{
	// A1 HH:MM "Uhr", A2 HH:MM:SS\M, A3 HH:MM "H": letters inside quotes or after a backslash are text,
	// never a time field, whatever their case; the quotes and the escaping backslash are not shown
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/time_style_literal.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";
	const std::wstring xml = read_part(dir, L"styles.xml");
	ASSERT_FALSE(xml.empty());

	const std::vector<std::wstring> styles = time_and_date_styles(xml);
	ASSERT_GE(styles.size(), 3u);

	auto count = [](const std::wstring& style, const std::wstring& field)
	{
		size_t n = 0;
		for (size_t pos = style.find(field); pos != std::wstring::npos; pos = style.find(field, pos + 1))
			++n;
		return n;
	};
	int uhr = 0, m = 0, h = 0;
	for (const std::wstring& style : styles)
	{
		const std::wstring tag = style.substr(0, style.find(L'>') + 1);
		const std::string name(tag.begin(), tag.end());
		const std::vector<std::wstring> text = texts(style);
		auto has_text = [&text](const std::wstring& t) { return std::find(text.begin(), text.end(), t) != text.end(); };

		// one hours and one minutes field each (seconds only in HH:MM:SS\M), no am-pm made of the literal
		EXPECT_EQ(count(style, L"<number:hours"), 1u) << name;
		EXPECT_EQ(count(style, L"<number:minutes"), 1u) << name;
		EXPECT_EQ(count(style, L"<number:seconds"), has_text(L"M") ? 1u : 0u) << name;
		EXPECT_EQ(count(style, L"<number:am-pm"), 0u) << name;
		// neither the quotes around a literal nor the backslash before it are shown, and no empty text
		for (const std::wstring& t : text)
		{
			EXPECT_EQ(t.find_first_of(L"\"\\"), std::wstring::npos) << "text '" << std::string(t.begin(), t.end()) << "' in " << name;
			EXPECT_FALSE(t.empty()) << "empty text in " << name;
		}

		if (has_text(L"Uhr"))
			++uhr;
		else if (has_text(L"M"))
			++m;
		else if (has_text(L"H"))
			++h;
	}
	EXPECT_EQ(uhr, 1);
	EXPECT_EQ(m, 1);
	EXPECT_EQ(h, 1);
}

TEST(XlsxToOds, TimeStyleLeadingQuoteAndEscapedRun)
{
	// A1 "Zeit: "hh:mm:ss, A2 [$-407]"Std "hh:mm:ss: a quoted literal before the first time part is text, the time parts
	// after it stay time fields, and the locale prefix before the quote is not shown. A3 hh\hmm:ss: the backslash makes
	// only the first "h" of "hmm" text, the "mm" after it stays minutes
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/time_style_literal_lead.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";
	const std::wstring xml = read_part(dir, L"styles.xml");
	ASSERT_FALSE(xml.empty());

	const std::vector<std::wstring> styles = time_and_date_styles(xml);
	ASSERT_GE(styles.size(), 3u);

	auto count = [](const std::wstring& style, const std::wstring& field)
	{
		size_t n = 0;
		for (size_t pos = style.find(field); pos != std::wstring::npos; pos = style.find(field, pos + 1))
			++n;
		return n;
	};
	int zeit = 0, std_hours = 0, escaped_h = 0;
	for (const std::wstring& style : styles)
	{
		const std::wstring tag = style.substr(0, style.find(L'>') + 1);
		const std::string name(tag.begin(), tag.end());
		const std::vector<std::wstring> text = texts(style);
		auto has_text = [&text](const std::wstring& t) { return std::find(text.begin(), text.end(), t) != text.end(); };

		// hh:mm:ss after the literal: one long hours, minutes and seconds field each, no am-pm
		EXPECT_EQ(count(style, L"<number:hours number:style=\"long\""), 1u) << name;
		EXPECT_EQ(count(style, L"<number:minutes number:style=\"long\""), 1u) << name;
		EXPECT_EQ(count(style, L"<number:seconds number:style=\"long\""), 1u) << name;
		EXPECT_EQ(count(style, L"<number:am-pm"), 0u) << name;
		// no quote, backslash or locale prefix in the text, and no empty text
		for (const std::wstring& t : text)
		{
			EXPECT_EQ(t.find_first_of(L"\"\\[$"), std::wstring::npos) << "text '" << std::string(t.begin(), t.end()) << "' in " << name;
			EXPECT_FALSE(t.empty()) << "empty text in " << name;
		}

		// each quoted literal is one text, with its colon and spaces
		for (const std::wstring literal : {L"Zeit: ", L"Std "})
		{
			if (!has_text(literal))
				continue;
			// the literal comes first, the hours after it
			EXPECT_LT(style.find(L">" + std::wstring(literal) + L"<"), style.find(L"<number:hours")) << name;
			++(literal == std::wstring(L"Zeit: ") ? zeit : std_hours);
		}
		if (has_text(L"h"))
		{
			// hours, the escaped "h", then minutes
			const size_t h = style.find(L">h<");
			EXPECT_LT(style.find(L"<number:hours"), h) << name;
			EXPECT_LT(h, style.find(L"<number:minutes")) << name;
			++escaped_h;
		}
	}
	EXPECT_EQ(zeit, 1);
	EXPECT_EQ(std_hours, 1);
	EXPECT_EQ(escaped_h, 1);
}

// The children of a style in order: hh/h, mm/m, ss/s for long/short fields, AM for am-pm, 'text' for the texts
// (adjacent texts joined)
static std::wstring time_style_shape(const std::wstring& style)
{
	std::wstring out;
	bool in_text = false;
	for (size_t pos = style.find(L"<number:", 1); pos != std::wstring::npos; pos = style.find(L"<number:", pos + 1))
	{
		const size_t name_end = style.find_first_of(L" />", pos);
		const std::wstring name = style.substr(pos + 8, name_end - pos - 8);
		const std::wstring tag = style.substr(pos, style.find(L'>', pos) - pos);
		const bool is_long = tag.find(L"number:style=\"long\"") != std::wstring::npos;
		if (name == L"text")
		{
			const size_t begin = style.find(L'>', pos) + 1;
			out += (in_text ? L"" : L"'") + style.substr(begin, style.find(L'<', begin) - begin);
			in_text = true;
			continue;
		}
		if (in_text)
			out += L"'";
		in_text = false;
		if (name == L"hours")
			out += is_long ? L"hh" : L"h";
		else if (name == L"minutes")
			out += is_long ? L"mm" : L"m";
		else if (name == L"seconds")
			out += is_long ? L"ss" : L"s";
		else if (name == L"am-pm")
			out += L"AM";
	}
	if (in_text)
		out += L"'";
	return out;
}

TEST(XlsxToOds, TimeStyleQuoteAcrossDroppedGap)
{
	// Quotes in text that is not a run of letters followed by separators: A1 "UTC+1 "hh:mm:ss (a digit after the letters),
	// A2 [$-F400]"x"hh:mm:ss (a locale prefix with a letter before the quote), A3 hh:mm" (UTC1) "ss (a digit inside the
	// quotes before the last time part). The quoted text is shown as it is, and every time part stays a time field
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/time_style_literal_gap.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";
	const std::wstring xml = read_part(dir, L"styles.xml");
	ASSERT_FALSE(xml.empty());

	const std::vector<std::wstring> styles = time_and_date_styles(xml);
	ASSERT_GE(styles.size(), 3u);

	std::vector<std::wstring> found;
	for (const std::wstring& style : styles)
		found.push_back(time_style_shape(style));
	for (const std::wstring expected : {L"'UTC+1 'hh':'mm':'ss", L"'x'hh':'mm':'ss", L"hh':'mm' (UTC1) 'ss"})
		EXPECT_EQ(std::count(found.begin(), found.end(), expected), 1) << std::string(expected.begin(), expected.end());
}

TEST(XlsxToOds, TimeStyleUnquotedGapTextAndPadding)
{
	// Text outside the runs of letters and separators: A1 "10" h:mm:ss (an unquoted space after a quoted number), A2
	// h:mm:ss_) (_x pads with the width of x: one space, no '_' or ')' text), A3 [$-F400]\Xh:mm:ss (an escaped letter
	// after a locale prefix with digits), A4 -hh:mm:ss (an unquoted minus before the first time part), A5
	// hh:mm:ss_)" Uhr" (padding between the seconds and quoted text: the seconds stay a time field), A6
	// U+4E0A U+5348 / U+4E0B U+5348 h:mm:ss (unquoted: Excel's zh-cn AM/PM marker, one am-pm field), A7 the same
	// marker in quotes before h:mm:ss (text). Every code has three time parts, so the cells get a time style
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/time_style_gap_text.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";
	const std::wstring xml = read_part(dir, L"styles.xml");
	ASSERT_FALSE(xml.empty());

	const std::vector<std::wstring> styles = time_and_date_styles(xml);
	ASSERT_GE(styles.size(), 7u);

	std::vector<std::wstring> found;
	for (const std::wstring& style : styles)
		found.push_back(time_style_shape(style));
	for (const std::wstring expected : {L"'10 'h':'mm':'ss", L"h':'mm':'ss' '", L"'X'h':'mm':'ss", L"'-'hh':'mm':'ss",
										L"hh':'mm':'ss'  Uhr'", L"AMh':'mm':'ss",
										L"'\u4e0a\u5348/\u4e0b\u5348'h':'mm':'ss"})
		EXPECT_EQ(std::count(found.begin(), found.end(), expected), 1) << std::string(expected.begin(), expected.end());
}

TEST(XlsxToOds, TimeStyleQuotedRunIsOneText)
{
	// A1 hh:mm:ss "AM/PM", A2 hh:mm:ss "A/P", A3 hh:mm:ss\A\/\P: one quoted or escaped run is one number:text, so a reader
	// cannot take its letters and its "/" for the AM/PM marker. A4 hh:mm:ss A/P (unquoted) is Excel's A/P marker and is
	// still written as the three texts 'A', '/', 'P', as before
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/time_style_quoted_run.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";
	const std::wstring xml = read_part(dir, L"styles.xml");
	ASSERT_FALSE(xml.empty());

	const std::vector<std::wstring> styles = time_and_date_styles(xml);
	ASSERT_GE(styles.size(), 4u);

	std::vector<std::vector<std::wstring>> found;
	for (const std::wstring& style : styles)
	{
		const std::wstring tag = style.substr(0, style.find(L'>') + 1);
		EXPECT_EQ(style.find(L"<number:am-pm"), std::wstring::npos) << std::string(tag.begin(), tag.end());
		found.push_back(texts(style));
	}
	const std::vector<std::vector<std::wstring>> expected = {
		{L":", L":", L" ", L"AM/PM"}, {L":", L":", L" ", L"A/P"}, {L":", L":", L"A/P"}, {L":", L":", L" ", L"A", L"/", L"P"}};
	for (const std::vector<std::wstring>& e : expected)
	{
		std::string shown;
		for (const std::wstring& t : e)
			shown += "'" + std::string(t.begin(), t.end()) + "' ";
		EXPECT_EQ(std::count(found.begin(), found.end(), e), 1) << shown;
	}
}
