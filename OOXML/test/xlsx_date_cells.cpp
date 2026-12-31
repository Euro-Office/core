/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> Editor.bin -> xlsx for cells with an ISO 8601 date as value (t="d"): the editor gets the serial number, which
// depends on the date system of the workbook (workbookPr/@date1904), or the text when there is no such date.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"
#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <string>

namespace
{
	const std::wstring kFmla = L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2xlsb" FILE_SEPARATOR_STR L"fmla.xlsx";

	// Puts the cells into row 2 of the fixture and returns xl/worksheets/sheet1.xml after the round trip.
	void RoundTrip(const std::string& cells, bool date1904, std::string& sheet)
	{
		std::wstring edited;
		ASSERT_TRUE(EditXlsxPart(kFmla, L"xl/worksheets/sheet1.xml", "<c r=\"F2\"><v>4</v></c>", cells, edited));
		if (date1904)
		{
			const std::wstring source = edited;
			ASSERT_TRUE(EditXlsxPart(source, L"xl/workbook.xml", "<workbookPr ", "<workbookPr date1904=\"1\" ", edited));
		}

		const std::wstring work = GetWorkDir();
		const std::wstring bin = work + FILE_SEPARATOR_STR L"Editor.bin";
		const std::wstring xlsx = work + FILE_SEPARATOR_STR L"result.xlsx";
		const std::wstring unpacked = work + FILE_SEPARATOR_STR L"result";
		// a temp dir per step: x2t does not clean the one it is given
		const std::wstring openDir = work + FILE_SEPARATOR_STR L"open";
		const std::wstring saveDir = work + FILE_SEPARATOR_STR L"save";
		NSDirectory::CreateDirectory(openDir);
		NSDirectory::CreateDirectory(saveDir);
		ASSERT_EQ(0, ConvertFile(CreateParamsFile(edited, bin, openDir, 0, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET)));
		ASSERT_EQ(0, ConvertFile(CreateParamsFile(bin, xlsx, saveDir, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET,
												  AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSX)));
		std::string error;
		ASSERT_TRUE(Unpack(xlsx, unpacked, error)) << error;
		sheet = ReadFileBytes(unpacked + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR L"sheet1.xml");
	}

	// The <c> element with this reference.
	std::string Cell(const std::string& sheet, const std::string& ref)
	{
		const size_t begin = sheet.find("<c r=\"" + ref + "\"");
		if (begin == std::string::npos)
			return std::string();
		return sheet.substr(begin, sheet.find("</c>", begin) - begin);
	}
	void ExpectNumber(const std::string& sheet, const std::string& ref, const std::string& value)
	{
		const std::string cell = Cell(sheet, ref);
		EXPECT_NE(std::string::npos, cell.find("<v>" + value + "</v>")) << ref << ": " << cell;
		EXPECT_EQ(std::string::npos, cell.find(" t=\"")) << ref << ": " << cell;
	}
	void ExpectText(const std::string& sheet, const std::string& ref, const std::string& value)
	{
		const std::string cell = Cell(sheet, ref);
		EXPECT_NE(std::string::npos, cell.find(value)) << ref << ": " << cell;
		EXPECT_NE(std::string::npos, cell.find(" t=\"")) << ref << ": " << cell;
	}
}

TEST(XlsxDateCells, CountFrom1900)
{
	std::string sheet;
	RoundTrip("<c r=\"A2\" t=\"d\"><v>2024-01-15</v></c><c r=\"B2\" t=\"d\"><v>1900-01-01</v></c>"
			  "<c r=\"C2\" t=\"d\"><v>2024-01-15T08:00:00+02:00</v></c><c r=\"D2\" t=\"d\"><v>1950-99-01</v></c>"
			  "<c r=\"E2\" t=\"d\"><v>2024-02-30</v></c><c r=\"F2\" t=\"d\"><v>06:00:00.000</v></c>"
			  "<c r=\"G2\" t=\"d\"><v>1899-12-30T06:00:00</v></c>",
			  false, sheet);
	ExpectNumber(sheet, "A2", "45306");
	ExpectNumber(sheet, "B2", "1");
	ExpectNumber(sheet, "C2", "45306.25");
	ExpectText(sheet, "D2", "1950-99-01");
	ExpectText(sheet, "E2", "2024-02-30");
	ExpectNumber(sheet, "F2", "0.25");
	ExpectNumber(sheet, "G2", "0.25");
}

TEST(XlsxDateCells, CountFrom1904)
{
	std::string sheet;
	RoundTrip("<c r=\"A2\" t=\"d\"><v>2024-01-15</v></c><c r=\"B2\" t=\"d\"><v>1904-01-01</v></c>"
			  "<c r=\"C2\" t=\"d\"><v>1903-12-31</v></c><c r=\"D2\" t=\"d\"><v>06:00:00</v></c>"
			  "<c r=\"E2\" t=\"d\"><v>1899-12-30T06:00:00.000Z</v></c>",
			  true, sheet);
	ExpectNumber(sheet, "A2", "43844");
	ExpectNumber(sheet, "B2", "0");
	ExpectText(sheet, "C2", "1903-12-31");
	// a time has no date to count from
	ExpectNumber(sheet, "D2", "0.25");
	ExpectNumber(sheet, "E2", "0.25");
}
