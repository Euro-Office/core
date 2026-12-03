/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// The default column width of a sheet in xlsb (BrtWsFmtInfo) has two fields:
// dxGCol is the default width with the cell padding, in 1/256 of a character
// (xlsx defaultColWidth; 0xFFFFFFFF when not set), and cchDefColWidth is the
// width in characters without the padding (xlsx baseColWidth). They used to be
// read and written the other way round: a sheet saved by Excel (dxGCol not set,
// cchDefColWidth 8) got defaultColWidth="8", 5 pixels narrower than in Excel,
// and an xlsx defaultColWidth was written as a whole number of characters.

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
	// Saved by Excel: dxGCol 0xFFFFFFFF, cchDefColWidth 8.
	const std::wstring kSimple1 =
		L"ExampleFiles" FILE_SEPARATOR_STR L"xlsb2xlsx" FILE_SEPARATOR_STR L"simple1.xlsb";

	// Its first sheet has <sheetFormatPr defaultRowHeight="14.5" x14ac:dyDescent="0.35"/>.
	const std::wstring kFmla =
		L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2xlsb" FILE_SEPARATOR_STR L"fmla.xlsx";

	const unsigned kBrtWsFmtInfo = 485;

	std::string ReadAll(const std::wstring& path)
	{
		std::ifstream file(std::filesystem::path(path), std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
	}

	// Record type and size are variable-length: 7 bits per byte, the high bit
	// says that another byte follows.
	bool ReadVarUInt(const std::string& data, size_t& pos, size_t maxBytes, unsigned& value)
	{
		value = 0;
		for (size_t i = 0; i < maxBytes; ++i)
		{
			if (pos >= data.size())
				return false;
			unsigned char byte = static_cast<unsigned char>(data[pos++]);
			value |= static_cast<unsigned>(byte & 0x7F) << (7 * i);
			if (!(byte & 0x80))
				return true;
		}
		return false;
	}

	// The payload of the first record of this type, or false.
	bool FindRecord(const std::string& data, unsigned type, std::string& payload)
	{
		size_t pos = 0;
		while (pos < data.size())
		{
			unsigned recordType = 0, size = 0;
			if (!ReadVarUInt(data, pos, 2, recordType) || !ReadVarUInt(data, pos, 4, size) ||
				size > data.size() - pos)
				return false;
			if (recordType == type)
			{
				payload = data.substr(pos, size);
				return true;
			}
			pos += size;
		}
		return false;
	}

	uint32_t UInt(const std::string& data, size_t pos, size_t bytes)
	{
		uint32_t value = 0;
		for (size_t i = 0; i < bytes; ++i)
			value |= static_cast<uint32_t>(static_cast<unsigned char>(data[pos + i])) << (8 * i);
		return value;
	}

	// Converts `from` to `to` and returns the unpacked part `part` of the result.
	bool ConvertedPart(const std::wstring& from, const std::wstring& to, const std::wstring& part, std::string& data)
	{
		const std::wstring work = GetWorkDir();
		std::string error;
		if (!ConvertTo(from, to, work, error))
		{
			ADD_FAILURE() << error;
			return false;
		}
		const std::wstring unpacked = work + FILE_SEPARATOR_STR + L"unpacked";
		if (!Unpack(to, unpacked, error))
		{
			ADD_FAILURE() << error;
			return false;
		}
		data = ReadAll(unpacked + FILE_SEPARATOR_STR + part);
		return !data.empty();
	}

	const std::wstring kSheet1Xml = L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR L"sheet1.xml";
	const std::wstring kSheet1Bin = L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR L"sheet1.bin";

	// The <sheetFormatPr .../> element of an xlsx sheet part, or "".
	std::string SheetFormatPr(const std::string& sheetXml)
	{
		const size_t begin = sheetXml.find("<sheetFormatPr");
		if (begin == std::string::npos)
			return std::string();
		const size_t end = sheetXml.find('>', begin);
		return end == std::string::npos ? std::string() : sheetXml.substr(begin, end + 1 - begin);
	}

	// fmla.xlsx with these sheetFormatPr attributes on its first sheet, converted to xlsb:
	// dxGCol and cchDefColWidth of sheet1.bin, and the path of the xlsb file.
	bool XlsbWidths(const std::string& attributes, uint32_t& dxGCol, uint32_t& cchDefColWidth, std::wstring& xlsb)
	{
		std::wstring edited;
		if (!EditXlsxPart(kFmla, L"xl/worksheets/sheet1.xml", "<sheetFormatPr defaultRowHeight=\"14.5\"",
						  "<sheetFormatPr " + attributes + " defaultRowHeight=\"14.5\"", edited))
			return false;
		xlsb = GetWorkDir() + FILE_SEPARATOR_STR + L"result.xlsb";
		std::string sheetBin, record;
		if (!ConvertedPart(edited, xlsb, kSheet1Bin, sheetBin))
			return false;
		if (!FindRecord(sheetBin, kBrtWsFmtInfo, record) || record.size() < 6)
		{
			ADD_FAILURE() << "no BrtWsFmtInfo in sheet1.bin";
			return false;
		}
		dxGCol = UInt(record, 0, 4);
		cchDefColWidth = UInt(record, 4, 2);
		return true;
	}

	// The <sheetFormatPr .../> of the first sheet after converting an xlsb file to xlsx.
	bool SheetFormatPrOfXlsx(const std::wstring& xlsb, std::string& sheetFormatPr)
	{
		std::string sheetXml;
		if (!ConvertedPart(xlsb, GetWorkDir() + FILE_SEPARATOR_STR + L"result.xlsx", kSheet1Xml, sheetXml))
			return false;
		sheetFormatPr = SheetFormatPr(sheetXml);
		return !sheetFormatPr.empty();
	}
}

