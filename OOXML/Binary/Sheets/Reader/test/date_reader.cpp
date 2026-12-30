/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// DateReader turns date text into the serial numbers Excel uses. The CSV import, the t="d" cells of XLSX files and the
// pivot cache dates of XLS files read dates with it.

#include "gtest/gtest.h"

#include "OOXML/Binary/Sheets/Reader/CellFormatController/DateReader.h"

#include <string>

namespace
{
	const double c_dText = -1;

	// The serial number, or c_dText when the text is not a date.
	double Serial(const std::wstring& sText, _INT32 nLcid = 9)
	{
		DateReader oReader(nLcid);
		double dResult = 0;
		bool bDate = false, bTime = false;
		return oReader.GetDigitalDate(sText, dResult, bDate, bTime) ? dResult : c_dText;
	}

	// The same for a t="d" cell.
	double CellSerial(const std::wstring& sText)
	{
		DateReader oReader;
		double dResult = 0;
		bool bDate = false, bTime = false;
		return oReader.GetDateCellValue(sText, dResult, bDate, bTime) ? dResult : c_dText;
	}
}

TEST(DateReader, IsoDatesOutsideTheCalendarAreText)
{
	for (const wchar_t* sText : {L"1950-99-01", L"1950-13-01", L"1950-00-01", L"2024-13-01", L"1950-01-00", L"1950-01-32",
								 L"1950-02-30", L"2024-02-30", L"2023-02-29", L"2100-02-29", L"2024-04-31"})
		EXPECT_EQ(c_dText, Serial(sText)) << std::string(sText, sText + 10);
}

TEST(DateReader, IsoTimesOutsideTheClockAreText)
{
	for (const wchar_t* sText : {L"2024-01-15T25:00:00", L"2024-01-15 25:00:00", L"2024-01-15T24:00:01", L"2024-01-15T10:60:00",
								 L"2024-01-15T10:00:60", L"2024-01-15T10:00:00+24:00", L"2024-01-15T10:00:00+02:60"})
		EXPECT_EQ(c_dText, Serial(sText)) << std::string(sText, sText + 19);
}

TEST(DateReader, IsoYearsFrom1900To9999)
{
	for (const wchar_t* sText : {L"0000-01-01", L"0050-01-01", L"1899-12-31", L"1900-01-01T00:00:00+01:00", L"9999-12-31T23:30:00-01:00"})
		EXPECT_EQ(c_dText, Serial(sText)) << std::string(sText, sText + 10);
	EXPECT_EQ(2958465, Serial(L"9999-12-31"));
}

// Excel counts a 29th of February 1900.
TEST(DateReader, SerialsAroundFebruary1900)
{
	EXPECT_EQ(1, Serial(L"1900-01-01"));
	EXPECT_EQ(31, Serial(L"1900-01-31"));
	EXPECT_EQ(59, Serial(L"1900-02-28"));
	EXPECT_EQ(60, Serial(L"1900-02-29"));
	EXPECT_EQ(61, Serial(L"1900-03-01"));
	EXPECT_EQ(366, Serial(L"1900-12-31"));
	EXPECT_EQ(367, Serial(L"1901-01-01"));
	EXPECT_EQ(1.5, Serial(L"1900-01-01T12:00:00"));
}

TEST(DateReader, SerialsOfLaterYears)
{
	EXPECT_EQ(1462, Serial(L"1904-01-01"));
	EXPECT_EQ(25568, Serial(L"1969-12-31"));
	EXPECT_EQ(25569, Serial(L"1970-01-01"));
	EXPECT_EQ(45306, Serial(L"2024-01-15"));
	EXPECT_EQ(45351, Serial(L"2024-02-29"));
	EXPECT_EQ(45306.25, Serial(L"2024-01-15T06:00:00Z"));
	EXPECT_EQ(45307, Serial(L"2024-01-15T24:00:00"));
}

TEST(DateReader, TheOffsetIsSubtracted)
{
	EXPECT_EQ(45306.25, Serial(L"2024-01-15T08:00:00+02:00"));
	EXPECT_EQ(45306.25, Serial(L"2024-01-15T04:00:00-02:00"));
	EXPECT_EQ(45306.25, Serial(L"2024-01-15T11:30:00+0530"));
	// into the day, month and year before or after
	EXPECT_EQ(45291.75, Serial(L"2024-01-01T00:00:00+06:00"));
	EXPECT_EQ(45292.25, Serial(L"2023-12-31T18:00:00-12:00"));
	EXPECT_EQ(45351.75, Serial(L"2024-03-01T00:00:00+06:00"));
	EXPECT_EQ(45306, Serial(L"2024-01-14T23:00:00-01:00"));
}

