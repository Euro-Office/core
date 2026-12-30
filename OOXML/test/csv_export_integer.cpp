/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> csv: a number format without decimals rounds the value half away from zero, as Excel shows it, instead of
// cutting the fraction off.
// ExampleFiles/xlsx2csv/integer_formats.xlsx (built by make_integer_fixture.py there) has one case per row:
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
	std::map<std::string, std::string> ExportIntegers(std::string& error)
	{
		std::map<std::string, std::string> cells;
		std::wstring source = L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2csv" FILE_SEPARATOR_STR L"integer_formats.xlsx";
		std::wstring workDir = GetWorkDir();
		std::wstring csv = workDir + FILE_SEPARATOR_STR + L"integer_formats.csv";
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

// Built-in formats 1 (0), 3 (#,##0) and 9 (0%) and a custom format with a unit round to the nearest whole number;
// halves go away from zero.
TEST(CsvExportInteger, RoundsHalfAwayFromZero)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportIntegers(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["zero_up"], "1");
	EXPECT_EQ(cells["zero_half"], "3");
	EXPECT_EQ(cells["zero_negative_half"], "-3");
	EXPECT_EQ(cells["grouped_up"], "13000");
	EXPECT_EQ(cells["grouped_half"], "3");
	EXPECT_EQ(cells["percent_up"], "26%");
	EXPECT_EQ(cells["unit_half"], "3 pcs");
	EXPECT_EQ(cells["unit_negative_half"], "-3 pcs");
}

// Whole numbers and formats with decimals keep their output; a value too large for a 64-bit integer is written as
// stored.
TEST(CsvExportInteger, OtherValues)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportIntegers(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["percent_whole"], "60%");
	EXPECT_EQ(cells["whole"], "7");
	EXPECT_EQ(cells["out_of_range"], "1e+20");
	EXPECT_EQ(cells["decimals"], "2.50");
	EXPECT_EQ(cells["decimals_up"], "0.26");
}
