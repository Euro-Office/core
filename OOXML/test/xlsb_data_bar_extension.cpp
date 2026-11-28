/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// Data bars as Excel stores them: a sheet rule with the priority and the bar colour, linked to an x14 rule that holds
// the rest (negative bar colours, axis, border). xlsb marks that x14 rule with priority -1 and gives it no bar colour.
// Converting such an xlsb file to xlsx or ods wrote the x14 rule without its data bar, with priority -1 and without
// the link from the sheet rule, so the negative bar colour, the axis and the border were lost.
#include "common.h"

#include "../../Common/OfficeFileFormats.h"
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

	const std::string kId = "{11111111-2222-3333-4444-555555555555}";

	// A data bar as Excel writes it: the sheet rule holds the priority and the bar colour, the x14 rule (no priority,
	// no bar colour) the negative bar, border and axis colours.
	const std::string kSheetRule =
		"<conditionalFormatting sqref=\"A1:C1\"><cfRule type=\"dataBar\" priority=\"1\"><dataBar><cfvo type=\"min\"/>"
		"<cfvo type=\"max\"/><color rgb=\"FF638EC6\"/></dataBar>"
		"<extLst><ext uri=\"{B025F937-C7B1-47D3-B67F-A62EFF666E3E}\" "
		"xmlns:x14=\"http://schemas.microsoft.com/office/spreadsheetml/2009/9/main\">"
		"<x14:id>" + kId + "</x14:id></ext></extLst></cfRule></conditionalFormatting>";
	// The axis colour is none of the default indexed colours, so it keeps its rgb value on every way and the tests
	// can check it (black would come back as the indexed system colour 64).
	const std::string kExtensionRule =
		"<extLst><ext uri=\"{78C0D931-6437-407d-A8EE-F0AAD7539E65}\" "
		"xmlns:x14=\"http://schemas.microsoft.com/office/spreadsheetml/2009/9/main\">"
		"<x14:conditionalFormattings>"
		"<x14:conditionalFormatting xmlns:xm=\"http://schemas.microsoft.com/office/excel/2006/main\">"
		"<x14:cfRule type=\"dataBar\" id=\"" + kId + "\">"
		"<x14:dataBar minLength=\"0\" maxLength=\"100\" border=\"1\" negativeBarColorSameAsPositive=\"0\" "
		"negativeBarBorderColorSameAsPositive=\"0\">"
		"<x14:cfvo type=\"autoMin\"/><x14:cfvo type=\"autoMax\"/><x14:borderColor rgb=\"FF638EC6\"/>"
		"<x14:negativeFillColor rgb=\"FFFF0000\"/><x14:negativeBorderColor rgb=\"FFFF0000\"/>"
		"<x14:axisColor rgb=\"FF123456\"/></x14:dataBar></x14:cfRule>"
		"<xm:sqref>A1:C1</xm:sqref></x14:conditionalFormatting></x14:conditionalFormattings></ext></extLst>";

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

	// Inserts `what` before the last `anchor`; returns the XML unchanged when the anchor is missing.
	std::string InsertBefore(const std::string& xml, const std::string& anchor, const std::string& what)
	{
		const size_t pos = xml.rfind(anchor);
		if (pos == std::string::npos)
			return xml;
		return xml.substr(0, pos) + what + xml.substr(pos);
	}

	std::string AddExcelDataBar(const std::string& xml)
	{
		if (xml.find("<extLst>") != std::string::npos || xml.find("<conditionalFormatting") != std::string::npos)
			return xml;
		return InsertBefore(InsertBefore(xml, "<printOptions", kSheetRule), "</worksheet>", kExtensionRule);
	}

	bool Convert(const std::wstring& from, const std::wstring& to, int formatTo)
	{
		const int code = ConvertFile(CreateParamsFile(from, to, GetWorkDir(), 0, formatTo));
		if (code != 0 || !NSFile::CFileBinary::Exists(to))
		{
			ADD_FAILURE() << "x2t returned " << code << " converting " << U_TO_UTF8(from) << " to " << U_TO_UTF8(to);
			return false;
		}
		return true;
	}

	// The fixture with an Excel data bar, saved as xlsb, then converted to `formatTo`; returns `part` of the result.
	bool XlsbTo(int formatTo, const std::wstring& extension, const std::wstring& part, std::string& text)
	{
		std::wstring edited;
		if (!TransformXlsxPart(kSimple, L"xl/worksheets/sheet1.xml", AddExcelDataBar, edited))
			return false;

		const std::wstring dir = GetWorkDir();
		const std::wstring xlsb = dir + FILE_SEPARATOR_STR + L"source.xlsb";
		const std::wstring result = dir + FILE_SEPARATOR_STR + L"result." + extension;
		if (!Convert(edited, xlsb, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSB) || !Convert(xlsb, result, formatTo))
			return false;

		std::string error;
		const std::wstring unpacked = dir + FILE_SEPARATOR_STR + L"unpacked";
		if (!Unpack(result, unpacked, error))
		{
			ADD_FAILURE() << error;
			return false;
		}
		text = ReadAll(unpacked + FILE_SEPARATOR_STR + part);
		return !text.empty();
	}
}

TEST(XlsbDataBarExtension, KeepsTheExtensionOnTheWayToXlsx)
{
	std::string sheet;
	ASSERT_TRUE(XlsbTo(AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSX, L"xlsx",
					   L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR L"sheet1.xml", sheet));

	// the sheet rule links to its x14 rule, which keeps its data bar and has no priority and no bar colour of its own
	EXPECT_EQ(1u, Count(sheet, "<x14:id>" + kId + "</x14:id>"));
	EXPECT_EQ(1u, Count(sheet, "<x14:cfRule type=\"dataBar\" "));
	EXPECT_EQ(1u, Count(sheet, " id=\"" + kId + "\""));
	EXPECT_EQ(1u, Count(sheet, "<x14:dataBar "));
	EXPECT_EQ(1u, Count(sheet, "<x14:negativeFillColor "));
	EXPECT_EQ(1u, Count(sheet, "<x14:axisColor rgb=\"FF123456\"/>"));
	EXPECT_EQ(0u, Count(sheet, "<x14:fillColor "));
	EXPECT_EQ(0u, Count(sheet, "priority=\"-1\""));
	EXPECT_EQ(1u, Count(sheet, "<color rgb=\"FF638EC6\"/>"));
}

TEST(XlsbDataBarExtension, KeepsOneDataBarOnTheWayToOds)
{
	std::string content;
	ASSERT_TRUE(XlsbTo(AVS_OFFICESTUDIO_FILE_SPREADSHEET_ODS, L"ods", L"content.xml", content));

	// one data bar with the bar colour of the sheet rule and the negative bar and axis colours of the x14 rule
	EXPECT_EQ(1u, Count(content, "<calcext:data-bar"));
	EXPECT_EQ(1u, Count(content, "calcext:positive-color=\"#638EC6\""));
	EXPECT_EQ(1u, Count(content, "calcext:negative-color=\"#FF0000\""));
	EXPECT_EQ(1u, Count(content, "calcext:axis-color=\"#123456\""));
}
