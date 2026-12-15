/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> xlsb -> xlsx: thresholds of colour scales, data bars and icon sets that are given by a formula
// (<cfvo type="formula">). Reading them back from xlsb kept the number field (0) next to the formula, so the sheet
// rule came out as val="0.000000"; in the x14 extension the formula was not read at all.
// Array constants of these formulas and of the rule formulas keep their values in extra data after the tokens; a
// defined name or sheet reference next to an array made the reader take that data for revision entries.

#include "common.h"

#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>

namespace
{
	const std::wstring kSimple =
		L"ExampleFiles" FILE_SEPARATOR_STR L"xlsb2xlsx" FILE_SEPARATOR_STR L"simple1.xlsx";
	const std::wstring kSheetXml = L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR L"sheet1.xml";

	// A data bar on A1:C1 and an icon set on A2:C2, each with one threshold given by a formula.
	const std::string kX14ExtLst =
		"<extLst><ext uri=\"{78C0D931-6437-407d-A8EE-F0AAD7539E65}\" "
		"xmlns:x14=\"http://schemas.microsoft.com/office/spreadsheetml/2009/9/main\"><x14:conditionalFormattings>"
		"<x14:conditionalFormatting xmlns:xm=\"http://schemas.microsoft.com/office/excel/2006/main\">"
		"<x14:cfRule type=\"dataBar\" priority=\"1\" id=\"{00000000-0000-0000-0000-000000000001}\">"
		"<x14:dataBar minLength=\"0\" maxLength=\"100\" gradient=\"0\">"
		"<x14:cfvo type=\"formula\"><xm:f>$E$1</xm:f></x14:cfvo><x14:cfvo type=\"autoMax\"/>"
		"<x14:fillColor rgb=\"FF638EC6\"/><x14:negativeFillColor rgb=\"FFFF0000\"/><x14:axisColor rgb=\"FF000000\"/>"
		"</x14:dataBar></x14:cfRule><xm:sqref>A1:C1</xm:sqref></x14:conditionalFormatting>"
		"<x14:conditionalFormatting xmlns:xm=\"http://schemas.microsoft.com/office/excel/2006/main\">"
		"<x14:cfRule type=\"iconSet\" priority=\"2\" id=\"{00000000-0000-0000-0000-000000000002}\">"
		"<x14:iconSet iconSet=\"3Triangles\"><x14:cfvo type=\"percent\"><xm:f>0</xm:f></x14:cfvo>"
		"<x14:cfvo type=\"formula\"><xm:f>SUM($E$1:$E$2)/2</xm:f></x14:cfvo><x14:cfvo type=\"num\"><xm:f>5</xm:f></x14:cfvo>"
		"</x14:iconSet></x14:cfRule><xm:sqref>A2:C2</xm:sqref></x14:conditionalFormatting>"
		"</x14:conditionalFormattings></ext></extLst>";

	// A colour scale on A1:C1 whose lower threshold is a formula.
	const std::string kColorScale =
		"<conditionalFormatting sqref=\"A1:C1\"><cfRule type=\"colorScale\" priority=\"1\"><colorScale>"
		"<cfvo type=\"formula\" val=\"$E$1\"/><cfvo type=\"max\"/><color rgb=\"FFF8696B\"/><color rgb=\"FF63BE7B\"/>"
		"</colorScale></cfRule></conditionalFormatting>";

	// Defined name and sheet reference (to the fixture sheet, its name written as UTF-8 bytes) next to array constants:
	// two expression rules, a "between" rule with two formulas, and a colour scale with two formula thresholds. The
	// arrays are square, so the test does not depend on how rows and columns of an array are read.
	const std::string kSheetRef = "\xD0\x9B\xD0\xB8\xD1\x81\xD1\x82" "1!$E$1";
	const std::string kWithArrays =
		"<conditionalFormatting sqref=\"B1:B5\"><cfRule type=\"expression\" priority=\"1\">"
		"<formula>AND(B1&lt;&gt;Lim,OR(B1={5,6;7,8}))</formula></cfRule></conditionalFormatting>"
		"<conditionalFormatting sqref=\"C1:C5\"><cfRule type=\"expression\" priority=\"2\">"
		"<formula>AND(C1&lt;&gt;" + kSheetRef + ",OR(C1={5,6;7,8}))</formula></cfRule></conditionalFormatting>"
		"<conditionalFormatting sqref=\"D1:D5\"><cfRule type=\"cellIs\" priority=\"3\" operator=\"between\">"
		"<formula>Lim+SUM({1,2;3,4})</formula><formula>" + kSheetRef + "+INDEX({10,20;30,40},1,2)</formula></cfRule>"
		"</conditionalFormatting>"
		"<conditionalFormatting sqref=\"F1:F5\"><cfRule type=\"colorScale\" priority=\"4\"><colorScale>"
		"<cfvo type=\"formula\" val=\"INDEX({1,2;3,4},1,2)+Lim\"/><cfvo type=\"formula\" val=\"" + kSheetRef +
		"+SUM({10,20;30,40})\"/><color rgb=\"FFF8696B\"/><color rgb=\"FF63BE7B\"/></colorScale></cfRule>"
		"</conditionalFormatting>";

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

