/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> csv: the CSV writer prints a time cell the way its number format shows it.
// ExampleFiles/xlsx2csv/time_formats.xlsx (built by make_fixture.py there) has one case per row: column A is the case
// name, column B a time value with the number format of the case.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <map>
#include <sstream>
#include <string>

namespace
{
	// case name -> exported text of its time cell; empty when the conversion fails.
	std::map<std::string, std::string> ExportTimes(std::string& error)
	{
		std::map<std::string, std::string> cells;
		std::wstring source = L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2csv" FILE_SEPARATOR_STR L"time_formats.xlsx";
		std::wstring workDir = GetWorkDir();
		std::wstring csv = workDir + FILE_SEPARATOR_STR + L"time_formats.csv";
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

	// The same cells through the mail merge export (JSON, one ["name","value"] array per row), which reads the xlsx
	// cells as they are, with their t attribute.
	std::map<std::string, std::string> ExportMailMerge(std::string& error)
	{
		std::map<std::string, std::string> cells;
		std::wstring source = L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2csv" FILE_SEPARATOR_STR L"time_formats.xlsx";
		std::wstring workDir = GetWorkDir();
		std::wstring json = workDir + FILE_SEPARATOR_STR + L"time_formats.json";
		int code = ConvertFile(CreateParamsFile(source, json, workDir, 0, AVS_OFFICESTUDIO_FILE_OTHER_JSON));
		if (code != 0 || !NSFile::CFileBinary::Exists(json))
		{
			error = "x2t returned " + std::to_string(code) + " converting time_formats.xlsx to JSON";
			return cells;
		}

		std::string text = ReadFileBytes(json);
		for (size_t start = text.find("[\""); start != std::string::npos; start = text.find("[\"", start + 1))
		{
			size_t comma = text.find("\",\"", start);
			size_t end = comma == std::string::npos ? std::string::npos : text.find("\"]", comma);
			if (end == std::string::npos)
				break;
			cells[text.substr(start + 2, comma - start - 2)] = text.substr(comma + 3, end - comma - 3);
		}
		return cells;
	}
}

// Built-in formats 18 (h:mm AM/PM) and 19 (h:mm:ss AM/PM) and a custom hh:mm AM/PM: the hour after noon is 12 PM,
// the hour after midnight is 12 AM.
TEST(CsvExportTime, TwelveHourClock)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportTimes(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["ampm_noon"], "12:30 PM");
	EXPECT_EQ(cells["ampm_midnight"], "12:30 AM");
	EXPECT_EQ(cells["ampm_evening"], "9:00:00 PM");
	EXPECT_EQ(cells["ampm_morning"], "10:00:01 AM");
	EXPECT_EQ(cells["ampm_custom_noon"], "12:00 PM");
	EXPECT_EQ(cells["clock24_noon"], "12:30");
}

// m or mm right before the seconds is the minutes, as after the hours: built-in format 45 (mm:ss) and a custom m:ss.
// Before or after the day it stays the month.
TEST(CsvExportTime, MinutesBeforeSeconds)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportTimes(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["minsec_builtin"], "01:15");
	EXPECT_EQ(cells["minsec_custom"], "1:15");
	EXPECT_EQ(cells["month_date"], "03/15/2023");
	EXPECT_EQ(cells["month_date_time"], "2023-03-15 12:30:00");
}

// The seconds are rounded before the split into hours, minutes and seconds: 12:30 saved with 15 significant digits, as
// LibreOffice writes it, is not 12:29, also when the value holds a date. Whole seconds are cut, so 23:59:59.999 stays
// 23:59:59. A value that is the next whole day at 15 significant digits is that day at 00:00:00, as in LibreOffice:
// 45000.99999999999 and 0.9999999999999999. 8.64 ms before midnight is still the old day.
TEST(CsvExportTime, RoundedSeconds)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportTimes(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["clock_15_digits"], "12:30");
	EXPECT_EQ(cells["date_time_15_digits"], "2023-03-15 12:30");
	EXPECT_EQ(cells["clock_before_midnight"], "23:59:59");
	EXPECT_EQ(cells["date_time_before_midnight"], "2023-03-16 00:00:00");
	EXPECT_EQ(cells["clock_full_day"], "0:00:00");
	EXPECT_EQ(cells["date_time_not_midnight"], "2023-03-15 23:59:59");
}

// ss.0, ss.00 and ss.000 write the decimals of the seconds, also in built-in format 47 (mm:ss.0). The last decimal is
// rounded, or cut off when rounding would reach the next second: 59.96 with one decimal is 59.9.
TEST(CsvExportTime, FractionalSeconds)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportTimes(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["tenths_builtin"], "01:15.5");
	EXPECT_EQ(cells["tenths_custom"], "01:15.5");
	EXPECT_EQ(cells["hundredths"], "1:02:03.45");
	EXPECT_EQ(cells["thousandths"], "12:00:00.123");
	EXPECT_EQ(cells["tenths_no_carry"], "00:59.9");
}

// A format with the seconds alone (s, ss, ss.0, ss.00) is a time too: it writes the seconds of the minute, not the raw
// serial number or the format text.
TEST(CsvExportTime, SecondsOnly)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportTimes(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["seconds_two_digits"], "05");
	EXPECT_EQ(cells["seconds_one_digit"], "5");
	EXPECT_EQ(cells["seconds_tenths"], "15.5");
	EXPECT_EQ(cells["seconds_hundredths"], "03.45");
}

