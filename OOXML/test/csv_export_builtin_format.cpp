/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> csv: built-in number formats in a file without a <numFmts> part.
// A built-in number or percent format (numFmtId 2 "0.00", 10 "0.00%", ...) was dropped when the file had no
// <numFmts> part, so the CSV got the stored value (1818.9000000000001, 0.125) instead of the formatted one (1818.90,
// 12.50%). The editor's own CSV export always has that part and formatted the same cells. Built-in date and time
// formats still fall back to the default date and time layout without that part, as before.
// An error or a formula's text result in such a cell keeps its text: it is not read as the number 0 ("0.00").
// ExampleFiles/xlsx2xlsb/simple1.xlsx has one sheet with C4 = 1 (no style) and D4 = shared string 0, one cell
// format (numFmtId 0) and no <numFmts> part; each test edits it.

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
	const std::wstring kStylesXml = L"xl" FILE_SEPARATOR_STR L"styles.xml";

	// Row 4 of simple1.xlsx, and the same row with C4 = 1818.9000000000001 in "0.00" (cell format 1), D4 = 0.125 in
	// "0.00%" (cell format 2), E4 = 44936 (2023-01-10) in the built-in short date (cell format 3).
	const char* kRow4 = "<c r=\"C4\"><v>1</v></c><c r=\"D4\" t=\"s\"><v>0</v></c>";
	const char* kFormattedRow4 = "<c r=\"C4\" s=\"1\"><v>1818.9000000000001</v></c><c r=\"D4\" s=\"2\"><v>0.125</v></c>"
								 "<c r=\"E4\" s=\"3\"><v>44936</v></c>";
	// Row 4 with an error (=NA()) in "0.00", a formula text result in "0.00%" and the number 0.5 in "0.00".
	const char* kTextRow4 = "<c r=\"C4\" s=\"1\" t=\"e\"><f>NA()</f><v>#N/A</v></c>"
							"<c r=\"D4\" s=\"2\" t=\"str\"><f>\"n/a\"</f><v>n/a</v></c>"
							"<c r=\"E4\" s=\"1\"><v>0.5</v></c>";
	const char* kXfsEnd = "</cellXfs>";
	const char* kBuiltInXfs =
		"<xf numFmtId=\"2\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/>"
		"<xf numFmtId=\"10\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/>"
		"<xf numFmtId=\"14\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/></cellXfs>";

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

	// simple1.xlsx with the given row 4 and the three cell formats above; with numFmtsPart, also a <numFmts> part
	// holding one custom format (id 200) that no cell uses.
	bool MakeXlsx(const char* row4, bool numFmtsPart, std::wstring& xlsx)
	{
		std::wstring sheet;
		if (!EditXlsxPart(kSimple, kSheetXml, kRow4, row4, sheet))
			return false;
		if (!numFmtsPart)
			return EditXlsxPart(sheet, kStylesXml, kXfsEnd, kBuiltInXfs, xlsx);
		std::wstring styles;
		if (!EditXlsxPart(sheet, kStylesXml, kXfsEnd, kBuiltInXfs, styles))
			return false;
		return EditXlsxPart(styles, kStylesXml, "<fonts ",
							"<numFmts count=\"1\"><numFmt numFmtId=\"200\" formatCode=\"0.000\"/></numFmts><fonts ", xlsx);
	}

	std::vector<std::string> ExportRow4(bool numFmtsPart, std::string& error, const char* row4 = kFormattedRow4)
	{
		std::wstring xlsx;
		if (!MakeXlsx(row4, numFmtsPart, xlsx))
		{
			error = "could not edit simple1.xlsx";
			return {};
		}
		std::wstring dir = GetWorkDir();
		std::wstring csv = dir + FILE_SEPARATOR_STR + L"builtin_format.csv";
		if (!ConvertTo(xlsx, csv, dir, error))
			return {};
		return Row4(csv);
	}
}

// No <numFmts> part: the built-in number and percent formats are applied; the date keeps its default layout.
TEST(CsvExportBuiltInFormat, WithoutNumFmtsPart)
{
	std::string error;
	std::vector<std::string> row = ExportRow4(false, error);
	ASSERT_EQ(row.size(), 5u) << error;
	EXPECT_EQ(row[2], "1818.90");
	EXPECT_EQ(row[3], "12.50%");
	EXPECT_EQ(row[4], "10.01.2023");
}

// The same cells in a file with a <numFmts> part (as the editor's binary always has one) give the same numbers.
TEST(CsvExportBuiltInFormat, SameNumbersWithNumFmtsPart)
{
	std::string error;
	std::vector<std::string> without = ExportRow4(false, error);
	ASSERT_EQ(without.size(), 5u) << error;
	std::vector<std::string> with = ExportRow4(true, error);
	ASSERT_EQ(with.size(), 5u) << error;
	EXPECT_EQ(with[2], "1818.90");
	EXPECT_EQ(with[3], "12.50%");
	EXPECT_EQ(without[2], with[2]);
	EXPECT_EQ(without[3], with[3]);
}

// An error or a formula's text result in a cell with a built-in number format keeps its text, with and without a
// <numFmts> part; a number next to them is still formatted.
TEST(CsvExportBuiltInFormat, ErrorAndTextResultKeepTheirText)
{
	for (bool numFmtsPart : {false, true})
	{
		std::string error;
		std::vector<std::string> row = ExportRow4(numFmtsPart, error, kTextRow4);
		ASSERT_EQ(row.size(), 5u) << error;
		EXPECT_EQ(row[2], "#N/A") << "numFmts part: " << numFmtsPart;
		EXPECT_EQ(row[3], "n/a") << "numFmts part: " << numFmtsPart;
		EXPECT_EQ(row[4], "0.50") << "numFmts part: " << numFmtsPart;
	}
}
