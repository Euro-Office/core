/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsb -> JSON, the data source format of mail merge. x2t first converts an XLSB file to an XLSX folder and reads
// that as plain XLSX, but the JSON export still took the input for XLSB and ran the XLSB preparation on an object
// that is not an XLSB reader. It stopped at a null pointer, so no XLSB file could be used for mail merge.
//
// The xlsb -> JSON leg runs in a death-test child with a time limit, so that a conversion that stops fails this
// test instead of the whole suite. Its result must equal the JSON of the XLSX file the XLSB file was made from.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <string>

#ifndef _WIN32
#include <unistd.h>
#endif

namespace
{
	// One sheet: C4 is the number 1, D4 the shared string "qwerty".
	const std::wstring kSimple =
		L"ExampleFiles" FILE_SEPARATOR_STR L"xlsb2xlsx" FILE_SEPARATOR_STR L"simple1.xlsx";

	// `from` converted to JSON in `dir` (one work directory per conversion: x2t unpacks into a fixed folder below it).
	bool ToJson(const std::wstring& from, const std::wstring& dir, std::string& error)
	{
		const std::wstring json = dir + FILE_SEPARATOR_STR + L"result.json";
		const int code = ConvertFile(CreateParamsFile(from, json, dir, 0, AVS_OFFICESTUDIO_FILE_OTHER_JSON));
		if (code != 0 || !NSFile::CFileBinary::Exists(json))
		{
			error = "x2t returned " + std::to_string(code) + " converting " + U_TO_UTF8(from) + " to JSON";
			return false;
		}
		return true;
	}

	// The JSON written by ToJson into `dir`, without its byte order mark.
	std::string ReadJson(const std::wstring& dir)
	{
		std::string json = ReadFileBytes(dir + FILE_SEPARATOR_STR + L"result.json");
		if (json.compare(0, 3, "\xEF\xBB\xBF") == 0)
			json.erase(0, 3);
		return json;
	}
}

TEST(XlsbMailMergeJson, GivesTheRowsOfTheXlsxFile)
{
#if GTEST_HAS_DEATH_TEST && !defined(_WIN32)
	std::string error;
	const std::wstring fromXlsxDir = GetWorkDir();
	ASSERT_TRUE(ToJson(kSimple, fromXlsxDir, error)) << error;
	const std::string fromXlsx = ReadJson(fromXlsxDir);
	EXPECT_EQ("[[\"\",\"\",\"1\",\"qwerty\"]]", fromXlsx);

	const std::wstring toXlsbDir = GetWorkDir();
	const std::wstring xlsb = toXlsbDir + FILE_SEPARATOR_STR + L"source.xlsb";
	ASSERT_TRUE(ConvertTo(kSimple, xlsb, toXlsbDir, error)) << error;

	const std::wstring fromXlsbDir = GetWorkDir();
	ASSERT_EXIT(
		{
			alarm(30);
			std::string childError;
			_exit(ToJson(xlsb, fromXlsbDir, childError) ? 0 : 1);
		},
		::testing::ExitedWithCode(0), "");

	EXPECT_EQ(fromXlsx, ReadJson(fromXlsbDir));
#else
	GTEST_SKIP() << "needs death tests";
#endif
}