// Only a leading [$...] locale section may stand next to the seconds: the time writer drops it. A colour section stays
// out of the seconds-only rule, because the time writer would print its text into the cell.
TEST(CsvExportTime, SecondsOnlySections)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportTimes(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["seconds_locale"], "05");
	ASSERT_FALSE(cells["seconds_colour"].empty());
	EXPECT_EQ(cells["seconds_colour"].find('['), std::string::npos) << cells["seconds_colour"];
}

// Elapsed time: the bracketed unit ([h], [hh], [mm], [ss], also built-in format 46 [h]:mm:ss) counts the whole
// duration, days included, without the bracket and without wrapping at 24 hours or 60 minutes; the units after it hold
// the rest. [h] or [mm] alone is a time too. A negative duration gets a minus sign.
TEST(CsvExportTime, ElapsedTime)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportTimes(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["elapsed_hours"], "36:00");
	EXPECT_EQ(cells["elapsed_builtin"], "48:01:00");
	EXPECT_EQ(cells["elapsed_hours_padded"], "06:00:00");
	EXPECT_EQ(cells["elapsed_hours_upper"], "36:00");
	EXPECT_EQ(cells["elapsed_minutes"], "360:00");
	EXPECT_EQ(cells["elapsed_seconds"], "900");
	EXPECT_EQ(cells["elapsed_seconds_tenths"], "75.5");
	EXPECT_EQ(cells["elapsed_hours_hundredths"], "1098:00:00.00");
	EXPECT_EQ(cells["elapsed_negative"], "-36:00");
	EXPECT_EQ(cells["elapsed_hours_alone"], "36");
	EXPECT_EQ(cells["elapsed_minutes_alone"], "360");
}

// The elapsed duration is rounded to the decimals of the seconds the format shows before it is split, as in
// LibreOffice, so a value just below a unit boundary carries into the next unit. A negative duration that rounds to 0
// has no minus sign. AM/PM after [h] counts on from the elapsed hours.
TEST(CsvExportTime, ElapsedTimeRounding)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportTimes(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["elapsed_day_sum"], "24:00");
	EXPECT_EQ(cells["elapsed_15_digits"], "48:00:00");
	EXPECT_EQ(cells["elapsed_round_up"], "1:00:00");
	EXPECT_EQ(cells["elapsed_seconds_round_up"], "901");
	EXPECT_EQ(cells["elapsed_tenths_round_up"], "76.0");
	EXPECT_EQ(cells["elapsed_negative_zero"], "0:00");
	EXPECT_EQ(cells["elapsed_am_pm"], "24:00 PM");
	// Half a second rounds up also when the stored value lands just below it (5.499999999999999 seconds).
	EXPECT_EQ(cells["elapsed_half_second"], "0:00:06");
	EXPECT_EQ(cells["elapsed_half_second_ss"], "15");
	// [mm] and [ss] leave no hours for AM/PM.
	EXPECT_EQ(cells["elapsed_minutes_am_pm"], "1080:00 AM");
	EXPECT_EQ(cells["elapsed_seconds_am_pm"], "64800 AM");
}

// 2^31 days or more and infinity have no date or time: the cell keeps its raw value, also with an elapsed format,
// instead of -2147483648 or a garbled time.
TEST(CsvExportTime, OutOfRangeValues)
{
	std::string error;
	std::map<std::string, std::string> cells = ExportTimes(error);
	ASSERT_TRUE(error.empty()) << error;

	EXPECT_EQ(cells["seconds_huge"], "3000000000");
	EXPECT_EQ(cells["tenths_huge"], "-3000000000");
	EXPECT_EQ(cells["elapsed_huge"], "3000000000");
	// The CSV export reads the cell value as a number before it gets here, so infinity comes back as "inf".
	EXPECT_EQ(cells["seconds_infinite"], "inf");

	std::map<std::string, std::string> merge = ExportMailMerge(error);
	ASSERT_TRUE(error.empty()) << error;
	EXPECT_EQ(merge["seconds_huge"], "3000000000");
	EXPECT_EQ(merge["seconds_infinite"], "1E+400");
}

// t="n" on a number cell (openpyxl writes it on every number) changes nothing: a custom date or time format still
// writes the date or time, in the mail merge export too, not the serial number with the format text around it
// ("46376d-mm-yyyy"). The CSV export gives the same text.
TEST(CsvExportTime, NumberTypedCell)
{
	std::string error;
	std::map<std::string, std::string> merge = ExportMailMerge(error);
	ASSERT_TRUE(error.empty()) << error;
	std::map<std::string, std::string> csv = ExportTimes(error);
	ASSERT_TRUE(error.empty()) << error;

	const std::map<std::string, std::string> expected = {
		{"typed_date", "20-12-2026"},
		{"typed_date_iso", "2026-12-20"},
		{"typed_date_time", "20-12-2026 14:30"},
		{"typed_time", "12:00"},
		{"typed_elapsed", "36:00"},
		{"typed_number", "1.50"},
	};
	for (const auto& cell : expected)
	{
		EXPECT_EQ(merge[cell.first], cell.second) << cell.first << " (mail merge)";
		EXPECT_EQ(csv[cell.first], cell.second) << cell.first << " (CSV)";
	}
}
