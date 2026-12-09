// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: a date format with only one date part (mmmm, mmm, yyyy, dddd, ddd, m, yyyy年) must become a date
// style. Before, these formats got no data style at all: the cell kept a data-style-name nothing defined and showed
// the serial number (44720) instead of "June", "2022" or "Wednesday".
// DOCX -> ODT: a Word field picture is no spreadsheet format. Word decides by case there: M is the month, m the
// minutes, so TIME \@ "mm" shows minutes and TIME \@ "MMMM" the month name.

#include "gtest/gtest.h"

#include "common.h"

#include <map>
#include <set>
#include <string>
#include <vector>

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

	// Every start tag of element name (e.g. L"table:table-cell") in the part.
	std::vector<std::wstring> start_tags(const std::wstring& xml, const std::wstring& name)
	{
		std::vector<std::wstring> tags;
		const std::wstring open = L"<" + name;
		for (size_t pos = xml.find(open); pos != std::wstring::npos; pos = xml.find(open, pos + 1))
		{
			const wchar_t next = pos + open.size() < xml.size() ? xml[pos + open.size()] : L'>';
			if (next != L' ' && next != L'>' && next != L'/')
				continue;
			tags.push_back(xml.substr(pos, xml.find(L'>', pos) - pos + 1));
		}
		return tags;
	}

	// The date fields of every number:date-style of the part in order, by style name, e.g. "month-name:long"; a
	// textual month is "month-name", ":long" marks number:style="long".
	std::vector<std::pair<std::wstring, std::string>> named_date_style_fields(const std::wstring& xml)
	{
		static const std::vector<std::wstring> names = {L"month", L"day", L"year", L"day-of-week", L"hours", L"minutes", L"seconds"};
		std::vector<std::pair<std::wstring, std::string>> styles;
		size_t pos = 0;
		while ((pos = xml.find(L"<number:date-style ", pos)) != std::wstring::npos)
		{
			const size_t end = xml.find(L"</number:date-style>", pos);
			if (end == std::wstring::npos)
				break;
			const std::wstring style = xml.substr(pos, end - pos);
			std::string fields;
			for (size_t p = style.find(L"<number:", 1); p != std::wstring::npos; p = style.find(L"<number:", p + 1))
			{
				const size_t name_end = style.find_first_of(L" />", p + 8);
				const std::wstring name = style.substr(p + 8, name_end - p - 8);
				bool known = false;
				for (const std::wstring& n : names)
					known = known || n == name;
				if (!known)
					continue;
				const std::wstring tag = style.substr(p, style.find(L'>', p) - p + 1);
				std::string field(name.begin(), name.end());
				if (name == L"month" && attribute(tag, L"number:textual") == L"true")
					field = "month-name";
				if (attribute(tag, L"number:style") == L"long")
					field += ":long";
				fields += (fields.empty() ? "" : " ") + field;
			}
			styles.emplace_back(attribute(style.substr(0, style.find(L'>')), L"style:name"), fields);
			pos = end;
		}
		return styles;
	}

	std::vector<std::string> date_style_fields(const std::wstring& xml)
	{
		std::vector<std::string> styles;
		for (const auto& style : named_date_style_fields(xml))
			styles.push_back(style.second);
		return styles;
	}
}