TEST(XlsbDefaultColumnWidth, ExcelCharacterCountIsReadAsBaseWidth)
{
	std::string sheetFormatPr;
	ASSERT_TRUE(SheetFormatPrOfXlsx(kSimple1, sheetFormatPr));
	EXPECT_EQ("8", XmlAttribute(sheetFormatPr, "baseColWidth")) << sheetFormatPr;
	EXPECT_EQ("", XmlAttribute(sheetFormatPr, "defaultColWidth")) << sheetFormatPr;
}

TEST(XlsbDefaultColumnWidth, BothWidthsAreWrittenToTheirFields)
{
	uint32_t dxGCol = 0, cchDefColWidth = 0;
	std::wstring xlsb;
	ASSERT_TRUE(XlsbWidths("baseColWidth=\"10\" defaultColWidth=\"15.5\"", dxGCol, cchDefColWidth, xlsb));
	EXPECT_EQ(static_cast<uint32_t>(15.5 * 256), dxGCol);
	EXPECT_EQ(10u, cchDefColWidth);

	std::string sheetFormatPr;
	ASSERT_TRUE(SheetFormatPrOfXlsx(xlsb, sheetFormatPr));
	EXPECT_EQ("10", XmlAttribute(sheetFormatPr, "baseColWidth")) << sheetFormatPr;
	EXPECT_EQ("15.5", XmlAttribute(sheetFormatPr, "defaultColWidth")) << sheetFormatPr;
}

TEST(XlsbDefaultColumnWidth, BaseWidthAloneLeavesTheDefaultWidthUnset)
{
	uint32_t dxGCol = 0, cchDefColWidth = 0;
	std::wstring xlsb;
	ASSERT_TRUE(XlsbWidths("baseColWidth=\"10\"", dxGCol, cchDefColWidth, xlsb));
	EXPECT_EQ(0xFFFFFFFFu, dxGCol);
	EXPECT_EQ(10u, cchDefColWidth);
}

TEST(XlsbDefaultColumnWidth, NoWidthGetsTheDefaultBaseWidth)
{
	uint32_t dxGCol = 0, cchDefColWidth = 0;
	std::wstring xlsb;
	ASSERT_TRUE(XlsbWidths("", dxGCol, cchDefColWidth, xlsb));
	EXPECT_EQ(0xFFFFFFFFu, dxGCol);
	EXPECT_EQ(8u, cchDefColWidth) << "xlsx baseColWidth defaults to 8";
}

TEST(XlsbDefaultColumnWidth, ZeroWidthsCountAsUnset)
{
	uint32_t dxGCol = 0, cchDefColWidth = 0;
	std::wstring xlsb;
	ASSERT_TRUE(XlsbWidths("baseColWidth=\"0\" defaultColWidth=\"0\"", dxGCol, cchDefColWidth, xlsb));
	EXPECT_EQ(0xFFFFFFFFu, dxGCol);
	EXPECT_EQ(0u, cchDefColWidth);

	std::string sheetFormatPr;
	ASSERT_TRUE(SheetFormatPrOfXlsx(xlsb, sheetFormatPr));
	EXPECT_EQ("", XmlAttribute(sheetFormatPr, "baseColWidth")) << sheetFormatPr;
	EXPECT_EQ("", XmlAttribute(sheetFormatPr, "defaultColWidth")) << sheetFormatPr;
}

TEST(XlsbDefaultColumnWidth, WidthsAreAtMost255Characters)
{
	uint32_t dxGCol = 0, cchDefColWidth = 0;
	std::wstring xlsb;
	ASSERT_TRUE(XlsbWidths("baseColWidth=\"300\" defaultColWidth=\"1000\"", dxGCol, cchDefColWidth, xlsb));
	EXPECT_EQ(255u * 256u, dxGCol);
	EXPECT_EQ(255u, cchDefColWidth);

	std::string sheetFormatPr;
	ASSERT_TRUE(SheetFormatPrOfXlsx(xlsb, sheetFormatPr));
	EXPECT_EQ("255", XmlAttribute(sheetFormatPr, "baseColWidth")) << sheetFormatPr;
	EXPECT_DOUBLE_EQ(255., std::stod("0" + XmlAttribute(sheetFormatPr, "defaultColWidth"))) << sheetFormatPr;
}
