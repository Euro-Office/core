/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> csv and Editor.bin -> csv: boolean cells.
// The CSV writer wrote the stored value of a boolean cell, so TRUE became 1 and FALSE 0, the same text as the numbers
// 1 and 0, and a number format on the cell turned it into 1.00 or a date. The editor, Excel and LibreOffice show and
// save TRUE and FALSE. Now a boolean cell is written as TRUE or FALSE whatever its number format.
// ExampleFiles/xlsx2xlsb/simple1.xlsx has one sheet with C4 = 1 (no style) and D4 = shared string 0 and one cell
// format (numFmtId 0); each test edits it.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"
#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <sstream>
#include <string>
#include <vector>

namespace
{
	const std::wstring kSimple = L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2xlsb" FILE_SEPARATOR_STR L"simple1.xlsx";
	const std::wstring kSheetXml = L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR L"sheet1.xml";
	const std::wstring kStylesXml = L"xl" FILE_SEPARATOR_STR L"styles.xml";

	// Row 4 of simple1.xlsx, and the same row with C4 = TRUE, D4 = FALSE and E4 = the number 1 for contrast.
	const char* kRow4 = "<c r=\"C4\"><v>1</v></c><c r=\"D4\" t=\"s\"><v>0</v></c>";
	const char* kBooleanRow4 =
		"<c r=\"C4\" t=\"b\"><v>1</v></c><c r=\"D4\" t=\"b\"><v>0</v></c><c r=\"E4\"><v>1</v></c>";

	// The fields of row 4 of a CSV file, padded to columns A-E.
	std::vector<std::string> Row4(const std::wstring& csv)
	{
		std::string text = ReadFileBytes(csv);
		if (text.compare(0, 3, "\xEF\xBB\xBF") == 0)
			text.erase(0, 3);
		std::istringstream lines(text);
		std::string line;
		for (int row = 1; row <= 4; ++row)
		{
			if (!std::getline(lines, line))
			{
				line.clear();
				break;
			}
		}
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		std::vector<std::string> fields;
		std::istringstream cells(line);
		std::string cell;
		while (std::getline(cells, cell, ','))
			fields.push_back(cell);
		fields.resize(5);
		return fields;
	}
}

// xlsx -> csv: TRUE and FALSE are written as words, the number 1 stays 1.
TEST(CsvExportBoolean, XlsxToCsv)
{
	std::wstring xlsx;
	ASSERT_TRUE(EditXlsxPart(kSimple, kSheetXml, kRow4, kBooleanRow4, xlsx));

	std::wstring dir = GetWorkDir();
	std::wstring csv = dir + FILE_SEPARATOR_STR + L"boolean.csv";
	std::string error;
	ASSERT_TRUE(ConvertTo(xlsx, csv, dir, error)) << error;
	std::vector<std::string> row = Row4(csv);
	EXPECT_EQ(row[2], "TRUE");
	EXPECT_EQ(row[3], "FALSE");
	EXPECT_EQ(row[4], "1");
}

// Editor.bin -> csv, the path of saving as CSV from the editor: the binary keeps booleans as boolean records.
TEST(CsvExportBoolean, EditorBinToCsv)
{
	std::wstring xlsx;
	ASSERT_TRUE(EditXlsxPart(kSimple, kSheetXml, kRow4, kBooleanRow4, xlsx));

	std::wstring dir = GetWorkDir();
	std::wstring bin = dir + FILE_SEPARATOR_STR + L"Editor.bin";
	std::wstring csv = dir + FILE_SEPARATOR_STR + L"boolean.csv";
	std::wstring t1 = dir + FILE_SEPARATOR_STR + L"open";
	std::wstring t2 = dir + FILE_SEPARATOR_STR + L"save";
	NSDirectory::CreateDirectory(t1);
	NSDirectory::CreateDirectory(t2);
	ASSERT_EQ(0, ConvertFile(CreateParamsFile(xlsx, bin, t1, 0, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET)));
	ASSERT_EQ(0, ConvertFile(CreateParamsFile(bin, csv, t2, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET,
											  AVS_OFFICESTUDIO_FILE_SPREADSHEET_CSV)));
	std::vector<std::string> row = Row4(csv);
	EXPECT_EQ(row[2], "TRUE");
	EXPECT_EQ(row[3], "FALSE");
	EXPECT_EQ(row[4], "1");
}

// A number format on a boolean does not change it: with a second cell format "0.00" (custom numFmtId 164) on all
// three cells, the booleans stay TRUE and FALSE (they were 1.00 and 0.00) and only the number becomes 1.00.
TEST(CsvExportBoolean, NumberFormatIgnored)
{
	std::wstring sheet;
	ASSERT_TRUE(EditXlsxPart(kSimple, kSheetXml, kRow4,
							 "<c r=\"C4\" s=\"1\" t=\"b\"><v>1</v></c><c r=\"D4\" s=\"1\" t=\"b\"><v>0</v></c>"
							 "<c r=\"E4\" s=\"1\"><v>1</v></c>",
							 sheet));
	std::wstring withFormat;
	ASSERT_TRUE(EditXlsxPart(sheet, kStylesXml, "<fonts ",
							 "<numFmts count=\"1\"><numFmt numFmtId=\"164\" formatCode=\"0.00\"/></numFmts><fonts ",
							 withFormat));
	std::wstring xlsx;
	ASSERT_TRUE(EditXlsxPart(withFormat, kStylesXml, "</cellXfs>",
							 "<xf numFmtId=\"164\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" "
							 "applyNumberFormat=\"1\"/></cellXfs>",
							 xlsx));

	std::wstring dir = GetWorkDir();
	std::wstring csv = dir + FILE_SEPARATOR_STR + L"boolean.csv";
	std::string error;
	ASSERT_TRUE(ConvertTo(xlsx, csv, dir, error)) << error;
	std::vector<std::string> row = Row4(csv);
	EXPECT_EQ(row[2], "TRUE");
	EXPECT_EQ(row[3], "FALSE");
	EXPECT_EQ(row[4], "1.00");
}
