/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsb -> xlsx: BrtExternSheet of the workbook stream (a 4-byte count, then 12 bytes per XTI: book, first and last
// sheet). The count used to be trusted: a count larger than the XTIs in the record appended empty XTIs until it
// was reached, so a record of a few bytes with a count near 2^31 kept one conversion allocating until it ran out
// of memory. Only the XTIs the record holds are read now.

#include "common.h"

#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace
{
	const std::wstring kFmla =
		L"ExampleFiles" FILE_SEPARATOR_STR L"xlsb2xlsx" FILE_SEPARATOR_STR L"fmla.xlsb";

	const unsigned kBrtExternSheet = 362;

	// The two formulas of the fixture that go through an XTI ("Лист" is UTF-8 in the sheet XML).
	const std::string kSheet = "\xD0\x9B\xD0\xB8\xD1\x81\xD1\x82";
	const std::string kOneSheet = ">" + kSheet + "1!A1</f>";
	const std::string kTwoSheets = ">SUM(" + kSheet + "1:" + kSheet + "2!A1)</f>";

	std::string UInt(uint32_t value, size_t bytes)
	{
		std::string data;
		for (size_t i = 0; i < bytes; ++i)
			data += static_cast<char>((value >> (8 * i)) & 0xFF);
		return data;
	}

	// Record type (2 bytes here) and size, 7 bits per byte; the high bit says that another byte follows.
	std::string Record(unsigned type, const std::string& payload)
	{
		std::string data;
		data += static_cast<char>((type & 0x7F) | 0x80);
		data += static_cast<char>(type >> 7);
		size_t size = payload.size();
		do
		{
			unsigned char byte = size & 0x7F;
			size >>= 7;
			data += static_cast<char>(size ? (byte | 0x80) : byte);
		} while (size);
		return data + payload;
	}

	// Replaces the count of every BrtExternSheet record of the workbook stream by `count`, keeping `xtis` of its
	// XTIs (all of them if there are fewer); returns "" if there is no such record.
	std::string ReplaceCount(const std::string& bin, uint32_t count, size_t xtis)
	{
		std::string result;
		size_t pos = 0;
		int replaced = 0;
		while (pos < bin.size())
		{
			const size_t start = pos;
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
			const size_t payload = pos;
			pos += size;
			if (pos > bin.size())
				return "";
			if (type == kBrtExternSheet && size >= 4)
			{
				const std::string rgXTI = bin.substr(payload + 4, size - 4);
				result += Record(kBrtExternSheet, UInt(count, 4) + rgXTI.substr(0, 12 * xtis));
				++replaced;
			}
			else
				result += bin.substr(start, pos - start);
		}
		return replaced ? result : "";
	}

	std::string ReadAll(const std::wstring& path)
	{
		std::ifstream file(std::filesystem::path(path), std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
	}

	// Gives the BrtExternSheet of the fixture the count `count` and `xtis` of its four XTIs, converts the file to
	// xlsx and returns the three sheet parts one after the other.
	bool ConvertWithCount(uint32_t count, size_t xtis, std::string& sheets)
	{
		bool replaced = false;
		std::wstring edited;
		if (!TransformXlsxPart(kFmla, L"xl/workbook.bin",
							   [count, xtis, &replaced](const std::string& bin)
							   {
								   const std::string result = ReplaceCount(bin, count, xtis);
								   replaced = !result.empty();
								   return replaced ? result : bin;
							   },
							   edited))
			return false;
		if (!replaced)
		{
			ADD_FAILURE() << "no BrtExternSheet in xl/workbook.bin";
			return false;
		}

		const std::wstring work = GetWorkDir();
		const std::wstring xlsb = work + FILE_SEPARATOR_STR + L"source.xlsb";
		const std::wstring xlsx = work + FILE_SEPARATOR_STR + L"result.xlsx";
		std::filesystem::copy_file(std::filesystem::path(edited), std::filesystem::path(xlsb));
		std::string error;
		if (!ConvertTo(xlsb, xlsx, work, error))
		{
			ADD_FAILURE() << error;
			return false;
		}
		const std::wstring unpacked = work + FILE_SEPARATOR_STR + L"unpacked";
		if (!Unpack(xlsx, unpacked, error))
		{
			ADD_FAILURE() << error;
			return false;
		}
		sheets.clear();
		for (int i = 1; i <= 3; ++i)
		{
			const std::string sheet = ReadAll(unpacked + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"worksheets" +
											  FILE_SEPARATOR_STR L"sheet" + std::to_wstring(i) + L".xml");
			if (sheet.empty())
				ADD_FAILURE() << "no sheet" << i << ".xml";
			sheets += sheet;
		}
		return true;
	}
}

// Six XTIs announced, four present: the four are read and the formulas keep their sheets.
TEST(XlsbExternSheetCount, CountPastTheRecordEndReadsTheXtisThatAreThere)
{
	std::string sheets;
	ASSERT_TRUE(ConvertWithCount(6, 4, sheets));

	EXPECT_NE(std::string::npos, sheets.find(kOneSheet));
	EXPECT_NE(std::string::npos, sheets.find(kTwoSheets));
}

// A count of 0x7FFFFFFF with the four XTIs: they are read, and no loop runs until memory fails.
TEST(XlsbExternSheetCount, HugeCountReadsTheXtisThatAreThere)
{
	std::string sheets;
	ASSERT_TRUE(ConvertWithCount(0x7FFFFFFF, 4, sheets));

	EXPECT_NE(std::string::npos, sheets.find(kOneSheet));
	EXPECT_NE(std::string::npos, sheets.find(kTwoSheets));
}

// A record of only the count (0x7FFFFFFF, no XTI at all): the workbook still converts.
TEST(XlsbExternSheetCount, HugeCountWithoutXtisStillConverts)
{
	std::string sheets;
	EXPECT_TRUE(ConvertWithCount(0x7FFFFFFF, 0, sheets));
}
