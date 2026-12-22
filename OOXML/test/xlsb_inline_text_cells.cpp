/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// Text cells stored in an xlsb file as BrtCellSt (the text in the cell record, not in the shared strings table). The
// xlsb writer uses it for inline string cells and for text cells without a formula. The cached text of a formula is a
// BrtFmlaString record and stays the value of a t="str" cell.
// Reading such a file lost the text: the editor got no text at all, and xlsb -> xlsx wrote it as
// <c t="inlineStr"><v>text</v></c>, which has no inline string.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"

#include <gtest/gtest.h>

#include <regex>
#include <string>
#include <vector>

namespace
{
	const std::wstring kSimple =
		L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2xlsb" FILE_SEPARATOR_STR L"simple1.xlsx";
	const std::wstring kSheet = L"xl/worksheets/sheet1.xml";

	// A1 and C1 are inline strings (C1 with spaces at both ends), B1 is text without a formula, D1 a number, E1 a
	// formula with a text result.
	const std::string kCells = "<sheetData><row r=\"1\">"
							   "<c r=\"A1\" t=\"inlineStr\"><is><t>inline text</t></is></c>"
							   "<c r=\"B1\" t=\"str\"><v>plain text</v></c>"
							   "<c r=\"C1\" t=\"inlineStr\"><is><t xml:space=\"preserve\"> spaced </t></is></c>"
							   "<c r=\"D1\"><v>7</v></c>"
							   "<c r=\"E1\" t=\"str\"><f>\"a\"&amp;\"b\"</f><v>ab</v></c>"
							   "</row></sheetData>";

	// The record types of an xlsb record stream (MS-XLSB 2.1.4: 7-bit variable-length type and size).
	std::vector<int> RecordTypes(const std::string& bin)
	{
		std::vector<int> types;
		size_t at = 0;
		while (at < bin.size())
		{
			int type = static_cast<unsigned char>(bin[at++]);
			if ((type & 0x80) && at < bin.size())
				type = (type & 0x7F) | ((static_cast<unsigned char>(bin[at++]) & 0x7F) << 7);
			size_t size = 0;
			for (int i = 0, shift = 0; i < 4 && at < bin.size(); ++i, shift += 7)
			{
				const unsigned char c = static_cast<unsigned char>(bin[at++]);
				size |= static_cast<size_t>(c & 0x7F) << shift;
				if (!(c & 0x80))
					break;
			}
			types.push_back(type);
			at += size;
		}
		return types;
	}

	// The concatenated <t> texts of `xml`.
	std::string Texts(const std::string& xml)
	{
		std::string text;
		const std::regex re("<t(?:\\s[^>]*)?>([^<]*)</t>");
		for (std::sregex_iterator it(xml.begin(), xml.end(), re), end; it != end; ++it)
			text += (*it)[1].str();
		return text;
	}

	// The text the cell `ref` shows: its shared string, its inline string or the <v> of a t="str" cell. `found` tells
	// whether a text was found at all (an inline string cell with only a <v> has none).
	std::string CellText(const std::string& sheet, const std::string& sharedStrings, const std::string& ref,
						 bool& found)
	{
		found = false;
		std::smatch m;
		if (!std::regex_search(sheet, m, std::regex("<c r=\"" + ref + "\"([^>]*?)(/>|>([\\s\\S]*?)</c>)")))
			return "";
		const std::string attrs = m[1].str();
		const std::string body = m[3].str();
		std::smatch t;
		const std::string type =
			std::regex_search(attrs, t, std::regex("\\st=\"([^\"]*)\"")) ? t[1].str() : std::string("n");
		std::smatch part;
		if (type == "inlineStr")
		{
			if (!std::regex_search(body, part, std::regex("<is>([\\s\\S]*?)</is>")))
				return "";
			found = true;
			return Texts(part[1].str());
		}
		if (!std::regex_search(body, part, std::regex("<v[^>]*>([^<]*)</v>")))
			return "";
		if (type == "str")
		{
			found = true;
			return part[1].str();
		}
		if (type != "s")
			return "";
		const int index = std::stoi(part[1].str());
		int i = 0;
		const std::regex si("<si>([\\s\\S]*?)</si>");
		for (std::sregex_iterator it(sharedStrings.begin(), sharedStrings.end(), si), end; it != end; ++it, ++i)
		{
			if (i == index)
			{
				found = true;
				return Texts((*it)[1].str());
			}
		}
		return "";
	}

	// The sheet and shared strings of an xlsx file.
	void ReadXlsx(const std::wstring& xlsx, std::string& sheet, std::string& sharedStrings)
	{
		const std::wstring dir = GetWorkDir() + FILE_SEPARATOR_STR + L"unpacked";
		std::string error;
		ASSERT_TRUE(Unpack(xlsx, dir, error)) << error;
		sheet = ReadFileBytes(dir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR
							  L"sheet1.xml");
		sharedStrings = ReadFileBytes(dir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"sharedStrings.xml");
		ASSERT_FALSE(sheet.empty()) << "no sheet1.xml";
	}

