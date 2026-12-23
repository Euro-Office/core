/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> csv: cells that point to a shared string or a cell format the file does not have.
// The CSV writer read the shared strings part and the cell format list without checking that they exist and that the
// index is inside them, so the conversion stopped with no output. Now a missing shared string gives an empty cell and
// a missing cell format the default format, as in LibreOffice.
// ExampleFiles/xlsx2xlsb/simple1.xlsx has one sheet with C4 = 1 (no style) and D4 = shared string 0 ("qwerty"), one
// shared string and one cell format; each test edits one part of it.

#include "common.h"

#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <sstream>
#include <string>
#include <vector>

namespace
{
	const std::wstring kSimple = L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2xlsb" FILE_SEPARATOR_STR L"simple1.xlsx";
	const std::wstring kSheetXml = L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR L"sheet1.xml";
	const std::wstring kWorkbookRels = L"xl" FILE_SEPARATOR_STR L"_rels" FILE_SEPARATOR_STR L"workbook.xml.rels";

	// The fields of row 4 of `xlsx` saved as CSV, padded to columns A-D; empty when the conversion fails.
	std::vector<std::string> ExportRow4(const std::wstring& xlsx, std::string& error)
	{
		std::vector<std::string> fields;
		std::wstring workDir = GetWorkDir();
		std::wstring csv = workDir + FILE_SEPARATOR_STR + L"lookups.csv";
		if (!ConvertTo(xlsx, csv, workDir, error))
			return fields;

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
		std::istringstream cells(line);
		std::string cell;
		while (std::getline(cells, cell, ','))
			fields.push_back(cell);
		fields.resize(4);
		return fields;
	}
}

// The unedited file: C4 is the number, D4 the shared string.
TEST(CsvExportLookups, ValidFile)
{
	std::string error;
	std::vector<std::string> row = ExportRow4(kSimple, error);
	ASSERT_TRUE(error.empty()) << error;
	EXPECT_EQ(row[2], "1");
	EXPECT_EQ(row[3], "qwerty");
}

// No shared strings part: D4 has no text and is written empty.
TEST(CsvExportLookups, NoSharedStringsPart)
{
	std::wstring xlsx;
	ASSERT_TRUE(EditXlsxPart(kSimple, kWorkbookRels,
							"<Relationship [^>]*relationships/sharedStrings\"[^>]*/>", "", xlsx));

	std::string error;
	std::vector<std::string> row = ExportRow4(xlsx, error);
	ASSERT_TRUE(error.empty()) << error;
	EXPECT_EQ(row[2], "1");
	EXPECT_EQ(row[3], "");
}

// A shared string index past the last string: D4 is written empty, not as the index.
TEST(CsvExportLookups, SharedStringIndexOutOfRange)
{
	std::wstring xlsx;
	ASSERT_TRUE(EditXlsxPart(kSimple, kSheetXml, "<c r=\"D4\" t=\"s\"><v>0</v>", "<c r=\"D4\" t=\"s\"><v>5</v>", xlsx));

	std::string error;
	std::vector<std::string> row = ExportRow4(xlsx, error);
	ASSERT_TRUE(error.empty()) << error;
	EXPECT_EQ(row[2], "1");
	EXPECT_EQ(row[3], "");
}

// A style index past the last cell format (the file has one): C4 is written with the default format.
TEST(CsvExportLookups, StyleIndexOutOfRange)
{
	std::wstring xlsx;
	ASSERT_TRUE(EditXlsxPart(kSimple, kSheetXml, "<c r=\"C4\">", "<c r=\"C4\" s=\"3\">", xlsx));

	std::string error;
	std::vector<std::string> row = ExportRow4(xlsx, error);
	ASSERT_TRUE(error.empty()) << error;
	EXPECT_EQ(row[2], "1");
	EXPECT_EQ(row[3], "qwerty");
}
