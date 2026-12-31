/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> xlsb -> xlsx: data validations of a sheet. xlsb stores each one in a BrtDVal record inside BrtBeginDVals and
// BrtEndDVals; reading it back must give the same validations.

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

	const std::string kValidations =
		"<dataValidations count=\"10\">"
		"<dataValidation type=\"whole\" operator=\"lessThan\" showInputMessage=\"1\" promptTitle=\"Limit\""
		" prompt=\"Below ten\" sqref=\"D1:D5\"><formula1>10</formula1></dataValidation>"
		"<dataValidation type=\"list\" allowBlank=\"1\" sqref=\"E1:E5\"><formula1>\"a,b,c\"</formula1></dataValidation>"
		"<dataValidation type=\"custom\" sqref=\"F1:F5\"><formula1>ISNUMBER(F1)</formula1></dataValidation>"
		"<dataValidation type=\"decimal\" sqref=\"G1:G5\"><formula1>1.5</formula1><formula2>2.5</formula2>"
		"</dataValidation>"
		// Array constants keep their values in the extra data after the formula tokens. The sheet reference
		// (to the fixture sheet, its name written as UTF-8 bytes) next to an array has no extra data of its own.
		"<dataValidation type=\"custom\" sqref=\"H1:H5\"><formula1>OR(H1={1,2;3,4})</formula1></dataValidation>"
		"<dataValidation type=\"custom\" sqref=\"I1:I5\"><formula1>"
		"AND(I1&lt;&gt;\xD0\x9B\xD0\xB8\xD1\x81\xD1\x82" "1!$A$1,OR(I1={5,6;7,8}))</formula1></dataValidation>"
		"<dataValidation type=\"whole\" operator=\"between\" sqref=\"J1:J5\"><formula1>INDEX({1,2;3,4},1,2)</formula1>"
		"<formula2>INDEX({10,20;30,40},2,2)</formula2></dataValidation>"
		// One row and one column: xlsb stores the row count before the column count.
		"<dataValidation type=\"custom\" sqref=\"K1:K5\"><formula1>OR(K1={1,2,3})</formula1></dataValidation>"
		"<dataValidation type=\"custom\" sqref=\"L1:L5\"><formula1>OR(L1={1;2;3})</formula1></dataValidation>"
		// A boolean, a string and an error next to a number.
		"<dataValidation type=\"custom\" sqref=\"M1:M5\"><formula1>OR(M1={TRUE,1;\"x\",#N/A})</formula1>"
		"</dataValidation>"
		"</dataValidations>";

	std::string ReadAll(const std::wstring& path)
	{
		std::ifstream file(std::filesystem::path(path), std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
	}

	// The <dataValidation> element whose sqref is `sqref`, or "" if there is none.
	std::string Validation(const std::string& sheet, const std::string& sqref)
	{
		const size_t at = sheet.find("sqref=\"" + sqref + "\"");
		if (at == std::string::npos)
			return "";
		const size_t begin = sheet.rfind("<dataValidation ", at);
		const size_t end = sheet.find("</dataValidation>", at);
		if (begin == std::string::npos || end == std::string::npos)
			return "";
		return sheet.substr(begin, end - begin);
	}

	// The fixture with kValidations added to its sheet, converted to xlsb.
	bool ToXlsb(std::wstring& xlsb)
	{
		std::wstring edited;
		if (!TransformXlsxPart(kSimple, L"xl/worksheets/sheet1.xml",
							   [](const std::string& xml)
							   {
								   const size_t at = xml.find("<printOptions");
								   if (at == std::string::npos)
									   return xml;
								   return xml.substr(0, at) + kValidations + xml.substr(at);
							   },
							   edited))
			return false;

		// One work directory per conversion: x2t unpacks into a fixed folder below it.
		const std::wstring toXlsbDir = GetWorkDir();
		xlsb = toXlsbDir + FILE_SEPARATOR_STR + L"source.xlsb";
		std::string error;
		if (!ConvertTo(edited, xlsb, toXlsbDir, error))
		{
			ADD_FAILURE() << error;
			return false;
		}
		return true;
	}

	// `xlsb` converted to xlsx; returns the sheet.
	bool ToXlsxSheet(const std::wstring& xlsb, std::string& sheet)
	{
		const std::wstring toXlsxDir = GetWorkDir();
		const std::wstring result = toXlsxDir + FILE_SEPARATOR_STR + L"result.xlsx";
		std::string error;
		if (!ConvertTo(xlsb, result, toXlsxDir, error))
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

	// The fixture with kValidations added to its sheet, converted to xlsb and back; returns the sheet.
	bool RoundTrip(std::string& sheet)
	{
		std::wstring xlsb;
		return ToXlsb(xlsb) && ToXlsxSheet(xlsb, sheet);
	}
}

TEST(XlsbDataValidation, KeepsValidationsOnTheWayBack)
{
	std::string sheet;
	ASSERT_TRUE(RoundTrip(sheet));

	const std::string whole = Validation(sheet, "D1:D5");
	EXPECT_NE(std::string::npos, whole.find("type=\"whole\"")) << sheet;
	EXPECT_NE(std::string::npos, whole.find("operator=\"lessThan\"")) << whole;
	EXPECT_NE(std::string::npos, whole.find("prompt=\"Below ten\"")) << whole;
	EXPECT_NE(std::string::npos, whole.find("<formula1>10</formula1>")) << whole;

	const std::string list = Validation(sheet, "E1:E5");
	EXPECT_NE(std::string::npos, list.find("type=\"list\"")) << sheet;
	EXPECT_NE(std::string::npos, list.find("a,b,c")) << list;

	const std::string custom = Validation(sheet, "F1:F5");
	EXPECT_NE(std::string::npos, custom.find("type=\"custom\"")) << sheet;
	EXPECT_NE(std::string::npos, custom.find("<formula1>ISNUMBER(F1)</formula1>")) << custom;

	const std::string decimal = Validation(sheet, "G1:G5");
	EXPECT_NE(std::string::npos, decimal.find("type=\"decimal\"")) << sheet;
	EXPECT_NE(std::string::npos, decimal.find("<formula1>1.5</formula1>")) << decimal;
	EXPECT_NE(std::string::npos, decimal.find("<formula2>2.5</formula2>")) << decimal;
}

TEST(XlsbDataValidation, KeepsArrayConstantsInFormulas)
{
	std::string sheet;
	ASSERT_TRUE(RoundTrip(sheet));

	const std::string array = Validation(sheet, "H1:H5");
	EXPECT_NE(std::string::npos, array.find("<formula1>OR(H1={1,2;3,4})</formula1>")) << sheet;

	const std::string withReference = Validation(sheet, "I1:I5");
	EXPECT_NE(std::string::npos, withReference.find("$A$1")) << withReference;
	EXPECT_NE(std::string::npos, withReference.find("OR(I1={5,6;7,8}))</formula1>")) << withReference;

	const std::string both = Validation(sheet, "J1:J5");
	EXPECT_NE(std::string::npos, both.find("<formula1>INDEX({1,2;3,4},1,2)</formula1>")) << both;
	EXPECT_NE(std::string::npos, both.find("<formula2>INDEX({10,20;30,40},2,2)</formula2>")) << both;
}

TEST(XlsbDataValidation, KeepsTheShapeOfOneRowAndOneColumnArrays)
{
	std::string sheet;
	ASSERT_TRUE(RoundTrip(sheet));

	const std::string row = Validation(sheet, "K1:K5");
	EXPECT_NE(std::string::npos, row.find("<formula1>OR(K1={1,2,3})</formula1>")) << row;

	const std::string column = Validation(sheet, "L1:L5");
	EXPECT_NE(std::string::npos, column.find("<formula1>OR(L1={1;2;3})</formula1>")) << column;
}

TEST(XlsbDataValidation, KeepsBooleansInArrayConstants)
{
	std::string sheet;
	ASSERT_TRUE(RoundTrip(sheet));

	const std::string mixed = Validation(sheet, "M1:M5");
	EXPECT_NE(std::string::npos, mixed.find("OR(M1={TRUE,1;")) << mixed;
	// the quotes of the string may come back escaped
	EXPECT_TRUE(mixed.find(";\"x\",#N/A}") != std::string::npos ||
				mixed.find(";&quot;x&quot;,#N/A}") != std::string::npos) << mixed;
	EXPECT_NE(std::string::npos, mixed.find(",#N/A})</formula1>")) << mixed;
}

TEST(XlsbDataValidation, ReadsNoMoreArrayElementsThanTheRecordHolds)
{
	std::wstring xlsb;
	ASSERT_TRUE(ToXlsb(xlsb));

	// OR(K1={1,2,3}) in xlsb: 1 row, 3 columns, then the numbers (a type byte 0 and a double each), 1 first.
	const std::string counts("\x01\x00\x00\x00\x03\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\xF0\x3F", 17);
	// The same record claiming 1000 rows and 1000 columns.
	const std::string large("\xE8\x03\x00\x00\xE8\x03\x00\x00", 8);
	std::wstring patched;
	bool applied = false;
	ASSERT_TRUE(TransformXlsxPart(xlsb, L"xl/worksheets/sheet1.bin",
								  [&](const std::string& bin)
								  {
									  const size_t at = bin.find(counts);
									  if (at == std::string::npos || bin.find(counts, at + 1) != std::string::npos)
										  return bin;
									  applied = true;
									  return bin.substr(0, at) + large + bin.substr(at + large.size());
								  },
								  patched));
	ASSERT_TRUE(applied) << "the counts of OR(K1={1,2,3}) were not found exactly once in sheet1.bin";
	const std::wstring patchedXlsb = GetWorkDir() + FILE_SEPARATOR_STR + L"patched.xlsb";
	ASSERT_TRUE(NSFile::CFileBinary::Copy(patched, patchedXlsb));

	std::string sheet;
	ASSERT_TRUE(ToXlsxSheet(patchedXlsb, sheet));
	// The record has room for a few dozen elements, not for a million.
	const std::string row = Validation(sheet, "K1:K5");
	EXPECT_NE(std::string::npos, row.find("<formula1>OR(K1={1,2,3,")) << row.substr(0, 300);
	EXPECT_LT(row.size(), 2000u) << row.substr(0, 300);
}