	// `source` with its sheet changed by `edit`, converted to xlsb and back; returns the sheet.
	bool RoundTrip(const std::function<std::string(const std::string&)>& edit, std::string& sheet,
				   const std::wstring& source = kSimple)
	{
		std::wstring edited;
		if (!TransformXlsxPart(source, L"xl/worksheets/sheet1.xml", edit, edited))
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

	// Inserts `what` before `anchor`; returns the XML unchanged when the anchor is missing.
	std::string InsertBefore(const std::string& xml, const std::string& anchor, const std::string& what)
	{
		const size_t pos = xml.rfind(anchor);
		if (pos == std::string::npos)
			return xml;
		return xml.substr(0, pos) + what + xml.substr(pos);
	}

	// The <conditionalFormatting> element whose sqref is `sqref`, or "" if there is none.
	std::string Formatting(const std::string& sheet, const std::string& sqref)
	{
		const size_t at = sheet.find("<conditionalFormatting sqref=\"" + sqref + "\"");
		if (at == std::string::npos)
			return "";
		const size_t end = sheet.find("</conditionalFormatting>", at);
		return end == std::string::npos ? "" : sheet.substr(at, end - at);
	}
}

TEST(XlsbCfvoFormula, KeepsFormulaThresholdsOfX14Rules)
{
	std::string sheet;
	ASSERT_TRUE(RoundTrip(
		[](const std::string& xml)
		{
			if (xml.find("<extLst>") != std::string::npos)
				return xml;
			return InsertBefore(xml, "</worksheet>", kX14ExtLst);
		},
		sheet));

	EXPECT_EQ(1u, Count(sheet, "<x14:cfvo type=\"formula\"><xm:f>$E$1</xm:f></x14:cfvo>"));
	EXPECT_EQ(1u, Count(sheet, "<x14:cfvo type=\"formula\"><xm:f>SUM($E$1:$E$2)/2</xm:f></x14:cfvo>"));
	EXPECT_EQ(0u, Count(sheet, "<x14:cfvo type=\"formula\"><xm:f>0"));
	EXPECT_EQ(1u, Count(sheet, "<x14:cfvo type=\"percent\"><xm:f>0.000000</xm:f></x14:cfvo>"));
	EXPECT_EQ(1u, Count(sheet, "<x14:cfvo type=\"num\"><xm:f>5.000000</xm:f></x14:cfvo>"));
	EXPECT_EQ(1u, Count(sheet, "<xm:sqref>A1:C1</xm:sqref>"));
	EXPECT_EQ(1u, Count(sheet, "<xm:sqref>A2:C2</xm:sqref>"));
}

TEST(XlsbCfvoFormula, KeepsFormulaThresholdOfAColorScale)
{
	std::string sheet;
	ASSERT_TRUE(RoundTrip(
		[](const std::string& xml)
		{
			if (xml.find("<conditionalFormatting") != std::string::npos)
				return xml;
			return InsertBefore(xml, "<printOptions", kColorScale);
		},
		sheet));

	EXPECT_EQ(1u, Count(sheet, "<cfvo type=\"formula\" val=\"$E$1\""));
	EXPECT_EQ(0u, Count(sheet, "<cfvo type=\"formula\" val=\"0"));
}

TEST(XlsbCfvoFormula, KeepsNamesNextToArrayConstants)
{
	std::wstring withName;
	ASSERT_TRUE(TransformXlsxPart(kSimple, L"xl/workbook.xml",
								  [](const std::string& xml)
								  {
									  return InsertBefore(xml, "<calcPr",
														  "<definedNames><definedName name=\"Lim\">3</definedName>"
														  "</definedNames>");
								  },
								  withName));
	std::string sheet;
	ASSERT_TRUE(RoundTrip(
		[](const std::string& xml)
		{
			if (xml.find("<conditionalFormatting") != std::string::npos)
				return xml;
			return InsertBefore(xml, "<printOptions", kWithArrays);
		},
		sheet, withName));

	const std::string name = Formatting(sheet, "B1:B5");
	EXPECT_NE(std::string::npos, name.find("<formula>AND(B1&lt;&gt;Lim,OR(B1={5,6;7,8}))</formula>")) << sheet;

	const std::string reference = Formatting(sheet, "C1:C5");
	EXPECT_NE(std::string::npos, reference.find("$E$1,OR(C1={5,6;7,8}))</formula>")) << reference;

	const std::string between = Formatting(sheet, "D1:D5");
	EXPECT_NE(std::string::npos, between.find("<formula>Lim+SUM({1,2;3,4})</formula>")) << between;
	EXPECT_NE(std::string::npos, between.find("$E$1+INDEX({10,20;30,40},1,2)</formula>")) << between;

	const std::string scale = Formatting(sheet, "F1:F5");
	EXPECT_NE(std::string::npos, scale.find("<cfvo type=\"formula\" val=\"INDEX({1,2;3,4},1,2)+Lim\"")) << scale;
	EXPECT_NE(std::string::npos, scale.find("$E$1+SUM({10,20;30,40})\"")) << scale;
}
