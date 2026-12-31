/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> xlsb -> xlsx: array constants in cell formulas. In xlsb an array constant stores its number of rows before
// its number of columns, then the values row by row; a boolean value has the type 2.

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

	const std::string kRows =
		"<row r=\"6\"><c r=\"A6\"><f>INDEX({1,2,3;4,5,6},2,1)</f><v>4</v></c></row>"
		"<row r=\"7\"><c r=\"A7\"><f>ROWS({1;2})</f><v>2</v></c></row>"
		"<row r=\"8\"><c r=\"A8\" t=\"b\"><f>INDEX({1,TRUE;2,#N/A},1,2)</f><v>1</v></c></row>"
		"<row r=\"9\"><c r=\"A9\"><f>SUM({1,FALSE,3})</f><v>4</v></c></row>";

	std::string ReadAll(const std::wstring& path)
	{
		std::ifstream file(std::filesystem::path(path), std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
	}

	// The fixture with kRows added to its sheet, converted to xlsb and back; returns the sheet.
	bool RoundTrip(std::string& sheet)
	{
		std::wstring edited;
		if (!TransformXlsxPart(kSimple, L"xl/worksheets/sheet1.xml",
							   [](const std::string& xml)
							   {
								   const size_t end = xml.find("</sheetData>");
								   if (end == std::string::npos)
									   return xml;
								   return xml.substr(0, end) + kRows + xml.substr(end);
							   },
							   edited))
			return false;

		// One work directory per conversion: x2t unpacks into a fixed folder below it.
		const std::wstring toXlsbDir = GetWorkDir();
		const std::wstring toXlsxDir = GetWorkDir();
		const std::wstring xlsb = toXlsbDir + FILE_SEPARATOR_STR + L"source.xlsb";
		const std::wstring result = toXlsxDir + FILE_SEPARATOR_STR + L"result.xlsx";
		std::string error;
		if (!ConvertTo(edited, xlsb, toXlsbDir, error) || !ConvertTo(xlsb, result, toXlsxDir, error))
		{
			ADD_FAILURE() << error;
			return false;
		}
		const std::wstring unpacked = toXlsxDir + FILE_SEPARATOR_STR + L"unpacked";
		if (!Unpack(result, unpacked, error))
		{
			ADD_FAILURE() << error;
			return false;
		}
		sheet = ReadAll(unpacked + FILE_SEPARATOR_STR + kSheetXml);
		return !sheet.empty();
	}
}

TEST(XlsbArrayConstant, KeepsRowsColumnsAndBooleans)
{
	std::string sheet;
	ASSERT_TRUE(RoundTrip(sheet));

	EXPECT_NE(std::string::npos, sheet.find("<f>INDEX({1,2,3;4,5,6},2,1)</f>")) << sheet;
	EXPECT_NE(std::string::npos, sheet.find("<f>ROWS({1;2})</f>")) << sheet;
	EXPECT_NE(std::string::npos, sheet.find("<f>INDEX({1,TRUE;2,#N/A},1,2)</f>")) << sheet;
	EXPECT_NE(std::string::npos, sheet.find("<f>SUM({1,FALSE,3})</f>")) << sheet;
}
