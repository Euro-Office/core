/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> xlsb with number cells that carry an explicit t="n" (the default type, written by many generators and by
// the ods -> xlsx step of ods -> xlsb). The xlsb writer read the value of a cell only when the cell had no type, so
// every t="n" cell was saved as 0 and formula cells lost their cached result.
#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"
#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <regex>
#include <string>

namespace
{
	const std::wstring kSource = L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2xlsb" FILE_SEPARATOR_STR L"simple1.xlsx";
	const std::wstring kSheet = L"xl/worksheets/sheet1.xml";

	// One x2t temp dir per step: x2t does not clean a temp dir it is given.
	bool Convert(const std::wstring& from, const std::wstring& to, int formatTo, const std::wstring& temp)
	{
		NSDirectory::CreateDirectory(temp);
		const int code = ConvertFile(CreateParamsFile(from, to, temp, 0, formatTo));
		if (code != 0 || !NSFile::CFileBinary::Exists(to))
		{
			ADD_FAILURE() << "x2t returned " << code << " converting " << U_TO_UTF8(from) << " to " << U_TO_UTF8(to);
			return false;
		}
		return true;
	}

	// Replaces the sheet data of the fixture with `rows`, saves it as xlsb, converts that back to xlsx and returns
	// the first worksheet of the result.
	std::string SheetAfterXlsb(const std::string& rows)
	{
		std::wstring source;
		if (!EditXlsxPart(kSource, kSheet, "<sheetData>.*</sheetData>", "<sheetData>" + rows + "</sheetData>", source))
			return "";

		const std::wstring dir = GetWorkDir();
		const std::wstring xlsb = dir + FILE_SEPARATOR_STR + L"source.xlsb";
		const std::wstring result = dir + FILE_SEPARATOR_STR + L"result.xlsx";
		if (!Convert(source, xlsb, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSB, dir + FILE_SEPARATOR_STR + L"t1") ||
			!Convert(xlsb, result, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSX, dir + FILE_SEPARATOR_STR + L"t2"))
			return "";

		std::string error;
		const std::wstring unpacked = dir + FILE_SEPARATOR_STR + L"unpacked";
		if (!Unpack(result, unpacked, error))
		{
			ADD_FAILURE() << error;
			return "";
		}
		return ReadFileBytes(unpacked + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR
							 L"sheet1.xml");
	}

	// The <v> text of the cell `ref` in `sheet`, or "<missing>" if the cell or its value is not there.
	std::string Value(const std::string& sheet, const std::string& ref)
	{
		std::smatch match;
		const std::regex cell("<c r=\"" + ref + "\"[^>]*>(?:<f[^>]*/>|<f[^>]*>[^<]*</f>)?<v>([^<]*)</v>");
		return std::regex_search(sheet, match, cell) ? match[1].str() : "<missing>";
	}

	double Number(const std::string& sheet, const std::string& ref)
	{
		const std::string value = Value(sheet, ref);
		try
		{
			return std::stod(value);
		}
		catch (...)
		{
			ADD_FAILURE() << ref << " is not a number: " << value;
			return 0;
		}
	}
}

TEST(XlsbTypedNumberCells, KeepsTheValuesOfTypedNumberCells)
{
	const std::string sheet = SheetAfterXlsb(
		"<row r=\"1\">"
		"<c r=\"A1\" t=\"n\"><v>46376</v></c>"
		"<c r=\"B1\" t=\"n\"><v>1.5</v></c>"
		"<c r=\"C1\" t=\"n\"><v>-1234</v></c>"
		"<c r=\"D1\" t=\"n\"><v>12345678901</v></c>"
		"<c r=\"E1\" t=\"n\"><v>2.5E-3</v></c>"
		"<c r=\"F1\"><v>7</v></c>"
		"</row>");
	ASSERT_FALSE(sheet.empty());

	EXPECT_DOUBLE_EQ(Number(sheet, "A1"), 46376);
	EXPECT_DOUBLE_EQ(Number(sheet, "B1"), 1.5);
	EXPECT_DOUBLE_EQ(Number(sheet, "C1"), -1234);
	EXPECT_DOUBLE_EQ(Number(sheet, "D1"), 12345678901.0);
	EXPECT_DOUBLE_EQ(Number(sheet, "E1"), 0.0025);
	// No type: this cell was already right and must stay so.
	EXPECT_DOUBLE_EQ(Number(sheet, "F1"), 7);
}

TEST(XlsbTypedNumberCells, KeepsTheCachedResultOfTypedFormulaCells)
{
	const std::string sheet = SheetAfterXlsb(
		"<row r=\"1\">"
		"<c r=\"A1\" t=\"n\"><v>2</v></c>"
		"<c r=\"B1\" t=\"n\"><f>A1*20.25</f><v>40.5</v></c>"
		"<c r=\"C1\" t=\"n\"><f>A1+1</f><v>3</v></c>"
		"</row>");
	ASSERT_FALSE(sheet.empty());

	EXPECT_DOUBLE_EQ(Number(sheet, "B1"), 40.5);
	EXPECT_DOUBLE_EQ(Number(sheet, "C1"), 3);
}

// A t="n" cell whose text is not a finite number stays a number cell with the value 0, as before: plain text, a value
// out of the double range, infinity and a non-ASCII letter (U+0131).
TEST(XlsbTypedNumberCells, KeepsAnUnreadableValueAtZero)
{
	const std::string sheet = SheetAfterXlsb(
		"<row r=\"1\">"
		"<c r=\"A1\" t=\"n\"><v>abc</v></c>"
		"<c r=\"B1\" t=\"n\"><v>8</v></c>"
		"<c r=\"C1\" t=\"n\"><v>1E+400</v></c>"
		"<c r=\"D1\" t=\"n\"><v>INF</v></c>"
		"<c r=\"E1\" t=\"n\"><v>\xC4\xB1</v></c>"
		"<c r=\"F1\" t=\"n\"><v>9</v></c>"
		"</row>");
	ASSERT_FALSE(sheet.empty());

	EXPECT_DOUBLE_EQ(Number(sheet, "A1"), 0);
	EXPECT_DOUBLE_EQ(Number(sheet, "B1"), 8);
	EXPECT_DOUBLE_EQ(Number(sheet, "C1"), 0);
	EXPECT_DOUBLE_EQ(Number(sheet, "D1"), 0);
	EXPECT_DOUBLE_EQ(Number(sheet, "E1"), 0);
	EXPECT_DOUBLE_EQ(Number(sheet, "F1"), 9);
}