	void ExpectText(const std::string& sheet, const std::string& sharedStrings, const std::string& ref,
					const std::string& expected)
	{
		bool found = false;
		const std::string text = CellText(sheet, sharedStrings, ref, found);
		EXPECT_TRUE(found) << ref << " has no text:\n" << sheet;
		EXPECT_EQ(expected, text) << ref;
	}

	// `cachedText`: also expect the cached text of the formula in E1 (the editor path does not keep it yet).
	void ExpectCells(const std::string& sheet, const std::string& sharedStrings, bool cachedText)
	{
		ExpectText(sheet, sharedStrings, "A1", "inline text");
		ExpectText(sheet, sharedStrings, "B1", "plain text");
		ExpectText(sheet, sharedStrings, "C1", " spaced ");
		std::smatch m;
		ASSERT_TRUE(std::regex_search(sheet, m, std::regex("<c r=\"D1\"[^>]*><v>([^<]*)</v>"))) << sheet;
		EXPECT_EQ("7", m[1].str());
		// E1 stays a formula cell whose text is the cached value, not an inline string.
		ASSERT_TRUE(std::regex_search(sheet, m, std::regex("<c r=\"E1\"([^>]*)>([\\s\\S]*?)</c>"))) << sheet;
		EXPECT_NE(std::string::npos, m[1].str().find("t=\"str\"")) << m[0].str();
		EXPECT_NE(std::string::npos, m[2].str().find("<f")) << m[0].str();
		if (cachedText)
			EXPECT_NE(std::string::npos, m[2].str().find("<v>ab</v>")) << m[0].str();
	}

	// kCells -> xlsb; checks that the xlsb holds the text cells as BrtCellSt (record type 6) and E1 as BrtFmlaString (8).
	void MakeXlsb(std::wstring& xlsb)
	{
		std::wstring xlsx;
		ASSERT_TRUE(EditXlsxPart(kSimple, kSheet, "<sheetData>[\\s\\S]*?</sheetData>", kCells, xlsx));
		const std::wstring dir = GetWorkDir();
		xlsb = dir + FILE_SEPARATOR_STR + L"source.xlsb";
		std::string error;
		ASSERT_TRUE(ConvertTo(xlsx, xlsb, dir, error)) << error;
		const std::wstring unpacked = dir + FILE_SEPARATOR_STR + L"unpacked";
		ASSERT_TRUE(Unpack(xlsb, unpacked, error)) << error;
		const std::vector<int> types = RecordTypes(ReadFileBytes(
			unpacked + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR L"sheet1.bin"));
		int cellSt = 0, fmlaString = 0;
		for (int type : types)
		{
			cellSt += 6 == type ? 1 : 0;
			fmlaString += 8 == type ? 1 : 0;
		}
		ASSERT_EQ(3, cellSt) << "the xlsb should hold A1, B1 and C1 as BrtCellSt";
		ASSERT_EQ(1, fmlaString) << "the xlsb should hold E1 as BrtFmlaString";
	}
}

TEST(XlsbInlineTextCells, KeepsTextInXlsx)
{
	std::wstring xlsb;
	ASSERT_NO_FATAL_FAILURE(MakeXlsb(xlsb));
	const std::wstring dir = GetWorkDir();
	const std::wstring xlsx = dir + FILE_SEPARATOR_STR + L"result.xlsx";
	std::string error;
	ASSERT_TRUE(ConvertTo(xlsb, xlsx, dir, error)) << error;
	std::string sheet, sharedStrings;
	ASSERT_NO_FATAL_FAILURE(ReadXlsx(xlsx, sheet, sharedStrings));
	ExpectCells(sheet, sharedStrings, true);
	EXPECT_EQ(std::string::npos, sheet.find("t=\"inlineStr\"><v>")) << sheet;
}

TEST(XlsbInlineTextCells, KeepsTextInEditor)
{
	std::wstring xlsb;
	ASSERT_NO_FATAL_FAILURE(MakeXlsb(xlsb));
	const std::wstring openDir = GetWorkDir();
	const std::wstring saveDir = GetWorkDir();
	const std::wstring bin = openDir + FILE_SEPARATOR_STR + L"Editor.bin";
	const std::wstring back = saveDir + FILE_SEPARATOR_STR + L"result.xlsx";
	ASSERT_EQ(0, ConvertFile(CreateParamsFile(xlsb, bin, openDir, 0, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET)))
		<< "xlsb -> Editor.bin";
	ASSERT_EQ(0, ConvertFile(CreateParamsFile(bin, back, saveDir, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET,
											  AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSX)))
		<< "Editor.bin -> xlsx";
	std::string sheet, sharedStrings;
	ASSERT_NO_FATAL_FAILURE(ReadXlsx(back, sheet, sharedStrings));
	ExpectCells(sheet, sharedStrings, false);
}
