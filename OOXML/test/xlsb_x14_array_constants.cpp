/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> xlsb -> xlsx: array constants in the formulas of conditional formatting rules in the x14 extension of a
// sheet. In xlsb such a formula keeps the array values after its tokens (cb bytes of extra data). The writer left them
// out, so the arrays came back empty; the reader did not step over them, so the fields after the formula were read
// from the array bytes.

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

	// Symmetric arrays: the result does not depend on the order in which rows and columns are read.
	// Each x14 rule is one record that holds its formulas before its type, operator and priority, so the second rule's
	// operator and priority are only right when the reader steps over the array values of its own formula.
	const std::string kExtLst =
		"<extLst><ext uri=\"{78C0D931-6437-407d-A8EE-F0AAD7539E65}\" "
		"xmlns:x14=\"http://schemas.microsoft.com/office/spreadsheetml/2009/9/main\"><x14:conditionalFormattings>"
		"<x14:conditionalFormatting xmlns:xm=\"http://schemas.microsoft.com/office/excel/2006/main\">"
		"<x14:cfRule type=\"expression\" priority=\"1\" id=\"{00000000-0000-0000-0000-000000000001}\">"
		"<xm:f>OR(A1={21,22;22,21})</xm:f>"
		"<x14:dxf><fill><patternFill><bgColor rgb=\"FFFFFF00\"/></patternFill></fill></x14:dxf></x14:cfRule>"
		"<x14:cfRule type=\"cellIs\" priority=\"2\" operator=\"greaterThan\" "
		"id=\"{00000000-0000-0000-0000-000000000002}\">"
		"<xm:f>INDEX({1,2;2,1},1,2)</xm:f>"
		"<x14:dxf><fill><patternFill><bgColor rgb=\"FF00FF00\"/></patternFill></fill></x14:dxf></x14:cfRule>"
		"<xm:sqref>A1:C3</xm:sqref></x14:conditionalFormatting></x14:conditionalFormattings></ext></extLst>";

	std::string ReadAll(const std::wstring& path)
	{
		std::ifstream file(std::filesystem::path(path), std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
	}

	size_t Count(const std::string& text, const std::string& what)
	{
		size_t count = 0;
		for (size_t pos = text.find(what); pos != std::string::npos; pos = text.find(what, pos + what.size()))
			++count;
		return count;
	}

	// The fixture with kExtLst added to its sheet, converted to xlsb and back; returns the sheet.
	bool RoundTrip(std::string& sheet)
	{
		std::wstring edited;
		if (!TransformXlsxPart(kSimple, L"xl/worksheets/sheet1.xml",
							   [](const std::string& xml)
							   {
								   const size_t end = xml.rfind("</worksheet>");
								   if (end == std::string::npos || xml.find("<extLst>") != std::string::npos)
									   return xml;
								   return xml.substr(0, end) + kExtLst + xml.substr(end);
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

TEST(XlsbX14ArrayConstants, KeepsArraysAndTheRuleAfterThem)
{
	std::string sheet;
	ASSERT_TRUE(RoundTrip(sheet));

	EXPECT_EQ(2u, Count(sheet, "<x14:cfRule "));
	EXPECT_EQ(1u, Count(sheet, "<xm:f>OR(A1={21,22;22,21})</xm:f>"));
	EXPECT_EQ(1u, Count(sheet, "<xm:f>INDEX({1,2;2,1},1,2)</xm:f>"));
	EXPECT_EQ(1u, Count(sheet, "operator=\"greaterThan\""));
	EXPECT_EQ(1u, Count(sheet, "priority=\"2\""));
	EXPECT_EQ(1u, Count(sheet, "<xm:sqref>A1:C3</xm:sqref>"));
}