TEST(XlsxToOds, DateStyleSingleField)
{
	// A1 mmmm, A2 mmm, A3 yyyy, A4 dddd, A5 ddd, A6 yyyy年, A7 [$-409]mmmm, A8 mmmm;@, A9 m, all on 2022-06-08 13:45:30;
	// A10 [mm] (elapsed minutes) and A11 0 are no dates.
	// A13 "Month: "mmmm, A14 "Year "yyyy, A15 \m\m\m\m yyyy, A17 mmmm "x" and A18 yyyy"年" are dates too: their
	// quoted and escaped text is written as text, not read as date or time parts.
	// A12 [Blue]mmmm, A16 [$-F800]dddd and A19 [$"-409]mmmm stay without a date style: the writer would read the
	// letters in [Blue] as parts, [$-F800] is the system's long date format, and after a quote in the locale it
	// would write the month as minutes. So do A20 "x"[$-409]mmmm and A21 \x[$-409]yyyy (the writer cuts only a
	// leading locale and would write [$-409] as text), A22 yyyy\ (a backslash that escapes nothing) and A23 yyyy"年
	// (a quote that is never closed).
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/date_style_single_field.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";

	const std::wstring content = read_part(dir, L"content.xml");
	const std::wstring styles = read_part(dir, L"styles.xml");

	std::map<std::string, int> found;
	for (const std::wstring* part : {&styles, &content})
		for (const std::string& fields : date_style_fields(*part))
			++found[fields];
	std::string all;
	int date_styles = 0;
	for (const auto& f : found)
	{
		all += "\n  " + f.first + " x" + std::to_string(f.second);
		date_styles += f.second;
	}

	// A1, A7, A8, A13 and A17, then A2
	EXPECT_EQ(found["month-name:long"], 5) << all;
	EXPECT_EQ(found["month-name"], 1) << all;
	// A3, A6, A14, A15 and A18: the text around the year is no date field, and it is written without quote marks
	EXPECT_EQ(found["year:long"], 5) << all;
	for (const std::wstring* part : {&styles, &content})
	{
		EXPECT_EQ(part->find(L"<number:text>&quot;"), std::wstring::npos) << "a number:text keeps its quote marks";
		EXPECT_EQ(part->find(L"<number:text>\""), std::wstring::npos) << "a number:text keeps its quote marks";
	}
	EXPECT_NE((styles + content).find(L"<number:text>\u5E74</number:text>"), std::wstring::npos) << "A6: the text after the year";
	EXPECT_NE((styles + content).find(L"<number:text>Month: </number:text>"), std::wstring::npos) << "A13: the quoted text";
	EXPECT_NE((styles + content).find(L"<number:text>Year </number:text>"), std::wstring::npos) << "A14: the quoted text";
	// A4, A5
	EXPECT_EQ(found["day-of-week:long"], 1) << all;
	EXPECT_EQ(found["day-of-week"], 1) << all;
	// A9
	EXPECT_EQ(found["month"], 1) << all;
	// A10 [mm] is elapsed time, not a month; A12, A16 and A19-A23 get no date style
	EXPECT_EQ(date_styles, 14) << all;

	// Every data style a cell style names exists, and the cells of A1-A9, A13-A15, A17 and A18 are dates.
	std::set<std::wstring> defined;
	for (const std::wstring* part : {&styles, &content})
		for (const std::wstring& element : {L"number:number-style", L"number:date-style", L"number:time-style",
											L"number:currency-style", L"number:percentage-style",
											L"number:boolean-style", L"number:text-style"})
			for (const std::wstring& tag : start_tags(*part, element))
				defined.insert(attribute(tag, L"style:name"));

	std::map<std::wstring, std::wstring> data_style;
	for (const std::wstring& tag : start_tags(content, L"style:style"))
		data_style[attribute(tag, L"style:name")] = attribute(tag, L"style:data-style-name");

	std::vector<std::wstring> cells;
	for (const std::wstring& tag : start_tags(content, L"table:table-cell"))
		if (!attribute(tag, L"office:value-type").empty())
			cells.push_back(tag);
	ASSERT_EQ(cells.size(), 23u);

	for (size_t row : {0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 13, 14, 16, 17})
	{
		const std::wstring& cell = cells[row];
		const std::wstring name = data_style[attribute(cell, L"table:style-name")];
		const std::string at = "A" + std::to_string(row + 1);
		EXPECT_FALSE(name.empty()) << at;
		EXPECT_EQ(defined.count(name), 1u) << at << " names a data style nothing defines";
		EXPECT_EQ(attribute(cell, L"office:value-type"), L"date") << at;
		EXPECT_EQ(attribute(cell, L"office:date-value").rfind(L"2022-06-08", 0), 0u) << at;
	}
	// A11 stays a number
	EXPECT_EQ(attribute(cells[10], L"office:value-type"), L"float");
	for (size_t row : {11, 15, 18, 19, 20, 21, 22})
		EXPECT_NE(attribute(cells[row], L"office:value-type"), L"date") << "A" << row + 1;
}

TEST(DocxToOdt, TimeFieldMinutesGetNoMonthStyle)
{
	// Word reads a lower-case m in a field picture as the minutes: TIME \@ "mm" shows the minutes. The one-part date
	// rule above is for spreadsheet formats, where mm alone is the month; the field must not get a month style.
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/time_field_minutes.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";

	const std::wstring content = read_part(dir, L"content.xml");
	const std::wstring styles = read_part(dir, L"styles.xml");
	const std::vector<std::wstring> times = start_tags(content, L"text:time");
	ASSERT_EQ(times.size(), 1u);
	const std::wstring name = attribute(times[0], L"style:data-style-name");
	ASSERT_FALSE(name.empty());
	for (const std::wstring* part : {&styles, &content})
	{
		for (const std::wstring& tag : start_tags(*part, L"number:date-style"))
			EXPECT_NE(attribute(tag, L"style:name"), name) << "the time field got a date style";
		for (const std::string& fields : date_style_fields(*part))
			EXPECT_EQ(fields.find("month"), std::string::npos) << fields;
	}
}

TEST(DocxToOdt, TimeFieldPicturesDecideMonthByCase)
{
	// Word reads M as the month and m as the minutes in a field picture, wherever they stand:
	// 1 MMMM, 2 dd.MM.yyyy HH:mm, 3 dd.mm.yyyy (Word shows the minutes in the middle), 4 yyyy, 5 MM/dd/yyyy.
	// 1 and 4 have one date part and got no date style before; 3 got a month.
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/time_field_case.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";

	const std::wstring content = read_part(dir, L"content.xml");
	const std::wstring styles = read_part(dir, L"styles.xml");
	std::map<std::wstring, std::string> fields;
	for (const std::wstring* part : {&styles, &content})
		for (const auto& style : named_date_style_fields(*part))
			fields[style.first] = style.second;

	const std::vector<std::wstring> times = start_tags(content, L"text:time");
	ASSERT_EQ(times.size(), 5u);
	const std::vector<std::string> expected = {
		"month-name:long", "day:long month:long year:long hours:long minutes:long", "day:long minutes:long year:long", "year:long",
		"month:long day:long year:long"};
	for (size_t i = 0; i < times.size(); ++i)
	{
		const std::wstring name = attribute(times[i], L"style:data-style-name");
		EXPECT_FALSE(name.empty()) << "field " << i + 1;
		EXPECT_EQ(fields.count(name), 1u) << "field " << i + 1 << " names no date style";
		EXPECT_EQ(fields[name], expected[i]) << "field " << i + 1;
	}
}
