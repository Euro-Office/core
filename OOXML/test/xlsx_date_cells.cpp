/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// Cells with an ISO 8601 date as value (t="d") through Editor.bin and through xlsb back to xlsx: both have no date type
// and get the serial number, which depends on the date system of the workbook (workbookPr/@date1904), or the text when
// there is no such date. The xlsb writer had no record for such a cell: it dropped it, and aborted with a formula.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"
#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>
#if !defined(_WIN32)
#include <unistd.h>
#endif

#include <regex>
#include <string>
#include <vector>

namespace
{
	const std::wstring kFmla = L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2xlsb" FILE_SEPARATOR_STR L"fmla.xlsx";

	// The fixture with the cells in row 2.
	void MakeSource(const std::string& cells, bool date1904, std::wstring& edited)
	{
		ASSERT_TRUE(EditXlsxPart(kFmla, L"xl/worksheets/sheet1.xml", "<c r=\"F2\"><v>4</v></c>", cells, edited));
		if (date1904)
		{
			const std::wstring source = edited;
			ASSERT_TRUE(EditXlsxPart(source, L"xl/workbook.xml", "<workbookPr ", "<workbookPr date1904=\"1\" ", edited));
		}
	}

	// Puts the cells into row 2 of the fixture and returns xl/worksheets/sheet1.xml after the round trip.
	void RoundTrip(const std::string& cells, bool date1904, std::string& sheet)
	{
		std::wstring edited;
		ASSERT_NO_FATAL_FAILURE(MakeSource(cells, date1904, edited));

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

namespace
{
	// The fixture with the cells in row 2, xlsx -> xlsb -> xlsx: xl/worksheets/sheet1.xml and the shared strings.
	// The first leg runs in a child process, as it aborted before.
	void ThroughXlsb(const std::string& cells, bool date1904, std::string& sheet, std::vector<std::string>& strings)
	{
#if GTEST_HAS_DEATH_TEST && !defined(_WIN32)
		std::wstring source;
		ASSERT_NO_FATAL_FAILURE(MakeSource(cells, date1904, source));
		const std::wstring work = GetWorkDir();
		const std::wstring xlsb = work + FILE_SEPARATOR_STR L"source.xlsb";
		const std::wstring xlsx = work + FILE_SEPARATOR_STR L"result.xlsx";
		const std::wstring unpacked = work + FILE_SEPARATOR_STR L"result";
		const std::wstring toXlsbDir = work + FILE_SEPARATOR_STR L"toxlsb";
		const std::wstring toXlsxDir = work + FILE_SEPARATOR_STR L"toxlsx";
		NSDirectory::CreateDirectory(toXlsbDir);
		NSDirectory::CreateDirectory(toXlsxDir);
		ASSERT_EXIT(
			{
				alarm(30);
				std::string childError;
				_exit(ConvertTo(source, xlsb, toXlsbDir, childError) ? 0 : 1);
			},
			::testing::ExitedWithCode(0), "");
		std::string error;
		ASSERT_TRUE(ConvertTo(xlsb, xlsx, toXlsxDir, error)) << error;
		ASSERT_TRUE(Unpack(xlsx, unpacked, error)) << error;
		const std::wstring xl = unpacked + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR;
		sheet = ReadFileBytes(xl + L"worksheets" FILE_SEPARATOR_STR L"sheet1.xml");
		const std::string shared = ReadFileBytes(xl + L"sharedStrings.xml");
		const std::regex item("<si>([\\s\\S]*?)</si>");
		const std::regex text("<t[^>]*>([^<]*)</t>");
		for (std::sregex_iterator it(shared.begin(), shared.end(), item), end; it != end; ++it)
		{
			const std::string si = (*it)[1].str();
			std::string plain;
			for (std::sregex_iterator jt(si.begin(), si.end(), text); jt != end; ++jt)
				plain += (*jt)[1].str();
			strings.push_back(plain);
		}
#else
		GTEST_SKIP() << "needs death tests";
#endif
	}

	// The start tag of the cell with this reference and the text of its <v>, or of the <t> of its inline string
	// (<is><t>...</t></is>); "" when it has neither.
	bool CellParts(const std::string& sheet, const std::string& ref, std::string& tag, std::string& value)
	{
		const size_t begin = sheet.find("<c r=\"" + ref + "\"");
		if (begin == std::string::npos)
			return false;
		const size_t tagEnd = sheet.find('>', begin);
		tag = sheet.substr(begin, tagEnd + 1 - begin);
		value.clear();
		if (sheet[tagEnd - 1] == '/')
			return true;
		const size_t end = sheet.find("</c>", tagEnd);
		const size_t v = sheet.find("<v", tagEnd);
		const size_t is = sheet.find("<is>", tagEnd);
		if (v < end)
		{
			const size_t start = sheet.find('>', v) + 1;
			value = sheet.substr(start, sheet.find("</v>", start) - start);
		}
		else if (is < end)
		{
			const size_t t = sheet.find("<t", is);
			if (t < end)
			{
				const size_t start = sheet.find('>', t) + 1;
				value = sheet.substr(start, sheet.find("</t>", start) - start);
			}
		}
		return true;
	}
	void ExpectXlsbNumber(const std::string& sheet, const std::string& ref, double expected)
	{
		std::string tag, value;
		ASSERT_TRUE(CellParts(sheet, ref, tag, value)) << ref << " missing";
		EXPECT_TRUE(tag.find(" t=\"") == std::string::npos || tag.find(" t=\"n\"") != std::string::npos) << tag;
		ASSERT_FALSE(value.empty()) << ref << " has no value";
		EXPECT_NEAR(expected, std::stod(value), 1e-9) << ref << " = " << value;
	}
	void ExpectXlsbText(const std::string& sheet, const std::vector<std::string>& strings, const std::string& ref,
						const std::string& expected)
	{
		std::string tag, value;
		ASSERT_TRUE(CellParts(sheet, ref, tag, value)) << ref << " missing";
		if (tag.find(" t=\"s\"") != std::string::npos)
		{
			const size_t index = std::stoul(value);
			ASSERT_LT(index, strings.size()) << tag;
			EXPECT_EQ(expected, strings[index]) << ref;
		}
		else
		{
			EXPECT_NE(std::string::npos, tag.find(" t=\"")) << tag;
			EXPECT_EQ(expected, value) << ref;
		}
	}

	const char* const kXlsbCells =
		"<c r=\"A2\" t=\"d\"><v>2024-01-15</v></c><c r=\"B2\" t=\"d\"><v>2024-01-15T12:00:00</v></c>"
		"<c r=\"C2\" t=\"d\"><v>not a date</v></c><c r=\"D2\" t=\"d\"><f>DATE(2024,1,15)</f><v>2024-01-15</v></c>"
		"<c r=\"E2\" t=\"d\"/><c r=\"F2\" t=\"d\"><v>1900-01-31</v></c><c r=\"G2\" t=\"d\"><v>06:00:00</v></c>"
		"<c r=\"H2\" t=\"d\"><v>01:34:00.00000000000154875</v></c><c r=\"I2\"><v>7</v></c>";
}

TEST(XlsxDateCells, XlsbCountFrom1900)
{
	std::string sheet;
	std::vector<std::string> strings;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(kXlsbCells, false, sheet, strings));
	if (IsSkipped())
		return;
	ExpectXlsbNumber(sheet, "A2", 45306);
	ExpectXlsbNumber(sheet, "B2", 45306.5);
	ExpectXlsbText(sheet, strings, "C2", "not a date");
	ExpectXlsbNumber(sheet, "D2", 45306);
	EXPECT_NE(std::string::npos, sheet.find("DATE(2024,1,15)")) << "D2 lost its formula";
	std::string tag, value;
	ASSERT_TRUE(CellParts(sheet, "E2", tag, value)) << "E2 missing";
	EXPECT_TRUE(value.empty()) << "E2 = " << value;
	ExpectXlsbNumber(sheet, "F2", 31); // Excel counts 1900-02-29, so January has the same numbers either way
	ExpectXlsbNumber(sheet, "G2", 0.25);
	ExpectXlsbNumber(sheet, "H2", 94.0 / 1440); // a time of day alone, as Excel writes it
	ExpectXlsbNumber(sheet, "I2", 7);
}

TEST(XlsxDateCells, XlsbCountFrom1904)
{
	std::string sheet;
	std::vector<std::string> strings;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(kXlsbCells, true, sheet, strings));
	if (IsSkipped())
		return;
	ExpectXlsbNumber(sheet, "A2", 43844);
	ExpectXlsbNumber(sheet, "D2", 43844);
	ExpectXlsbText(sheet, strings, "F2", "1900-01-31");
	// a time has no date to count from
	ExpectXlsbNumber(sheet, "G2", 0.25);
	ExpectXlsbNumber(sheet, "H2", 94.0 / 1440);
}
