/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> Editor.bin -> xlsx for cells with an ISO 8601 date as value (t="d"): the editor gets the serial number, which
// depends on the date system of the workbook (workbookPr/@date1904), or the text when there is no such date.
// xlsx -> xlsb -> xlsx does the same for these cells and keeps empty cells typed as numbers (t="n") empty.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"
#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <string>

namespace
{
	const std::wstring kFmla = L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2xlsb" FILE_SEPARATOR_STR L"fmla.xlsx";

	// The fixture with the cells in row 2.
	void MakeWorkbook(const std::string& cells, bool date1904, std::wstring& edited)
	{
		ASSERT_TRUE(EditXlsxPart(kFmla, L"xl/worksheets/sheet1.xml", "<c r=\"F2\"><v>4</v></c>", cells, edited));
		if (date1904)
		{
			const std::wstring source = edited;
			ASSERT_TRUE(EditXlsxPart(source, L"xl/workbook.xml", "<workbookPr ", "<workbookPr date1904=\"1\" ", edited));
		}
	}

	// Returns xl/worksheets/sheet1.xml after the round trip through Editor.bin.
	void RoundTrip(const std::string& cells, bool date1904, std::string& sheet)
	{
		std::wstring edited;
		ASSERT_NO_FATAL_FAILURE(MakeWorkbook(cells, date1904, edited));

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

	// Returns xl/worksheets/sheet1.xml after the round trip through XLSB, and the XLSB's sheet1.bin in `binary`.
	void RoundTripXlsb(const std::string& cells, bool date1904, std::string& sheet, std::string* binary = nullptr)
	{
		std::wstring edited;
		ASSERT_NO_FATAL_FAILURE(MakeWorkbook(cells, date1904, edited));

		const std::wstring work = GetWorkDir();
		const std::wstring xlsb = work + FILE_SEPARATOR_STR L"book.xlsb";
		const std::wstring xlsx = work + FILE_SEPARATOR_STR L"result.xlsx";
		const std::wstring unpacked = work + FILE_SEPARATOR_STR L"result";
		const std::wstring openDir = work + FILE_SEPARATOR_STR L"open";
		const std::wstring saveDir = work + FILE_SEPARATOR_STR L"save";
		NSDirectory::CreateDirectory(openDir);
		NSDirectory::CreateDirectory(saveDir);
		std::string error;
		ASSERT_TRUE(ConvertTo(edited, xlsb, openDir, error)) << error;
		if (binary)
		{
			const std::wstring unpackedXlsb = work + FILE_SEPARATOR_STR L"book";
			ASSERT_TRUE(Unpack(xlsb, unpackedXlsb, error)) << error;
			*binary = ReadFileBytes(unpackedXlsb + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR L"sheet1.bin");
		}
		ASSERT_TRUE(ConvertTo(xlsb, xlsx, saveDir, error)) << error;
		ASSERT_TRUE(Unpack(xlsx, unpacked, error)) << error;
		sheet = ReadFileBytes(unpacked + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR L"sheet1.xml");
	}

	// Little-endian unsigned value of 4 bytes; bytes past the end read as 0.
	uint32_t Le32(const std::string& bytes, size_t at)
	{
		uint32_t value = 0;
		for (size_t i = 4; i-- > 0;)
			value = (value << 8) | (at + i < bytes.size() ? static_cast<unsigned char>(bytes[at + i]) : 0u);
		return value;
	}

	// The body of the formula record in sheet1.bin for a cell of row 2 (its column counts from 0), or "" if there is none.
	std::string Row2Formula(const std::string& binary, uint32_t column)
	{
		// ids and sizes have 7 bits per byte, the high bit says that another byte follows
		size_t at = 0;
		auto varint = [&](int maxBytes)
		{
			uint32_t value = 0;
			for (int i = 0; i < maxBytes && at < binary.size(); ++i)
			{
				const unsigned char byte = binary[at++];
				value |= (byte & 0x7Fu) << (7 * i);
				if (!(byte & 0x80))
					break;
			}
			return value;
		};
		const uint32_t rowHdr = 0, fmlaString = 8, fmlaError = 11;
		uint32_t row = 0;
		while (at < binary.size())
		{
			const uint32_t id = varint(2);
			const uint32_t size = varint(4);
			if (at + size > binary.size())
				break;
			if (id == rowHdr)
				row = Le32(binary, at);
			else if (id >= fmlaString && id <= fmlaError && row == 1 && Le32(binary, at) == column)
				return binary.substr(at, size);
			at += size;
		}
		return std::string();
	}

	// The <c> element with this reference, up to its </c>.
	std::string Cell(const std::string& sheet, const std::string& ref)
	{
		const size_t begin = sheet.find("<c r=\"" + ref + "\"");
		if (begin == std::string::npos)
			return std::string();
		const size_t tagEnd = sheet.find('>', begin);
		if (tagEnd == std::string::npos || sheet[tagEnd - 1] == '/')
			return sheet.substr(begin, tagEnd - begin);
		return sheet.substr(begin, sheet.find("</c>", begin) - begin);
	}
	// The cell has a type. Its <f> can have a t attribute of its own.
	bool HasType(const std::string& cell)
	{
		return cell.substr(0, cell.find('>')).find(" t=\"") != std::string::npos;
	}
	void ExpectNumber(const std::string& sheet, const std::string& ref, const std::string& value)
	{
		const std::string cell = Cell(sheet, ref);
		EXPECT_NE(std::string::npos, cell.find("<v>" + value + "</v>")) << ref << ": " << cell;
		EXPECT_FALSE(HasType(cell)) << ref << ": " << cell;
	}
	void ExpectText(const std::string& sheet, const std::string& ref, const std::string& value)
	{
		const std::string cell = Cell(sheet, ref);
		EXPECT_NE(std::string::npos, cell.find(value)) << ref << ": " << cell;
		EXPECT_TRUE(HasType(cell)) << ref << ": " << cell;
	}
	void ExpectFormula(const std::string& sheet, const std::string& ref, const std::string& formula)
	{
		const std::string cell = Cell(sheet, ref);
		EXPECT_NE(std::string::npos, cell.find(">" + formula + "</f>")) << ref << ": " << cell;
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

TEST(XlsxDateCells, XlsbCountsFrom1900)
{
	std::string sheet;
	RoundTripXlsb("<c r=\"A2\" t=\"d\"><v>2024-01-15</v></c><c r=\"B2\" t=\"d\"><v>1900-01-01</v></c>"
				  "<c r=\"C2\" t=\"d\"><v>2024-01-15T08:00:00+02:00</v></c><c r=\"D2\" t=\"d\"><v>1950-99-01</v></c>"
				  "<c r=\"E2\" t=\"d\"/><c r=\"F2\" t=\"d\"><v>06:00:00.000</v></c>",
				  false, sheet);
	ExpectNumber(sheet, "A2", "45306");
	ExpectNumber(sheet, "B2", "1");
	ExpectNumber(sheet, "C2", "45306.25");
	ExpectText(sheet, "D2", "1950-99-01");
	EXPECT_EQ(std::string::npos, Cell(sheet, "E2").find("<v>"));
	ExpectNumber(sheet, "F2", "0.25");
}

TEST(XlsxDateCells, XlsbCountsFrom1904)
{
	std::string sheet;
	RoundTripXlsb("<c r=\"A2\" t=\"d\"><v>2024-01-15</v></c><c r=\"B2\" t=\"d\"><v>1904-01-01</v></c>"
				  "<c r=\"C2\" t=\"d\"><v>1903-12-31</v></c><c r=\"D2\" t=\"d\"><v>06:00:00</v></c>"
				  "<c r=\"E2\" t=\"d\"><f>B1+43842</f><v>2024-01-15</v></c>",
				  true, sheet);
	ExpectNumber(sheet, "A2", "43844");
	ExpectNumber(sheet, "B2", "0");
	ExpectText(sheet, "C2", "1903-12-31");
	ExpectNumber(sheet, "D2", "0.25");
	ExpectNumber(sheet, "E2", "43844");
	ExpectFormula(sheet, "E2", "B1+43842");
}

TEST(XlsxDateCells, XlsbKeepsDatesWithFormulas)
{
	std::string sheet, binary;
	// A2 and B2: normal formulas. C2 and D2: a shared formula. E2 to G2: an array formula, only its first cell has an <f>.
	RoundTripXlsb("<c r=\"A2\" t=\"d\"><f>A1+45305</f><v>2024-01-15</v></c><c r=\"B2\" t=\"d\"><f>B1</f><v>2024-02-30</v></c>"
				  "<c r=\"C2\" t=\"d\"><f t=\"shared\" ref=\"C2:D2\" si=\"0\">C1+45303</f><v>2024-01-15</v></c>"
				  "<c r=\"D2\" t=\"d\"><f t=\"shared\" si=\"0\"/><v>2024-01-16</v></c>"
				  "<c r=\"E2\" t=\"d\"><f t=\"array\" ref=\"E2:G2\">SUM(A1:B1)</f><v>2024-01-17</v></c>"
				  "<c r=\"F2\" t=\"d\"><v>2024-01-18</v></c><c r=\"G2\" t=\"d\"><v>2024-13-01</v></c>",
				  false, sheet, &binary);
	ExpectNumber(sheet, "A2", "45306");
	ExpectFormula(sheet, "A2", "A1+45305");
	ExpectText(sheet, "B2", "2024-02-30");
	ExpectFormula(sheet, "B2", "B1");
	ExpectNumber(sheet, "C2", "45306");
	ExpectFormula(sheet, "C2", "C1+45303");
	ExpectNumber(sheet, "D2", "45307");
	EXPECT_NE(std::string::npos, Cell(sheet, "D2").find("<f t=\"shared\"")) << Cell(sheet, "D2");
	ExpectNumber(sheet, "E2", "45308");
	ExpectFormula(sheet, "E2", "SUM(A1:B1)");
	ExpectNumber(sheet, "F2", "45309");
	ExpectText(sheet, "G2", "2024-13-01");
	// F2 and G2 are linked to E2, the first cell of the array: their formula is only a reference to it (PtgExp). The XLSB
	// reader leaves that out, so the XLSB itself is checked.
	const std::string toE2("\x05\0\0\0" "\x01\x01\0\0\0" "\x04\0\0\0" "\x04\0\0\0", 17);
	for (uint32_t column : {5u, 6u})
	{
		const std::string formula = Row2Formula(binary, column);
		ASSERT_GT(formula.size(), toE2.size()) << "no formula in column " << column;
		EXPECT_EQ(formula.substr(formula.size() - toE2.size()), toE2) << "column " << column;
	}
}

TEST(XlsxDateCells, XlsbKeepsEmptyTypedNumbersEmpty)
{
	std::string sheet;
	RoundTripXlsb("<c r=\"A2\" t=\"n\"><v>4.5</v></c><c r=\"B2\" t=\"n\"/><c r=\"C2\" t=\"n\"><f>A2+1</f></c>", false, sheet);
	ExpectNumber(sheet, "A2", "4.5");
	EXPECT_EQ(std::string::npos, Cell(sheet, "B2").find("<v>")) << Cell(sheet, "B2");
	ExpectFormula(sheet, "C2", "A2+1");
}
