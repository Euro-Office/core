/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> xlsb -> xlsx: the default row height of a sheet (sheetFormatPr). In xlsb it is stored in twips, with a flag
// for a height set by hand (customHeight). The writer never set the flag, and the reader used the stored height only
// when the flag was set, and then without converting it from twips, so every default row height came back as 14.4.
// The tests below cover the other fields of the same record (outline levels, column widths).

#include "common.h"

#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace
{
	const std::wstring kSimple =
		L"ExampleFiles" FILE_SEPARATOR_STR L"xlsb2xlsx" FILE_SEPARATOR_STR L"simple1.xlsx";
	const std::wstring kSheetXml = L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR L"sheet1.xml";

	std::string ReadAll(const std::wstring& path)
	{
		std::ifstream file(std::filesystem::path(path), std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
	}

	// `xlsb` converted to xlsx; returns the sheetFormatPr element of its first sheet.
	bool ToXlsx(const std::wstring& xlsb, std::string& result)
	{
		// One work directory per conversion: x2t unpacks into a fixed folder below it.
		const std::wstring toXlsxDir = GetWorkDir();
		const std::wstring xlsx = toXlsxDir + FILE_SEPARATOR_STR + L"result.xlsx";
		std::string error;
		if (!ConvertTo(xlsb, xlsx, toXlsxDir, error))
		{
			ADD_FAILURE() << error;
			return false;
		}
		const std::wstring unpacked = toXlsxDir + FILE_SEPARATOR_STR + L"unpacked";
		if (!Unpack(xlsx, unpacked, error))
		{
			ADD_FAILURE() << error;
			return false;
		}
		const std::string sheet = ReadAll(unpacked + FILE_SEPARATOR_STR + kSheetXml);
		const size_t begin = sheet.find("<sheetFormatPr");
		if (begin == std::string::npos)
			return false;
		result = sheet.substr(begin, sheet.find('>', begin) + 1 - begin);
		return true;
	}

	// The fixture with its sheetFormatPr replaced by `sheetFormatPr`, converted to xlsb and back; returns the
	// sheetFormatPr element of the result.
	bool RoundTrip(const std::string& sheetFormatPr, std::string& result)
	{
		std::wstring edited;
		if (!EditXlsxPart(kSimple, kSheetXml, "<sheetFormatPr[^>]*/>", sheetFormatPr, edited))
			return false;

		const std::wstring toXlsbDir = GetWorkDir();
		const std::wstring xlsb = toXlsbDir + FILE_SEPARATOR_STR + L"source.xlsb";
		std::string error;
		if (!ConvertTo(edited, xlsb, toXlsbDir, error))
		{
			ADD_FAILURE() << error;
			return false;
		}
		return ToXlsx(xlsb, result);
	}
}

TEST(XlsbDefaultRowHeight, KeepsAnAutomaticHeight)
{
	std::string result;
	ASSERT_TRUE(RoundTrip("<sheetFormatPr defaultColWidth=\"8\" defaultRowHeight=\"12.75\"/>", result));

	EXPECT_EQ("12.75", XmlAttribute(result, "defaultRowHeight")) << result;
	EXPECT_EQ("", XmlAttribute(result, "customHeight")) << result;
}

TEST(XlsbDefaultRowHeight, KeepsAHeightSetByHand)
{
	std::string result;
	ASSERT_TRUE(RoundTrip("<sheetFormatPr defaultColWidth=\"8\" defaultRowHeight=\"13.5\" customHeight=\"1\"/>", result));

	EXPECT_EQ("13.5", XmlAttribute(result, "defaultRowHeight")) << result;
	EXPECT_EQ("1", XmlAttribute(result, "customHeight")) << result;
}

// The same record carries the highest outline levels of rows and columns; the writer stored them in the wrong order,
// so a sheet with grouped rows came back with grouped columns.
TEST(XlsbDefaultRowHeight, KeepsTheOutlineLevelsOfRowsAndColumns)
{
	std::string result;
	ASSERT_TRUE(RoundTrip("<sheetFormatPr defaultRowHeight=\"15\" outlineLevelRow=\"2\" outlineLevelCol=\"1\"/>", result));

	EXPECT_EQ("2", XmlAttribute(result, "outlineLevelRow")) << result;
	EXPECT_EQ("1", XmlAttribute(result, "outlineLevelCol")) << result;
}

// The record also carries the default column width (defaultColWidth, in 1/256 of a character) and the base column
// width (baseColWidth). Both were swapped, so the base width came back as the default width and a sheet without
// a default width got one of 9 characters.
TEST(XlsbDefaultRowHeight, KeepsTheDefaultAndBaseColumnWidths)
{
	std::string result;
	ASSERT_TRUE(RoundTrip("<sheetFormatPr baseColWidth=\"10\" defaultColWidth=\"8.85546875\" defaultRowHeight=\"15\"/>", result));

	EXPECT_EQ("10", XmlAttribute(result, "baseColWidth")) << result;
	EXPECT_EQ("8.85546875", XmlAttribute(result, "defaultColWidth")) << result;
}

TEST(XlsbDefaultRowHeight, KeepsASheetWithoutAColumnWidth)
{
	std::string result;
	ASSERT_TRUE(RoundTrip("<sheetFormatPr defaultRowHeight=\"15\"/>", result));

	EXPECT_EQ("", XmlAttribute(result, "baseColWidth")) << result;
	EXPECT_EQ("", XmlAttribute(result, "defaultColWidth")) << result;
}

// simple1.xlsb was saved by Excel without a default column width: dxGCol 0xFFFFFFFF, base width 8.
TEST(XlsbDefaultRowHeight, ReadsTheBaseColumnWidthOfAnExcelFile)
{
	std::string result;
	ASSERT_TRUE(ToXlsx(L"ExampleFiles" FILE_SEPARATOR_STR L"xlsb2xlsx" FILE_SEPARATOR_STR L"simple1.xlsb", result));

	EXPECT_EQ("", XmlAttribute(result, "baseColWidth")) << result;
	EXPECT_EQ("", XmlAttribute(result, "defaultColWidth")) << result;
}

// The round trips above would also pass with both fields swapped the same way in writer and reader; this checks the
// bytes the writer stores, which must match what Excel stores for such a sheet (simple1.xlsb).
TEST(XlsbDefaultRowHeight, WritesTheColumnWidthFieldsLikeExcel)
{
	std::wstring edited;
	ASSERT_TRUE(EditXlsxPart(kSimple, kSheetXml, "<sheetFormatPr[^>]*/>",
		"<sheetFormatPr baseColWidth=\"10\" defaultColWidth=\"8.85546875\" defaultRowHeight=\"15\"/>", edited));
	const std::wstring dir = GetWorkDir();
	const std::wstring xlsb = dir + FILE_SEPARATOR_STR + L"source.xlsb";
	const std::wstring unpacked = dir + FILE_SEPARATOR_STR + L"unpacked";
	std::string error;
	ASSERT_TRUE(ConvertTo(edited, xlsb, dir, error)) << error;
	ASSERT_TRUE(Unpack(xlsb, unpacked, error)) << error;
	const std::string sheet = ReadAll(unpacked + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"worksheets"
		FILE_SEPARATOR_STR L"sheet1.bin");

	// BrtWsFmtInfo: record type 0x01E5 (bytes E5 03), size 12, then dxGCol (4 bytes) and cchDefColWidth (2 bytes).
	const size_t at = sheet.find(std::string("\xE5\x03\x0C", 3));
	ASSERT_NE(std::string::npos, at);
	ASSERT_LE(at + 3 + 6, sheet.size());
	const unsigned char* field = reinterpret_cast<const unsigned char*>(sheet.data() + at + 3);
	const unsigned dxGCol = field[0] | (field[1] << 8) | (field[2] << 16) | (unsigned(field[3]) << 24);
	const unsigned cchDefColWidth = field[4] | (field[5] << 8);
	EXPECT_EQ(2267u, dxGCol); // 8.85546875 * 256
	EXPECT_EQ(10u, cchDefColWidth);
}