TEST(DateReader, DateCellsKeepFractionsOfASecond)
{
	EXPECT_EQ(0.25, CellSerial(L"06:00:00.000"));
	EXPECT_DOUBLE_EQ(21600.007 / 86400, CellSerial(L"06:00:00.007"));
	EXPECT_DOUBLE_EQ(21600.5 / 86400, CellSerial(L"6:00:00.5"));
	EXPECT_DOUBLE_EQ(0.5 / 86400, CellSerial(L"00:00:00.500000"));
	EXPECT_EQ(45306.25, CellSerial(L"2024-01-15T06:00:00.000"));
	EXPECT_DOUBLE_EQ(45306 + 21600.5 / 86400, CellSerial(L"2024-01-15T06:00:00.500"));
	EXPECT_DOUBLE_EQ(45306 + 21600.5 / 86400, CellSerial(L"2024-01-15T08:00:00.500000000+02:00"));
	EXPECT_DOUBLE_EQ(45306 + 0.5 / 86400, CellSerial(L"2024-01-15T00:00:00.500Z"));
	EXPECT_EQ(0.25, CellSerial(L"1899-12-30T06:00:00.000Z"));
	EXPECT_EQ(45306.25, CellSerial(L"2024-01-15T06:00:00"));
	// Excel's time of day alone: digits after the ninth are ignored
	EXPECT_EQ(CellSerial(L"01:34:00"), CellSerial(L"01:34:00.00000000000154875"));
	EXPECT_DOUBLE_EQ(21600.5 / 86400, CellSerial(L"06:00:00.50000000099999"));
	EXPECT_DOUBLE_EQ(45306 + 21600.5 / 86400, CellSerial(L"2024-01-15T08:00:00.5000000000001+02:00"));
	for (const wchar_t* sText : {L"06:60:00.000", L"06:00:60.000", L"1950-99-01T06:00:00.500"})
		EXPECT_EQ(c_dText, CellSerial(sText)) << std::string(sText, sText + 12);
}

TEST(DateReader, DateCellsWithLongFractionsDoNotCrash)
{
	EXPECT_DOUBLE_EQ(21600.5 / 86400, CellSerial(L"06:00:00.50000000000000000001")); // 20 digits
	EXPECT_EQ(c_dText, CellSerial(L"01:34:00." + std::wstring(100000, L'1')));
	EXPECT_EQ(c_dText, CellSerial(L"2024-01-15T01:34:00." + std::wstring(100000, L'1') + L"Z"));
}

// The time format of the CSV import has no seconds, a number would hide the rest.
TEST(DateReader, CsvTimesWithAFractionStayText)
{
	for (_INT32 nLcid : {9, 1031, 1033})
		for (const wchar_t* sText : {L"06:00:00.123", L"1:30:15.250", L"13:26:04.186000"})
			EXPECT_EQ(c_dText, Serial(sText, nLcid)) << std::string(sText, sText + 11);
	EXPECT_EQ(45306.25, Serial(L"2024-01-15T06:00:00.500"));
}

// Day 0 stands for a time without a date. No other date before 1900 is read.
TEST(DateReader, ATimeOnDayZeroHasNoDate)
{
	DateReader oReader;
	double dResult = -1;
	bool bDate = true, bTime = false;
	ASSERT_TRUE(oReader.GetDigitalDate(L"1899-12-30T06:00:00", dResult, bDate, bTime));
	EXPECT_EQ(0.25, dResult);
	EXPECT_FALSE(bDate);
	EXPECT_TRUE(bTime);
	EXPECT_EQ(0, Serial(L"1899-12-30T00:00:00"));
	for (const wchar_t* sText : {L"1899-12-30", L"1899-12-29T06:00:00", L"1899-12-31T06:00:00", L"1898-12-30T06:00:00"})
		EXPECT_EQ(c_dText, Serial(sText)) << std::string(sText, sText + 10);
}

// The pivot cache reads the fields, not the serial number, and may hold years before 1900.
TEST(DateReader, ParseIsoDateFillsEveryField)
{
	DateReader oReader;
	tm oDate;
	oDate.tm_hour = oDate.tm_min = oDate.tm_sec = 77;
	ASSERT_TRUE(oReader.parseIsoDate(L"1899-12-30", oDate));
	EXPECT_EQ(-1, oDate.tm_year);
	EXPECT_EQ(11, oDate.tm_mon);
	EXPECT_EQ(30, oDate.tm_mday);
	EXPECT_EQ(0, oDate.tm_hour);
	EXPECT_EQ(0, oDate.tm_min);
	EXPECT_EQ(0, oDate.tm_sec);
	EXPECT_FALSE(oReader.parseIsoDate(L"1950-99-01", oDate));
}

TEST(DateReader, DatesInTheOrderOfTheLocale)
{
	EXPECT_EQ(1, Serial(L"1/1/1900", 1033));
	EXPECT_EQ(45306, Serial(L"1/15/2024", 1033));
	EXPECT_EQ(45306, Serial(L"15.01.2024", 1031));
	EXPECT_EQ(18264, Serial(L"01.01.1950", 1031));
}

// Without a time it is a date, also in 1900.
TEST(DateReader, ADateIn1900HasNoTime)
{
	DateReader oReader;
	double dResult = 0;
	bool bDate = false, bTime = false;
	ASSERT_TRUE(oReader.GetDigitalDate(L"1900-01-01", dResult, bDate, bTime));
	EXPECT_TRUE(bDate);
	EXPECT_FALSE(bTime);
}
