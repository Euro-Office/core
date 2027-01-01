/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> csv: a number format with a currency or locale section, an escaped letter or a thousands scaling comma is
// not taken for a time; the CSV gets the number, not the format text.
// ExampleFiles/xlsx2csv/currency_formats.xlsx (built by make_currency_fixture.py there) has one case per row:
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
	std::map<std::string, std::string> ExportNumbers(std::string& error)
	{
		std::map<std::string, std::string> cells;
		std::wstring source = L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2csv" FILE_SEPARATOR_STR L"currency_formats.xlsx";
		std::wstring workDir = GetWorkDir();
		std::wstring csv = workDir + FILE_SEPARATOR_STR + L"currency_formats.csv";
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

// The text of [$<symbol>-<locale>] does not count as hours or seconds: the '2' of [$€-2], the 'S' of USD and SEK and
// the 'H' of CHF.
TEST(CsvExportCurrency, CurrencySymbol)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportNumbers(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["euro"], "\xE2\x82\xAC 12.50");
	EXPECT_EQ(cells["euro_escaped_space"], "\xE2\x82\xAC 12.50");
	EXPECT_EQ(cells["usd"], "USD12.50");
	EXPECT_EQ(cells["chf"], "CHF 12.50");
	EXPECT_EQ(cells["sek"], "SEK 7");
}

// The commas of #,##0, and #,##0,, (thousands and millions) and an escaped \h are not a time. The trailing commas
// scale the value by 1000 each and are not shown.
TEST(CsvExportCurrency, CommasAndEscapes)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportNumbers(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["thousands"], "12");
	EXPECT_EQ(cells["millions"], "3");
	EXPECT_EQ(cells["escaped_unit"], "12 h");
}

// Dates and times keep their parts when an escaped separator or a locale section stands between them.
TEST(CsvExportCurrency, DatesAndTimesStay)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportNumbers(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["date_escaped_dots"], "15.03.2023");
	EXPECT_EQ(cells["date_locale"], "15.03.2023");
	EXPECT_EQ(cells["time_escaped_colon"], "12:00");
}

// Two date parts with a comma or a locale section are a date, not the serial number 45000. The month name comes from
// the locale: check the day or year and the start of the name. The CSV quotes a cell that contains a comma.
TEST(CsvExportCurrency, TwoPartDatesStay)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportNumbers(error);
	ASSERT_TRUE(error.empty()) << error;

	const char* dayFirst[] = {"date_day_month_comma", "date_day_month_quoted", "date_locale_day_month"};
	for (const char* name : dayFirst)
		EXPECT_EQ(cells[name].rfind("\"15, Mar", 0), 0u) << name << ": " << cells[name];
	EXPECT_EQ(cells["date_year_month_comma"].rfind("\"2023, Mar", 0), 0u) << cells["date_year_month_comma"];

	const std::string& monthFirst = cells["date_locale_month_day"];
	EXPECT_TRUE(monthFirst.rfind("Mar", 0) == 0 && monthFirst.size() > 3 &&
				monthFirst.compare(monthFirst.size() - 3, 3, " 15") == 0) << monthFirst;
}

// A comma inside quoted text is text, not a thousands scaling comma. The CSV quotes a cell that contains a comma.
TEST(CsvExportCurrency, QuotedComma)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportNumbers(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["quoted_comma"], "\"7,-\"");
	EXPECT_EQ(cells["quoted_comma_large"], "\"1234567,-\"");
	EXPECT_EQ(cells["quoted_comma_decimals"], "\"1.50,\"");
	EXPECT_EQ(cells["quoted_comma_date"], "\"15,03,2023\"");
}

// A scaled value rounds half away from zero like the cell shows it: the scaling must not cut the fraction off.
TEST(CsvExportCurrency, ScaledValuesRound)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportNumbers(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["thousands_round"], "13");
	EXPECT_EQ(cells["thousands_half"], "13");
	EXPECT_EQ(cells["thousands_below_one"], "1");
	EXPECT_EQ(cells["thousands_negative"], "-13");
	EXPECT_EQ(cells["millions_round"], "2");
	EXPECT_EQ(cells["integer_round"], "13");
}

// An escaped quote outside quoted text does not start quoted text: the scaling comma after it still scales.
TEST(CsvExportCurrency, EscapedQuoteIsNotAQuote)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportNumbers(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["escaped_quote"], "12");

	// An escaped backslash (\\) escapes nothing after it: the quote that follows opens quoted text, and the comma
	// after the closing quote still scales: 12345 with \\"a"0, ends in "a12".
	const std::string& backslash = cells["escaped_backslash_quote"];
	EXPECT_TRUE(backslash.size() >= 3 && backslash.compare(backslash.size() - 3, 3, "a12") == 0) << backslash;
}

// A format code with many unclosed [ is no date or time and must not end the file: the cell is written and so is the
// row after it.
TEST(CsvExportCurrency, ManyOpenBracketsKeepTheFile)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportNumbers(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(1u, cells.count("many_brackets"));
	EXPECT_EQ(cells["after_many_brackets"], "7");
}
