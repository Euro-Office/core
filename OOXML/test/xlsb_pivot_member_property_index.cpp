/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> xlsb of a pivot cache whose shared items carry member property indexes (<x> inside <s>, <n>, <b>, <e>,
// <d> and <m>, as Excel writes them for OLAP caches). An <x/> without v means index 0 (the schema default); the
// xlsb writer read the missing value through a null pointer and the conversion stopped.
// xlsb -> xlsx: the xlsb reader trusted the count of member property indexes in a shared item record and read past
// the end of the record, which invented indexes or, for a large count, dropped the item.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <cstdint>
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

	// The file name of the only pivot cache definition (.xml in xlsx, .bin in xlsb) of a package, or "" (with a test
	// failure); the package is unpacked to `dir`. The number in the name is not fixed: x2t counts pivot caches per
	// process, so a second conversion in this test binary writes pivotCacheDefinition2.xml.
	std::string CacheDefinitionName(const std::wstring& package, const std::wstring& dir, const char* extension)
	{
		std::string error;
		if (!Unpack(package, dir, error))
		{
			ADD_FAILURE() << error;
			return std::string();
		}
		std::vector<std::string> found;
		std::error_code ec;
		for (const auto& entry : std::filesystem::directory_iterator(
				 std::filesystem::path(dir) / "xl" / "pivotCache", ec))
		{
			const std::string name = entry.path().filename().string();
			if (name.rfind("pivotCacheDefinition", 0) == 0 && entry.path().extension() == extension)
				found.push_back(name);
		}
		if (found.size() != 1)
		{
			ADD_FAILURE() << "expected one pivot cache definition, found " << found.size();
			return std::string();
		}
		return found.front();
	}

	// The only pivot cache definition of an xlsx package, or "" (with a test failure).
	std::string CacheDefinition(const std::wstring& xlsx)
	{
		const std::wstring dir = GetWorkDir();
		const std::string name = CacheDefinitionName(xlsx, dir, ".xml");
		if (name.empty())
			return std::string();
		return ReadAll((std::filesystem::path(dir) / "xl" / "pivotCache" / name).wstring());
	}

	// Sets the count of member property indexes of the first number item record (BrtPCDIANumber: 8-byte value,
	// 2-byte flags, an optional caption, 4-byte count, then the indexes) in a pivot cache definition stream. Returns
	// `bin` unchanged if there is no such record.
	std::string SetNumberItemIndexCount(const std::string& bin, uint32_t count)
	{
		const unsigned kBrtPCDIANumber = 28;
		size_t pos = 0;
		while (pos < bin.size())
		{
			// Record type and size, 7 bits per byte; the high bit says that another byte follows.
			unsigned type = static_cast<unsigned char>(bin[pos++]);
			if ((type & 0x80) && pos < bin.size())
				type = (type & 0x7F) | ((static_cast<unsigned char>(bin[pos++]) & 0x7F) << 7);
			size_t size = 0;
			for (int i = 0, shift = 0; i < 4 && pos < bin.size(); ++i, shift += 7)
			{
				const unsigned char byte = static_cast<unsigned char>(bin[pos++]);
				size |= static_cast<size_t>(byte & 0x7F) << shift;
				if (!(byte & 0x80))
					break;
			}
			if (pos + size > bin.size())
				break;
			if (type == kBrtPCDIANumber && size >= 14)
			{
				size_t at = pos + 10;
				// fCaption (flags bit 2): a caption (4-byte length, UTF-16 characters) comes before the count.
				if (static_cast<unsigned char>(bin[pos + 8]) & 0x04)
				{
					size_t length = 0;
					for (size_t i = 0; i < 4; ++i)
						length |= static_cast<size_t>(static_cast<unsigned char>(bin[at + i])) << (8 * i);
					at += 4 + 2 * length;
				}
				if (at + 4 > pos + size)
					return bin;
				std::string result = bin;
				for (size_t i = 0; i < 4; ++i)
					result[at + i] = static_cast<char>((count >> (8 * i)) & 0xFF);
				return result;
			}
			pos += size;
		}
		return bin;
	}

	// The fixture converted to xlsb, with the index count of its number item set to `count` (the record still holds
	// one index), converted back to xlsx; returns that package's pivot cache definition, or "" on a failure.
	std::string ReadWithNumberItemIndexCount(uint32_t count)
	{
		std::wstring source;
		if (!MakeSource(source))
			return std::string();
		const std::wstring dir = GetWorkDir();
		const std::wstring xlsb = dir + FILE_SEPARATOR_STR + L"source.xlsb";
		if (!Convert(source, xlsb, 0, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSB, "xlsx -> xlsb"))
			return std::string();

		const std::string name = CacheDefinitionName(xlsb, GetWorkDir(), ".bin");
		if (name.empty())
			return std::string();
		std::wstring edited;
		const std::wstring part =
			L"xl" FILE_SEPARATOR_STR L"pivotCache" FILE_SEPARATOR_STR + std::wstring(name.begin(), name.end());
		if (!TransformXlsxPart(xlsb, part,
							   [count](const std::string& bin) { return SetNumberItemIndexCount(bin, count); }, edited))
			return std::string();
		const std::wstring crafted = dir + FILE_SEPARATOR_STR + L"edited.xlsb";
		std::filesystem::copy_file(std::filesystem::path(edited), std::filesystem::path(crafted));

		const std::wstring xlsx = dir + FILE_SEPARATOR_STR + L"result.xlsx";
		if (!Convert(crafted, xlsx, 0, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSX, "xlsb -> xlsx"))
			return std::string();
		return CacheDefinition(xlsx);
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

// A count larger than the indexes in the record: only the index the record holds is read, nothing is invented.
TEST(XlsbPivotMemberPropertyIndex, ReadsOnlyTheIndexesTheRecordHolds)
{
	ExpectItemsKept(ReadWithNumberItemIndexCount(2));
}

// A huge count kept the reader going until an allocation failed, and the item was dropped from the cache.
TEST(XlsbPivotMemberPropertyIndex, KeepsTheItemWhenTheCountIsHuge)
{
	ExpectItemsKept(ReadWithNumberItemIndexCount(0xFFFFFFFF));
}
