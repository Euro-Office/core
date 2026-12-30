/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsb -> xlsx: the range list of BrtSel (UncheckedSqRfX: a 4-byte count, then 16 bytes per range). A count larger
// than the ranges in the record used to be read anyway: the missing ranges repeated the last one, and a negative
// count ran until an allocation failed (seconds and gigabytes for one record), which dropped the selection.
// Only the ranges the record holds are read now.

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

	// The fixture's xl/worksheets/sheet1.bin is the third sheet of the workbook.
	const std::wstring kSheetXml =
		L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR L"sheet3.xml";

	const unsigned kBrtSel = 152;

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

	// BrtSel for the top left pane, active cell B2, with the range count `count` and the single range B2:C3.
	std::string Selection(uint32_t count)
	{
		return UInt(3, 4) + UInt(1, 4) + UInt(1, 4) + UInt(0, 4) + UInt(count, 4) +
			   UInt(1, 4) + UInt(2, 4) + UInt(1, 4) + UInt(2, 4);
	}

	// Replaces every BrtSel record of a sheet stream by `record`; returns "" if there is none.
	std::string ReplaceSelections(const std::string& bin, const std::string& record)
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
			pos += size;
			if (pos > bin.size())
				return "";
			if (type == kBrtSel)
			{
				result += record;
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

	// The start tag of the first `element` in `xml`, or "".
	std::string StartTag(const std::string& xml, const std::string& element)
	{
		const size_t begin = xml.find("<" + element + " ");
		if (begin == std::string::npos)
			return "";
		const size_t end = xml.find('>', begin);
		return end == std::string::npos ? "" : xml.substr(begin, end + 1 - begin);
	}

	// Gives every BrtSel of the fixture's sheet1.bin the range count `count`, converts the file to xlsx and returns
	// the start tag of <selection> of that sheet.
	bool ConvertWithCount(uint32_t count, std::string& selection)
	{
		const std::string record = Record(kBrtSel, Selection(count));
		bool replaced = false;
		std::wstring edited;
		if (!TransformXlsxPart(kFmla, L"xl/worksheets/sheet1.bin",
							   [&record, &replaced](const std::string& bin)
							   {
								   const std::string result = ReplaceSelections(bin, record);
								   replaced = !result.empty();
								   return replaced ? result : bin;
							   },
							   edited))
			return false;
		if (!replaced)
		{
			ADD_FAILURE() << "no BrtSel in xl/worksheets/sheet1.bin";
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
		selection = StartTag(ReadAll(unpacked + FILE_SEPARATOR_STR + kSheetXml), "selection");
		if (selection.empty())
			ADD_FAILURE() << "no <selection> in the sheet";
		return !selection.empty();
	}
}

TEST(XlsbRangeListCount, ReadsTheRangesOfTheRecord)
{
	std::string selection;
	ASSERT_TRUE(ConvertWithCount(1, selection));

	EXPECT_EQ("B2", XmlAttribute(selection, "activeCell"));
	EXPECT_EQ("B2:C3", XmlAttribute(selection, "sqref"));
}

// Three ranges announced, one present: the missing two are not made up.
TEST(XlsbRangeListCount, CountPastTheRecordEndReadsTheRangesThatAreThere)
{
	std::string selection;
	ASSERT_TRUE(ConvertWithCount(3, selection));

	EXPECT_EQ("B2", XmlAttribute(selection, "activeCell"));
	EXPECT_EQ("B2:C3", XmlAttribute(selection, "sqref"));
}

// A negative count (0xFFFFFFFF): the one range is read, and no loop runs until memory fails.
TEST(XlsbRangeListCount, NegativeCountReadsTheRangesThatAreThere)
{
	std::string selection;
	ASSERT_TRUE(ConvertWithCount(0xFFFFFFFF, selection));

	EXPECT_EQ("B2", XmlAttribute(selection, "activeCell"));
	EXPECT_EQ("B2:C3", XmlAttribute(selection, "sqref"));
}
