/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// Date values of a pivot cache keep their year and month when the file is saved as xlsb. The xlsb writer stored
// the year minus 1900 and the month minus one in the date values of the cache records (<d v="..."/> in
// pivotCacheRecords), so 2024-03-15 came back as 124-02-15. Date shared items already had the right values; they
// are checked as well because they share the conversion.
#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"
#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace
{
	// Region has the shared items North and South; Amount has none, its records are <n v="10"/> to <n v="40"/>.
	const std::wstring kSource = L"ExampleFiles" FILE_SEPARATOR_STR L"pivot_show_data_as" FILE_SEPARATOR_STR
		L"runTotal.xlsx";
	const std::wstring kDefinition = L"xl/pivotCache/pivotCacheDefinition1.xml";
	const std::wstring kRecords = L"xl/pivotCache/pivotCacheRecords1.xml";

	// One x2t temp dir per step: x2t does not clean a temp dir it is given.
	bool Convert(const std::wstring& from, const std::wstring& to, int formatTo, const std::wstring& temp)
	{
		NSDirectory::CreateDirectory(temp);
		const int code = ConvertFile(CreateParamsFile(from, to, temp, 0, formatTo));
		if (code != 0 || !NSFile::CFileBinary::Exists(to))
		{
			ADD_FAILURE() << "x2t returned " << code << " converting " << U_TO_UTF8(from) << " to " << U_TO_UTF8(to);
			return false;
		}
		return true;
	}

	// Saves `source` as xlsb, converts that back to xlsx and returns every pivot cache part of the result whose
	// name starts with `prefix`. The part names are numbered per process, so all of them are read.
	std::string PartsAfterXlsb(const std::wstring& source, const std::string& prefix)
	{
		const std::wstring dir = GetWorkDir();
		const std::wstring xlsb = dir + FILE_SEPARATOR_STR + L"source.xlsb";
		const std::wstring result = dir + FILE_SEPARATOR_STR + L"result.xlsx";
		if (!Convert(source, xlsb, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSB, dir + FILE_SEPARATOR_STR + L"t1") ||
			!Convert(xlsb, result, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSX, dir + FILE_SEPARATOR_STR + L"t2"))
			return "";

		std::string error;
		const std::wstring unpacked = dir + FILE_SEPARATOR_STR + L"unpacked";
		if (!Unpack(result, unpacked, error))
		{
			ADD_FAILURE() << error;
			return "";
		}
		std::string parts;
		const std::filesystem::path caches(unpacked + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"pivotCache");
		for (const auto& entry : std::filesystem::directory_iterator(caches))
		{
			if (entry.path().filename().string().rfind(prefix, 0) != 0)
				continue;
			std::ifstream file(entry.path(), std::ios::binary);
			parts.append(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
		}
		return parts;
	}
}

TEST(XlsbPivotDateRecords, KeepsTheDatesOfTheRecords)
{
	std::wstring withDates;
	ASSERT_TRUE(EditXlsxPart(kSource, kDefinition, "<sharedItems containsSemiMixedTypes=\"0\" containsString=\"0\" "
							 "containsNumber=\"1\" containsInteger=\"1\" minValue=\"10\" maxValue=\"40\"/>",
							 "<sharedItems containsSemiMixedTypes=\"0\" containsNonDate=\"0\" containsDate=\"1\" "
							 "containsString=\"0\" minDate=\"2021-01-11T11:31:41\" maxDate=\"2024-04-14T14:34:44\"/>",
							 withDates));
	// 2021-01-11T11:31:41, 2022-02-12T12:32:42, 2023-03-13T13:33:43 and 2024-04-14T14:34:44.
	std::wstring source;
	ASSERT_TRUE(EditXlsxPart(withDates, kRecords, "<n v=\"([1-4])0\"/>", "<d v=\"202$1-0$1-1$1T1$1:3$1:4$1\"/>",
							 source));

	const std::string records = PartsAfterXlsb(source, "pivotCacheRecords");
	ASSERT_FALSE(records.empty()) << "the cache records are missing";

	EXPECT_NE(records.find("<d v=\"2021-01-11T11:31:41\"/>"), std::string::npos) << records;
	EXPECT_NE(records.find("<d v=\"2022-02-12T12:32:42\"/>"), std::string::npos) << records;
	EXPECT_NE(records.find("<d v=\"2023-03-13T13:33:43\"/>"), std::string::npos) << records;
	EXPECT_NE(records.find("<d v=\"2024-04-14T14:34:44\"/>"), std::string::npos) << records;
}

// Shared items and the date range of their field go through the same conversion and must not move either.
TEST(XlsbPivotDateRecords, KeepsTheDatesOfSharedItems)
{
	std::wstring source;
	ASSERT_TRUE(EditXlsxPart(kSource, kDefinition, "<sharedItems containsSemiMixedTypes=\"0\" containsString=\"1\" "
							 "count=\"2\"><s v=\"North\"/><s v=\"South\"/></sharedItems>",
							 "<sharedItems containsSemiMixedTypes=\"0\" containsNonDate=\"0\" containsDate=\"1\" "
							 "containsString=\"0\" minDate=\"2023-12-31T00:00:00\" maxDate=\"2024-02-29T00:00:00\" "
							 "count=\"2\"><d v=\"2023-12-31T00:00:00\"/><d v=\"2024-02-29T06:30:15\"/></sharedItems>",
							 source));

	const std::string definition = PartsAfterXlsb(source, "pivotCacheDefinition");
	ASSERT_FALSE(definition.empty()) << "the cache definition is missing";

	EXPECT_NE(definition.find("<d v=\"2023-12-31T00:00:00\"/>"), std::string::npos) << definition;
	EXPECT_NE(definition.find("<d v=\"2024-02-29T06:30:15\"/>"), std::string::npos) << definition;
	EXPECT_NE(definition.find("minDate=\"2023-12-31T00:00:00\""), std::string::npos) << definition;
	EXPECT_NE(definition.find("maxDate=\"2024-02-29T00:00:00\""), std::string::npos) << definition;
}

// The range of a number field is written only when the writer marks it valid; the flag was left unset, so the
// minValue / maxValue (and the minDate / maxDate above) depended on whatever the memory held.
TEST(XlsbPivotDateRecords, KeepsTheRangeOfNumberItems)
{
	std::wstring source;
	ASSERT_TRUE(EditXlsxPart(kSource, kDefinition, "<sharedItems containsSemiMixedTypes=\"0\" containsString=\"1\" "
							 "count=\"2\"><s v=\"North\"/><s v=\"South\"/></sharedItems>",
							 "<sharedItems containsSemiMixedTypes=\"0\" containsString=\"0\" containsNumber=\"1\" "
							 "containsInteger=\"1\" minValue=\"7\" maxValue=\"9\" count=\"2\"><n v=\"7\"/><n v=\"9\"/>"
							 "</sharedItems>",
							 source));

	const std::string definition = PartsAfterXlsb(source, "pivotCacheDefinition");
	ASSERT_FALSE(definition.empty()) << "the cache definition is missing";

	EXPECT_NE(definition.find("<n v=\"7\"/>"), std::string::npos) << definition;
	EXPECT_NE(definition.find("<n v=\"9\"/>"), std::string::npos) << definition;
	EXPECT_NE(definition.find("minValue=\"7\""), std::string::npos) << definition;
	EXPECT_NE(definition.find("maxValue=\"9\""), std::string::npos) << definition;
}

// A date that cannot be read (text, not-a-date-time, +/-infinity) must not stop the save: the minDate / maxDate
// of the field are written as serial 0, a shared item and a record value as 1900-01-00, the day-0 date [MS-XLSB]
// allows; the readable dates stay. Opened again, both are valid xsd:dateTime values, not year 1.
TEST(XlsbPivotDateRecords, SavesUnreadableDatesOfTheField)
{
	std::wstring source;
	ASSERT_TRUE(EditXlsxPart(kSource, kDefinition, "<sharedItems containsSemiMixedTypes=\"0\" containsString=\"1\" "
							 "count=\"2\"><s v=\"North\"/><s v=\"South\"/></sharedItems>",
							 "<sharedItems containsSemiMixedTypes=\"0\" containsNonDate=\"0\" containsDate=\"1\" "
							 "containsString=\"0\" minDate=\"no date\" maxDate=\"+infinity\" "
							 "count=\"2\"><d v=\"2023-12-31T00:00:00\"/><d v=\"-infinity\"/></sharedItems>",
							 source));

	std::string definition;
	EXPECT_NO_THROW(definition = PartsAfterXlsb(source, "pivotCacheDefinition"));
	ASSERT_FALSE(definition.empty()) << "the cache definition is missing";

	EXPECT_NE(definition.find("<d v=\"2023-12-31T00:00:00\"/>"), std::string::npos) << definition;
	EXPECT_NE(definition.find("<d v=\"1900-01-01T00:00:00\"/>"), std::string::npos) << definition;
	EXPECT_NE(definition.find("minDate=\"1899-12-30T00:00:00\""), std::string::npos) << definition;
	EXPECT_NE(definition.find("maxDate=\"1899-12-30T00:00:00\""), std::string::npos) << definition;
	EXPECT_EQ(definition.find("v=\"1-01-01T"), std::string::npos) << definition;
}

TEST(XlsbPivotDateRecords, SavesUnreadableDatesOfTheRecords)
{
	std::wstring withDates;
	ASSERT_TRUE(EditXlsxPart(kSource, kDefinition, "<sharedItems containsSemiMixedTypes=\"0\" containsString=\"0\" "
							 "containsNumber=\"1\" containsInteger=\"1\" minValue=\"10\" maxValue=\"40\"/>",
							 "<sharedItems containsSemiMixedTypes=\"0\" containsNonDate=\"0\" containsDate=\"1\" "
							 "containsString=\"0\" minDate=\"2022-02-12T12:32:42\" maxDate=\"2024-04-14T14:34:44\"/>",
							 withDates));
	// The record of 10 holds not-a-date-time, the others 2022-02-12T12:32:42 .. 2024-04-14T14:34:44.
	std::wstring withNumbers;
	ASSERT_TRUE(EditXlsxPart(withDates, kRecords, "<n v=\"10\"/>", "<d v=\"not-a-date-time\"/>", withNumbers));
	std::wstring source;
	ASSERT_TRUE(EditXlsxPart(withNumbers, kRecords, "<n v=\"([2-4])0\"/>", "<d v=\"202$1-0$1-1$1T1$1:3$1:4$1\"/>",
							 source));

	std::string records;
	EXPECT_NO_THROW(records = PartsAfterXlsb(source, "pivotCacheRecords"));
	ASSERT_FALSE(records.empty()) << "the cache records are missing";

	EXPECT_NE(records.find("<d v=\"2022-02-12T12:32:42\"/>"), std::string::npos) << records;
	EXPECT_NE(records.find("<d v=\"2024-04-14T14:34:44\"/>"), std::string::npos) << records;
	EXPECT_NE(records.find("<d v=\"1900-01-01T00:00:00\"/>"), std::string::npos) << records;
	EXPECT_EQ(records.find("<d v=\"1-01-01T"), std::string::npos) << records;
}

// A date item without a value (<d/>) is saved as 1900-01-00 as well, not as year 0, month 0, day 0.
TEST(XlsbPivotDateRecords, SavesSharedDatesWithoutValue)
{
	std::wstring source;
	ASSERT_TRUE(EditXlsxPart(kSource, kDefinition, "<sharedItems containsSemiMixedTypes=\"0\" containsString=\"1\" "
							 "count=\"2\"><s v=\"North\"/><s v=\"South\"/></sharedItems>",
							 "<sharedItems containsSemiMixedTypes=\"0\" containsNonDate=\"0\" containsDate=\"1\" "
							 "containsString=\"0\" minDate=\"2023-12-31T00:00:00\" maxDate=\"2023-12-31T00:00:00\" "
							 "count=\"2\"><d v=\"2023-12-31T00:00:00\"/><d/></sharedItems>",
							 source));

	std::string definition;
	EXPECT_NO_THROW(definition = PartsAfterXlsb(source, "pivotCacheDefinition"));
	ASSERT_FALSE(definition.empty()) << "the cache definition is missing";

	EXPECT_NE(definition.find("<d v=\"2023-12-31T00:00:00\"/>"), std::string::npos) << definition;
	EXPECT_NE(definition.find("<d v=\"1900-01-01T00:00:00\"/>"), std::string::npos) << definition;
	EXPECT_EQ(definition.find("v=\"1-01-01T"), std::string::npos) << definition;
}

TEST(XlsbPivotDateRecords, SavesRecordDatesWithoutValue)
{
	std::wstring withDates;
	ASSERT_TRUE(EditXlsxPart(kSource, kDefinition, "<sharedItems containsSemiMixedTypes=\"0\" containsString=\"0\" "
							 "containsNumber=\"1\" containsInteger=\"1\" minValue=\"10\" maxValue=\"40\"/>",
							 "<sharedItems containsSemiMixedTypes=\"0\" containsNonDate=\"0\" containsDate=\"1\" "
							 "containsString=\"0\" minDate=\"2022-02-12T12:32:42\" maxDate=\"2024-04-14T14:34:44\"/>",
							 withDates));
	// The record of 10 holds a date without a value, the others 2022-02-12T12:32:42 .. 2024-04-14T14:34:44.
	std::wstring withNumbers;
	ASSERT_TRUE(EditXlsxPart(withDates, kRecords, "<n v=\"10\"/>", "<d/>", withNumbers));
	std::wstring source;
	ASSERT_TRUE(EditXlsxPart(withNumbers, kRecords, "<n v=\"([2-4])0\"/>", "<d v=\"202$1-0$1-1$1T1$1:3$1:4$1\"/>",
							 source));

	std::string records;
	EXPECT_NO_THROW(records = PartsAfterXlsb(source, "pivotCacheRecords"));
	ASSERT_FALSE(records.empty()) << "the cache records are missing";

	EXPECT_NE(records.find("<d v=\"2022-02-12T12:32:42\"/>"), std::string::npos) << records;
	EXPECT_NE(records.find("<d v=\"2024-04-14T14:34:44\"/>"), std::string::npos) << records;
	EXPECT_NE(records.find("<d v=\"1900-01-01T00:00:00\"/>"), std::string::npos) << records;
	EXPECT_EQ(records.find("<d v=\"1-01-01T"), std::string::npos) << records;
}

// A valid date whose time of day moves it past 9999-12-31 (24:00:00 is valid ISO 8601) cannot be written either.
TEST(XlsbPivotDateRecords, SavesDatesBeyondTheCalendar)
{
	std::wstring withDates;
	ASSERT_TRUE(EditXlsxPart(kSource, kDefinition, "<sharedItems containsSemiMixedTypes=\"0\" containsString=\"0\" "
							 "containsNumber=\"1\" containsInteger=\"1\" minValue=\"10\" maxValue=\"40\"/>",
							 "<sharedItems containsSemiMixedTypes=\"0\" containsNonDate=\"0\" containsDate=\"1\" "
							 "containsString=\"0\" minDate=\"2022-02-12T12:32:42\" maxDate=\"9999-12-31T24:00:00\"/>",
							 withDates));
	// The record of 10 holds 9999-12-31T24:00:00, the others 2022-02-12T12:32:42 .. 2024-04-14T14:34:44.
	std::wstring withNumbers;
	ASSERT_TRUE(EditXlsxPart(withDates, kRecords, "<n v=\"10\"/>", "<d v=\"9999-12-31T24:00:00\"/>", withNumbers));
	std::wstring source;
	ASSERT_TRUE(EditXlsxPart(withNumbers, kRecords, "<n v=\"([2-4])0\"/>", "<d v=\"202$1-0$1-1$1T1$1:3$1:4$1\"/>",
							 source));

	std::string records;
	EXPECT_NO_THROW(records = PartsAfterXlsb(source, "pivotCacheRecords"));
	ASSERT_FALSE(records.empty()) << "the cache records are missing";

	EXPECT_NE(records.find("<d v=\"2022-02-12T12:32:42\"/>"), std::string::npos) << records;
	EXPECT_NE(records.find("<d v=\"2024-04-14T14:34:44\"/>"), std::string::npos) << records;
}
