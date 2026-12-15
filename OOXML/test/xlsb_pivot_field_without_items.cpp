/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// A pivot cache field without items (Excel writes numeric data fields this way) keeps the description of its values,
// <sharedItems containsNumber="1" .../>, when the file is saved as xlsb. The xlsb writer used to skip the whole
// element when it had no items, so the field came back without any type information.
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
	// Region has shared items; Amount has none: <sharedItems containsSemiMixedTypes="0" containsString="0"
	// containsNumber="1" containsInteger="1" minValue="10" maxValue="40"/>.
	const std::wstring kSource = L"ExampleFiles" FILE_SEPARATOR_STR L"pivot_show_data_as" FILE_SEPARATOR_STR
		L"runTotal.xlsx";
	const std::wstring kDefinition = L"xl/pivotCache/pivotCacheDefinition1.xml";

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

	// Saves `source` as xlsb, converts that back to xlsx and returns the pivot cache definition of the result.
	// The part names are numbered per process, so every pivotCacheDefinition part is read.
	std::string DefinitionAfterXlsb(const std::wstring& source)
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
		std::string definition;
		const std::filesystem::path caches(unpacked + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"pivotCache");
		for (const auto& entry : std::filesystem::directory_iterator(caches))
		{
			if (entry.path().filename().string().rfind("pivotCacheDefinition", 0) != 0)
				continue;
			std::ifstream file(entry.path(), std::ios::binary);
			definition.append(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
		}
		return definition;
	}

	// The <cacheField> element named `name`, children included, or "" if there is none.
	std::string CacheField(const std::string& definition, const std::string& name)
	{
		const size_t start = definition.find("<cacheField name=\"" + name + "\"");
		if (start == std::string::npos)
			return "";
		const size_t tagEnd = definition.find('>', start);
		if (tagEnd == std::string::npos)
			return "";
		if (definition[tagEnd - 1] == '/')
			return definition.substr(start, tagEnd + 1 - start);
		const size_t end = definition.find("</cacheField>", tagEnd);
		return end == std::string::npos ? "" : definition.substr(start, end - start);
	}
}

TEST(XlsbPivotFieldWithoutItems, KeepsTheValueTypesOfANumericField)
{
	const std::string amount = CacheField(DefinitionAfterXlsb(kSource), "Amount");
	ASSERT_FALSE(amount.empty()) << "the Amount field is missing";

	EXPECT_NE(amount.find("<sharedItems"), std::string::npos) << amount;
	EXPECT_NE(amount.find("containsSemiMixedTypes=\"0\""), std::string::npos) << amount;
	EXPECT_NE(amount.find("containsString=\"0\""), std::string::npos) << amount;
	EXPECT_NE(amount.find("containsNumber=\"1\""), std::string::npos) << amount;
	EXPECT_NE(amount.find("containsInteger=\"1\""), std::string::npos) << amount;
}

// The same field holding dates: it must stay a pure date field.
TEST(XlsbPivotFieldWithoutItems, KeepsADateFieldADateField)
{
	std::wstring withDates;
	ASSERT_TRUE(EditXlsxPart(kSource, kDefinition, "<sharedItems containsSemiMixedTypes=\"0\" containsString=\"0\" "
							 "containsNumber=\"1\" containsInteger=\"1\" minValue=\"10\" maxValue=\"40\"/>",
							 "<sharedItems containsSemiMixedTypes=\"0\" containsNonDate=\"0\" containsDate=\"1\" "
							 "containsString=\"0\" minDate=\"2024-01-01T00:00:00\" maxDate=\"2024-04-01T00:00:00\"/>",
							 withDates));
	std::wstring source;
	ASSERT_TRUE(EditXlsxPart(withDates, L"xl/pivotCache/pivotCacheRecords1.xml", "<n v=\"([1-4])0\"/>",
							 "<d v=\"2024-0$1-01T00:00:00\"/>", source));

	const std::string amount = CacheField(DefinitionAfterXlsb(source), "Amount");
	ASSERT_FALSE(amount.empty()) << "the Amount field is missing";

	EXPECT_NE(amount.find("<sharedItems"), std::string::npos) << amount;
	EXPECT_NE(amount.find("containsDate=\"1\""), std::string::npos) << amount;
	EXPECT_NE(amount.find("containsNonDate=\"0\""), std::string::npos) << amount;
	EXPECT_NE(amount.find("containsString=\"0\""), std::string::npos) << amount;
}

// <sharedItems/> without attributes: the schema defaults (text values) apply.
TEST(XlsbPivotFieldWithoutItems, KeepsTheDefaultsOfAnEmptyElement)
{
	std::wstring source;
	ASSERT_TRUE(EditXlsxPart(kSource, kDefinition, "<sharedItems containsSemiMixedTypes=\"0\" containsString=\"0\" "
							 "containsNumber=\"1\" containsInteger=\"1\" minValue=\"10\" maxValue=\"40\"/>",
							 "<sharedItems/>", source));

	const std::string amount = CacheField(DefinitionAfterXlsb(source), "Amount");
	ASSERT_FALSE(amount.empty()) << "the Amount field is missing";

	EXPECT_NE(amount.find("<sharedItems"), std::string::npos) << amount;
	EXPECT_EQ(amount.find("containsSemiMixedTypes=\"0\""), std::string::npos) << amount;
	EXPECT_EQ(amount.find("containsString=\"0\""), std::string::npos) << amount;
	EXPECT_EQ(amount.find("containsNonDate=\"0\""), std::string::npos) << amount;
	EXPECT_EQ(amount.find("containsNumber=\"1\""), std::string::npos) << amount;
}
