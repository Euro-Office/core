/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// Cells without a t attribute whose value is text, e.g. <c><v>где</v></c>. The xlsb writer guesses the type of such
// a cell and took a value for an integer when every character, cut to 8 bits, was a digit. That let letters such as
// U+0130 (İ), U+0433 (г) or U+0633 (س) pass as '0'..'9': std::stoi then threw and the conversion stopped, or it
// parsed the leading digits of "10б" and stored 10. Only the ASCII digits count now; other text stays text.
// The xls writer used the same check and aborted the same way.

#include "common.h"

#include "../../src/dylib/x2t.h"
#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"

#include <gtest/gtest.h>

#if !defined(_WIN32)
#include <unistd.h>
#endif

#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>
#include <vector>

namespace
{
	const std::wstring kSimple =
		L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2xlsb" FILE_SEPARATOR_STR L"simple1.xlsx";
	const std::wstring kSheetXml = L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR L"sheet1.xml";

	// UTF-8 of the test texts (written as bytes so the source encoding does not matter).
	const std::string kIDot = "\xC4\xB0";                           // U+0130, low byte 0x30
	const std::string kGde = "\xD0\xB3" "\xD0\xB4" "\xD0\xB5";      // U+0433 U+0434 U+0435, low bytes 0x33-0x35
	const std::string kSir = "\xD8\xB3" "\xD8\xB1";                 // U+0633 U+0631, low bytes 0x33 0x31
	const std::string k10b = "10" "\xD0\xB1";                       // "10" + U+0431
	const std::string k12a = "12" "\xD0\xB0";                       // "12" + U+0430

	// Text without any ASCII digit: std::stoi threw, the conversion aborted.
	std::string LettersRow()
	{
		return "<sheetData><row r=\"1\">"
			   "<c r=\"A1\"><v>" + kIDot + "</v></c>"
			   "<c r=\"B1\"><v>" + kGde + "</v></c>"
			   "<c r=\"C1\"><v>" + kSir + "</v></c>"
			   "<c r=\"D1\"><f>\"" + kGde + "\"</f><v>" + kGde + "</v></c>"
			   "<c r=\"E1\"><v>7</v></c>"
			   "</row></sheetData>";
	}

	// Text that starts with ASCII digits: std::stoi stopped at the letter and the cell became a number.
	std::string DigitsFirstRow()
	{
		return "<sheetData><row r=\"1\">"
			   "<c r=\"A1\"><v>" + k10b + "</v></c>"
			   "<c r=\"B1\"><v>" + k12a + "</v></c>"
			   "<c r=\"C1\"><v>10x</v></c>"
			   "<c r=\"D1\"><v>123</v></c>"
			   "<c r=\"E1\"><v>1234567890</v></c>"
			   "</row></sheetData>";
	}

