/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> xlsb of a pivot cache whose shared items carry member property indexes (<x> inside <s>, <n>, <b>, <e>,
// <d> and <m>, as Excel writes them for OLAP caches). An <x/> without v means index 0 (the schema default); the
// xlsb writer read the missing value through a null pointer and the conversion stopped.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>
#include <system_error>
#include <vector>

namespace
{
	const std::wstring kSimple2 = L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2xlsb" FILE_SEPARATOR_STR L"simple2.xlsx";

	// One shared item of each kind, each with one member property index that has no value.
	const std::string kItems =
		"<sharedItems containsMixedTypes=\"1\" count=\"6\">"
		"<s v=\"a\" cp=\"1\"><x/></s><n v=\"8\" cp=\"1\"><x/></n><b v=\"1\" cp=\"1\"><x/></b>"
		"<e v=\"#N/A\" cp=\"1\"><x/></e><d v=\"2026-01-02T00:00:00\" cp=\"1\"><x/></d><m cp=\"1\"><x/></m>"
		"</sharedItems>";

	std::string ReadAll(const std::wstring& path)
	{
		std::ifstream file(std::filesystem::path(path), std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
	}

	size_t Count(const std::string& text, const std::string& what)
	{
		size_t count = 0;
		for (size_t pos = text.find(what); pos != std::string::npos; pos = text.find(what, pos + what.size()))
			++count;
		return count;
	}

	// The fixture with the first cache field's shared items replaced by kItems.
	bool MakeSource(std::wstring& source)
	{
		return TransformXlsxPart(kSimple2, L"xl/pivotCache/pivotCacheDefinition1.xml",
								 [](const std::string& xml)
								 {
									 return std::regex_replace(xml, std::regex("<sharedItems [^>]*/>"), kItems,
															   std::regex_constants::format_first_only);
								 },
								 source);
	}

	// One x2t call in its own temp folder; adds a test failure when it does not produce `to`.
	bool Convert(const std::wstring& from, const std::wstring& to, int formatFrom, int formatTo, const char* step)
	{
		const std::wstring temp = GetWorkDir();
		const int code = ConvertFile(CreateParamsFile(from, to, temp, formatFrom, formatTo));
		if (code != 0 || !NSFile::CFileBinary::Exists(to))
		{
			ADD_FAILURE() << step << ": x2t returned " << code;
			return false;
		}
		return true;
	}

	// The only pivot cache definition of an xlsx package, or "" (with a test failure). Its number is not fixed: x2t
	// counts pivot caches per process, so a second conversion in this test binary writes pivotCacheDefinition2.xml.
	std::string CacheDefinition(const std::wstring& xlsx)
	{
		std::string error;
		const std::wstring dir = GetWorkDir();
		if (!Unpack(xlsx, dir, error))
		{
			ADD_FAILURE() << error;
			return std::string();
		}
		std::vector<std::filesystem::path> found;
		std::error_code ec;
		for (const auto& entry : std::filesystem::directory_iterator(
				 std::filesystem::path(dir) / "xl" / "pivotCache", ec))
		{
			const std::string name = entry.path().filename().string();
			if (name.rfind("pivotCacheDefinition", 0) == 0 && entry.path().extension() == ".xml")
				found.push_back(entry.path());
		}
		if (found.size() != 1)
		{
			ADD_FAILURE() << "expected one pivot cache definition, found " << found.size();
			return std::string();
		}
		return ReadAll(found.front().wstring());
	}

	void ExpectItemsKept(const std::string& definition)
	{
		EXPECT_EQ(1u, Count(definition, "<s v=\"a\" cp=\"1\""));
		EXPECT_EQ(1u, Count(definition, "<n v=\"8\" cp=\"1\""));
		EXPECT_EQ(1u, Count(definition, "<b v=\"1\" cp=\"1\""));
		EXPECT_EQ(1u, Count(definition, "<e v=\"#N/A\" cp=\"1\""));
		EXPECT_EQ(1u, Count(definition, "<d v=\"2026-01-02T00:00:00\" cp=\"1\""));
		EXPECT_EQ(1u, Count(definition, "<m cp=\"1\""));
		EXPECT_EQ(6u, Count(definition, "<x v=\"0\"/>"));
	}
}

TEST(XlsbPivotMemberPropertyIndex, SavesItemsWhoseIndexHasNoValue)
{
	std::wstring source;
	ASSERT_TRUE(MakeSource(source));

	const std::wstring dir = GetWorkDir();
	const std::wstring xlsb = dir + FILE_SEPARATOR_STR + L"result.xlsb";
	const std::wstring xlsx = dir + FILE_SEPARATOR_STR + L"result.xlsx";
	ASSERT_TRUE(Convert(source, xlsb, 0, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSB, "xlsx -> xlsb"));
	ASSERT_TRUE(Convert(xlsb, xlsx, 0, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSX, "xlsb -> xlsx"));

	ExpectItemsKept(CacheDefinition(xlsx));
}

// The editor keeps the pivot parts as they are and writes them when the document is saved as xlsb.
TEST(XlsbPivotMemberPropertyIndex, EditorSavesItemsWhoseIndexHasNoValueAsXlsb)
{
	std::wstring source;
	ASSERT_TRUE(MakeSource(source));

	const std::wstring dir = GetWorkDir();
	const std::wstring bin = dir + FILE_SEPARATOR_STR + L"Editor.bin";
	const std::wstring xlsb = dir + FILE_SEPARATOR_STR + L"result.xlsb";
	const std::wstring xlsx = dir + FILE_SEPARATOR_STR + L"result.xlsx";
	ASSERT_TRUE(Convert(source, bin, 0, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET, "xlsx -> Editor.bin"));
	ASSERT_TRUE(Convert(bin, xlsb, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSB,
						"Editor.bin -> xlsb"));
	ASSERT_TRUE(Convert(xlsb, xlsx, 0, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSX, "xlsb -> xlsx"));

	ExpectItemsKept(CacheDefinition(xlsx));
}
