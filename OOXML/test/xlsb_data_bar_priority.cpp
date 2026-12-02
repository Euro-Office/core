/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// Data bars as Excel stores them: a sheet rule with the priority, linked to an x14 rule that has none. xlsb marks that
// x14 rule with priority -1. Opening such an xlsb file in the editor merged the two rules with the x14 priority, so
// every data bar got priority -1: it ranked above all other rules and was saved with priority -1. A direct conversion
// to xlsx wrote priority -1 into the x14 rule.
#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"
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

	// The sheet rule holds the priority, the x14 rule (no priority) the rest of the data bar.
	const std::string kSheetRule =
		"<conditionalFormatting sqref=\"A1:C1\"><cfRule type=\"dataBar\" priority=\"2\"><dataBar><cfvo type=\"min\"/>"
		"<cfvo type=\"max\"/><color rgb=\"FF638EC6\"/></dataBar>"
		"<extLst><ext uri=\"{B025F937-C7B1-47D3-B67F-A62EFF666E3E}\" "
		"xmlns:x14=\"http://schemas.microsoft.com/office/spreadsheetml/2009/9/main\">"
		"<x14:id>" + kId + "</x14:id></ext></extLst></cfRule></conditionalFormatting>";
	const std::string kExtensionRule =
		"<extLst><ext uri=\"{78C0D931-6437-407d-A8EE-F0AAD7539E65}\" "
		"xmlns:x14=\"http://schemas.microsoft.com/office/spreadsheetml/2009/9/main\">"
		"<x14:conditionalFormattings>"
		"<x14:conditionalFormatting xmlns:xm=\"http://schemas.microsoft.com/office/excel/2006/main\">"
		"<x14:cfRule type=\"dataBar\" id=\"" + kId + "\">"
		"<x14:dataBar minLength=\"0\" maxLength=\"100\" border=\"1\" negativeBarColorSameAsPositive=\"0\">"
		"<x14:cfvo type=\"autoMin\"/><x14:cfvo type=\"autoMax\"/><x14:borderColor rgb=\"FF638EC6\"/>"
		"<x14:negativeFillColor rgb=\"FFFF0000\"/><x14:axisColor rgb=\"FF000000\"/></x14:dataBar></x14:cfRule>"
		"<xm:sqref>A1:C1</xm:sqref></x14:conditionalFormatting></x14:conditionalFormattings></ext></extLst>";

	std::string ReadAll(const std::wstring& path)
	{
		std::ifstream file(std::filesystem::path(path), std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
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

	// One x2t temp dir per step: x2t does not clean a temp dir it is given.
	bool Convert(const std::wstring& from, const std::wstring& to, int formatFrom, int formatTo,
				 const std::wstring& temp)
	{
		NSDirectory::CreateDirectory(temp);
		const int code = ConvertFile(CreateParamsFile(from, to, temp, formatFrom, formatTo));
		if (code != 0 || !NSFile::CFileBinary::Exists(to))
		{
			ADD_FAILURE() << "x2t returned " << code << " converting " << U_TO_UTF8(from) << " to " << U_TO_UTF8(to);
			return false;
		}
		return true;
	}
}

// The fixture with an Excel data bar, saved as xlsb, opened in the editor and saved as xlsx.
TEST(XlsbDataBarPriority, KeepsTheSheetRulePriorityInTheEditor)
{
	std::wstring edited;
	ASSERT_TRUE(TransformXlsxPart(kSimple, L"xl/worksheets/sheet1.xml", AddExcelDataBar, edited));

	const std::wstring dir = GetWorkDir();
	const std::wstring xlsb = dir + FILE_SEPARATOR_STR + L"source.xlsb";
	const std::wstring bin = dir + FILE_SEPARATOR_STR + L"Editor.bin";
	const std::wstring result = dir + FILE_SEPARATOR_STR + L"result.xlsx";
	ASSERT_TRUE(Convert(edited, xlsb, 0, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSB, dir + FILE_SEPARATOR_STR + L"t1"));
	ASSERT_TRUE(Convert(xlsb, bin, 0, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET, dir + FILE_SEPARATOR_STR + L"t2"));
	ASSERT_TRUE(Convert(bin, result, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSX,
						dir + FILE_SEPARATOR_STR + L"t3"));

	std::string error;
	const std::wstring unpacked = dir + FILE_SEPARATOR_STR + L"unpacked";
	ASSERT_TRUE(Unpack(result, unpacked, error)) << error;
	const std::string sheet = ReadAll(unpacked + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"worksheets"
									  FILE_SEPARATOR_STR L"sheet1.xml");
	ASSERT_NE(sheet.find("type=\"dataBar\""), std::string::npos) << "the data bar is missing";

	EXPECT_NE(sheet.find("type=\"dataBar\" priority=\"2\""), std::string::npos) << sheet;
	EXPECT_EQ(sheet.find("priority=\"-1\""), std::string::npos) << sheet;
}

// The same xlsb file converted to xlsx directly: the sheet rule keeps its priority, and the x14 rule is still written,
// without a priority of its own (as Excel writes it).
TEST(XlsbDataBarPriority, KeepsTheSheetRulePriorityInDirectConversion)
{
	std::wstring edited;
	ASSERT_TRUE(TransformXlsxPart(kSimple, L"xl/worksheets/sheet1.xml", AddExcelDataBar, edited));

	const std::wstring dir = GetWorkDir();
	const std::wstring xlsb = dir + FILE_SEPARATOR_STR + L"direct.xlsb";
	const std::wstring result = dir + FILE_SEPARATOR_STR + L"direct.xlsx";
	ASSERT_TRUE(Convert(edited, xlsb, 0, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSB, dir + FILE_SEPARATOR_STR + L"d1"));
	ASSERT_TRUE(Convert(xlsb, result, 0, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSX, dir + FILE_SEPARATOR_STR + L"d2"));

	std::string error;
	const std::wstring unpacked = dir + FILE_SEPARATOR_STR + L"direct";
	ASSERT_TRUE(Unpack(result, unpacked, error)) << error;
	const std::string sheet = ReadAll(unpacked + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"worksheets"
									  FILE_SEPARATOR_STR L"sheet1.xml");
	ASSERT_NE(sheet.find("type=\"dataBar\""), std::string::npos) << "the data bar is missing";

	EXPECT_NE(sheet.find("type=\"dataBar\" priority=\"2\""), std::string::npos) << sheet;
	EXPECT_EQ(sheet.find("priority=\"-1\""), std::string::npos) << sheet;
	const size_t x14 = sheet.find("<x14:cfRule type=\"dataBar\"");
	ASSERT_NE(x14, std::string::npos) << sheet;
	const std::string x14Tag = sheet.substr(x14, sheet.find('>', x14) - x14);
	EXPECT_EQ(x14Tag.find("priority="), std::string::npos) << x14Tag;
	EXPECT_NE(x14Tag.find("id=\"" + kId + "\""), std::string::npos) << x14Tag;
}