	std::string ReadAll(const std::wstring& path)
	{
		std::ifstream file(std::filesystem::path(path), std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
	}

	struct Cell
	{
		bool found = false;
		std::string type;     // the t attribute, "" when there is none
		std::string value;    // the text of <v> (or of an inline string's <t>), "" when there is none
		bool formula = false; // has an <f> element
	};

	struct Sheet
	{
		std::string sheet;
		std::vector<std::string> strings; // the shared strings, as plain text

		Cell Get(const std::string& ref) const
		{
			Cell cell;
			const std::regex re("<c r=\"" + ref + "\"([^>]*?)(/>|>([\\s\\S]*?)</c>)");
			std::smatch m;
			if (!std::regex_search(sheet, m, re))
				return cell;
			cell.found = true;
			const std::string attrs = m[1].str();
			std::smatch t;
			if (std::regex_search(attrs, t, std::regex(" t=\"([^\"]*)\"")))
				cell.type = t[1].str();
			const std::string body = m[3].str();
			std::smatch v;
			if (std::regex_search(body, v, std::regex("<v[^>]*>([^<]*)</v>")))
				cell.value = v[1].str();
			else if (std::regex_search(body, v, std::regex("<is>[\\s\\S]*?<t[^>]*>([^<]*)</t>")))
				cell.value = v[1].str();
			cell.formula = body.find("<f") != std::string::npos;
			return cell;
		}
		// The text a string cell shows.
		std::string Text(const std::string& ref) const
		{
			const Cell cell = Get(ref);
			if (cell.type == "s")
			{
				const size_t index = std::stoul(cell.value);
				return index < strings.size() ? strings[index] : "<no shared string " + cell.value + ">";
			}
			return cell.value;
		}
	};

	bool Read(const std::wstring& xlsx, Sheet& result)
	{
		const std::wstring dir = GetWorkDir() + FILE_SEPARATOR_STR + L"unpacked";
		std::string error;
		if (!Unpack(xlsx, dir, error))
		{
			ADD_FAILURE() << error;
			return false;
		}
		result.sheet = ReadAll(dir + FILE_SEPARATOR_STR + kSheetXml);
		const std::string shared = ReadAll(dir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"sharedStrings.xml");
		const std::regex si("<si>([\\s\\S]*?)</si>");
		const std::regex text("<t[^>]*>([^<]*)</t>");
		for (std::sregex_iterator it(shared.begin(), shared.end(), si), end; it != end; ++it)
		{
			const std::string item = (*it)[1].str();
			std::string plain;
			for (std::sregex_iterator jt(item.begin(), item.end(), text); jt != end; ++jt)
				plain += (*jt)[1].str();
			result.strings.push_back(plain);
		}
		return !result.sheet.empty();
	}

	// xlsx (simple1.xlsx with `row` as its sheet data) -> xlsb -> xlsx. The xlsx -> xlsb leg runs in a death-test
	// child with a time limit: it aborted on these cells, which must fail this test, not the whole suite.
	void ThroughXlsb(const std::string& row, Sheet& result)
	{
#if GTEST_HAS_DEATH_TEST && !defined(_WIN32)
		std::wstring source;
		ASSERT_TRUE(EditXlsxPart(kSimple, kSheetXml, "<sheetData>[\\s\\S]*</sheetData>|<sheetData/>", row, source));
		const std::wstring toXlsbDir = GetWorkDir();
		const std::wstring xlsb = toXlsbDir + FILE_SEPARATOR_STR + L"source.xlsb";
		ASSERT_EXIT(
			{
				alarm(30);
				std::string childError;
				_exit(ConvertTo(source, xlsb, toXlsbDir, childError) ? 0 : 1);
			},
			::testing::ExitedWithCode(0), "");
		const std::wstring toXlsxDir = GetWorkDir();
		const std::wstring xlsx = toXlsxDir + FILE_SEPARATOR_STR + L"result.xlsx";
		std::string error;
		ASSERT_TRUE(ConvertTo(xlsb, xlsx, toXlsxDir, error)) << error;
		ASSERT_TRUE(Read(xlsx, result));
#else
		GTEST_SKIP() << "needs death tests";
#endif
	}

	// Convert in command-line mode, the only mode that writes XLS (as in xls_export.cpp): X2T_Convert(3, {"", from,
	// to}) detects the formats from the file extensions.
	int ConvertCmdLine(const std::wstring& from, const std::wstring& to)
	{
#if defined(_WIN32) || defined(_WIN64)
		x2tchar* args[3] = {(x2tchar*)L"", (x2tchar*)from.c_str(), (x2tchar*)to.c_str()};
		return X2T_Convert(3, args);
#else
		std::string nfrom = std::filesystem::path(from).string();
		std::string nto = std::filesystem::path(to).string();
		x2tchar* args[3] = {(x2tchar*)"", (x2tchar*)nfrom.c_str(), (x2tchar*)nto.c_str()};
		return X2T_Convert(3, args);
#endif
	}

	// xlsx (simple1.xlsx with `row` as its sheet data) -> xls -> xlsx, the xlsx -> xls leg in a death-test child as
	// in ThroughXlsb.
	void ThroughXls(const std::string& row, Sheet& result)
	{
#if GTEST_HAS_DEATH_TEST && !defined(_WIN32)
		std::wstring source;
		ASSERT_TRUE(EditXlsxPart(kSimple, kSheetXml, "<sheetData>[\\s\\S]*</sheetData>|<sheetData/>", row, source));
		const std::wstring workDir = GetWorkDir();
		const std::wstring xls = workDir + FILE_SEPARATOR_STR + L"source.xls";
		ASSERT_EXIT(
			{
				alarm(30);
				_exit(ConvertCmdLine(source, xls) == 0 ? 0 : 1);
			},
			::testing::ExitedWithCode(0), "");
		const std::wstring xlsx = workDir + FILE_SEPARATOR_STR + L"result.xlsx";
		const int code = ConvertCmdLine(xls, xlsx);
		ASSERT_EQ(0, code) << "reading the XLS back: x2t returned " << code;
		ASSERT_TRUE(Read(xlsx, result));
#else
		GTEST_SKIP() << "needs death tests";
#endif
	}

	// A number cell with the value `expected`.
	void ExpectNumber(const Sheet& sheet, const std::string& ref, double expected)
	{
		const Cell cell = sheet.Get(ref);
		ASSERT_TRUE(cell.found) << ref << " missing:\n" << sheet.sheet;
		EXPECT_TRUE(cell.type.empty() || cell.type == "n") << ref << " has type " << cell.type;
		ASSERT_FALSE(cell.value.empty()) << ref << " has no value";
		EXPECT_NEAR(expected, std::stod(cell.value), 1e-9) << ref << " = " << cell.value;
	}

	// A string cell that shows `expected`.
	void ExpectText(const Sheet& sheet, const std::string& ref, const std::string& expected)
	{
		const Cell cell = sheet.Get(ref);
		ASSERT_TRUE(cell.found) << ref << " missing:\n" << sheet.sheet;
		EXPECT_TRUE(cell.type == "s" || cell.type == "str" || cell.type == "inlineStr") << ref << " has type " << cell.type;
		EXPECT_EQ(expected, sheet.Text(ref)) << ref;
	}
}

TEST(XlsxUntypedCellText, ConvertsLettersThatLookLikeDigitsToXlsb)
{
	Sheet sheet;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(LettersRow(), sheet));
	if (IsSkipped())
		return;
	ExpectText(sheet, "A1", kIDot);
	ExpectText(sheet, "B1", kGde);
	ExpectText(sheet, "C1", kSir);
	ExpectText(sheet, "D1", kGde);
	EXPECT_TRUE(sheet.Get("D1").formula) << "D1 lost its formula";
	ExpectNumber(sheet, "E1", 7);
}

TEST(XlsxUntypedCellText, KeepsTextThatStartsWithDigitsInXlsb)
{
	Sheet sheet;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(DigitsFirstRow(), sheet));
	if (IsSkipped())
		return;
	ExpectText(sheet, "A1", k10b);
	ExpectText(sheet, "B1", k12a);
	ExpectText(sheet, "C1", "10x");
	ExpectNumber(sheet, "D1", 123);
	ExpectNumber(sheet, "E1", 1234567890);
}

// The xls writer does not keep text cells that are not shared strings (also not t="str" cells without a formula, the
// same without this fix), so only the end of the abort, the formula and the number are checked here.
TEST(XlsxUntypedCellText, ConvertsLettersThatLookLikeDigitsToXls)
{
	Sheet sheet;
	ASSERT_NO_FATAL_FAILURE(ThroughXls(LettersRow(), sheet));
	if (IsSkipped())
		return;
	ASSERT_TRUE(sheet.Get("D1").found) << "D1 missing:\n" << sheet.sheet;
	EXPECT_TRUE(sheet.Get("D1").formula) << "D1 lost its formula";
	ExpectNumber(sheet, "E1", 7);
}
