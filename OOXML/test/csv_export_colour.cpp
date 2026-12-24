/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> csv: colour ([Red], [Color 10]) and condition ([>=0]) brackets of a number format are not written to the CSV
// and do not change how the value is written.
// ExampleFiles/xlsx2csv/colour_condition_formats.xlsx (built by make_colour_fixture.py there) has one case per row:
// column A is the case name, column B a number with the format of the case.

#include "common.h"

#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <map>
#include <sstream>
#include <string>

namespace
{
	// case name -> exported text of its number cell; empty when the conversion fails.
	std::map<std::string, std::string> ExportColourFormats(std::string& error)
	{
		std::map<std::string, std::string> cells;
		std::wstring source = L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2csv" FILE_SEPARATOR_STR L"colour_condition_formats.xlsx";
		std::wstring workDir = GetWorkDir();
		std::wstring csv = workDir + FILE_SEPARATOR_STR + L"colour_condition_formats.csv";
		if (!ConvertTo(source, csv, workDir, error))
			return cells;

		std::string text = ReadFileBytes(csv);
		if (text.compare(0, 3, "\xEF\xBB\xBF") == 0)
			text.erase(0, 3);
		std::istringstream lines(text);
		std::string line;
		while (std::getline(lines, line))
		{
			if (!line.empty() && line.back() == '\r')
				line.pop_back();
			size_t comma = line.find(',');
			if (comma != std::string::npos)
				cells[line.substr(0, comma)] = line.substr(comma + 1);
		}
		return cells;
	}
}

// A colour or condition in front of a number pattern is dropped; "[Color 10]" no longer lends its digits to the value.
TEST(CsvExportColour, NumberFormats)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportColourFormats(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["red_decimals"], "1.50");
	EXPECT_EQ(cells["colour_index"], "1.5");
	EXPECT_EQ(cells["colour_upper_case"], "2.25");
	EXPECT_EQ(cells["condition"], "1.50");
	EXPECT_EQ(cells["colour_and_condition"], "1.50");
	EXPECT_EQ(cells["plain_decimals"], "1.50");
}

// A bracket inside a quoted literal or behind a backslash is text of the format and stays in the CSV.
TEST(CsvExportColour, LiteralBrackets)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportColourFormats(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["quoted_bracket"], "[Red]1.50");
	EXPECT_EQ(cells["escaped_bracket"], "[Red]1.50");
}

// The letters of a colour are not read as date or time codes.
TEST(CsvExportColour, DateTimeFormats)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportColourFormats(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["red_time"], "18:00");
	EXPECT_EQ(cells["green_date"], "15/03/2023");
	EXPECT_EQ(cells["colour_locale_time"], "18:00");
	EXPECT_EQ(cells["plain_time"], "18:00");
}
