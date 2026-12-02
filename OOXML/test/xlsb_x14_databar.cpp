/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// Data bars of the Excel 2010 extension (x14:dataBar) written to xlsb. The writer stored the colours in its own order,
// dropped the border of data bars saved from the editor and left the gradient and negative bar colour flags at 0 when
// the xlsx attribute was absent, so reading the file back put each colour in the wrong place: negative bars took the
// positive colour, the axis took the negative one.
#include "common.h"

#include "../../Common/OfficeFileFormats.h"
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

	// Border, negative bar, negative border and axis colours of the x14 data bar; no gradient attribute (default true).
	const std::string kBarColours =
		"<x14:cfvo type=\"autoMin\"/><x14:cfvo type=\"autoMax\"/>"
		"<x14:borderColor rgb=\"FF123456\"/><x14:negativeFillColor rgb=\"FF654321\"/>"
		"<x14:negativeBorderColor rgb=\"FFABCDEF\"/><x14:axisColor rgb=\"FF0F1E2D\"/>";

	std::string X14ExtLst(const std::string& rule)
	{
		return "<extLst><ext uri=\"{78C0D931-6437-407d-A8EE-F0AAD7539E65}\" "
			   "xmlns:x14=\"http://schemas.microsoft.com/office/spreadsheetml/2009/9/main\">"
			   "<x14:conditionalFormattings>"
			   "<x14:conditionalFormatting xmlns:xm=\"http://schemas.microsoft.com/office/excel/2006/main\">" +
			   rule + "<xm:sqref>A1:C1</xm:sqref></x14:conditionalFormatting>"
			   "</x14:conditionalFormattings></ext></extLst>";
	}

	// A data bar rule of its own (as the editor saves it): priority and positive bar colour in the x14 rule.
	const std::string kOwnRule = X14ExtLst(
		"<x14:cfRule type=\"dataBar\" priority=\"1\" id=\"{00000000-0000-0000-0000-000000000001}\">"
		"<x14:dataBar minLength=\"0\" maxLength=\"100\" border=\"1\" negativeBarBorderColorSameAsPositive=\"0\">"
		"<x14:cfvo type=\"autoMin\"/><x14:cfvo type=\"autoMax\"/><x14:fillColor rgb=\"FF638EC6\"/>"
		"<x14:borderColor rgb=\"FF123456\"/><x14:negativeFillColor rgb=\"FF654321\"/>"
		"<x14:negativeBorderColor rgb=\"FFABCDEF\"/><x14:axisColor rgb=\"FF0F1E2D\"/>"
		"</x14:dataBar></x14:cfRule>");

	// A data bar as Excel writes it: the sheet rule holds the priority and the positive bar colour, the x14 rule
	// (no priority) the rest.
	const std::string kSheetRule =
		"<conditionalFormatting sqref=\"A1:C1\"><cfRule type=\"dataBar\" priority=\"1\"><dataBar><cfvo type=\"min\"/>"
		"<cfvo type=\"max\"/><color rgb=\"FF638EC6\"/></dataBar>"
		"<extLst><ext uri=\"{B025F937-C7B1-47D3-B67F-A62EFF666E3E}\" "
		"xmlns:x14=\"http://schemas.microsoft.com/office/spreadsheetml/2009/9/main\">"
		"<x14:id>{00000000-0000-0000-0000-000000000001}</x14:id></ext></extLst></cfRule></conditionalFormatting>";
	const std::string kExtensionRule = X14ExtLst(
		"<x14:cfRule type=\"dataBar\" id=\"{00000000-0000-0000-0000-000000000001}\">"
		"<x14:dataBar minLength=\"0\" maxLength=\"100\" border=\"1\" negativeBarBorderColorSameAsPositive=\"0\">" +
		kBarColours + "</x14:dataBar></x14:cfRule>");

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

	// Inserts `what` before `anchor`; returns the XML unchanged when the anchor is missing.
	std::string InsertBefore(const std::string& xml, const std::string& anchor, const std::string& what)
	{
		const size_t pos = xml.rfind(anchor);
		if (pos == std::string::npos)
			return xml;
		return xml.substr(0, pos) + what + xml.substr(pos);
	}

	bool Convert(const std::wstring& from, const std::wstring& to, int formatFrom, int formatTo)
	{
		// One work directory per conversion: x2t unpacks into a fixed folder below it.
		const int code = ConvertFile(CreateParamsFile(from, to, GetWorkDir(), formatFrom, formatTo));
		if (code != 0 || !NSFile::CFileBinary::Exists(to))
		{
			ADD_FAILURE() << "x2t returned " << code << " converting " << U_TO_UTF8(from) << " to " << U_TO_UTF8(to);
			return false;
		}
		return true;
	}

	enum class Route
	{
		XlsxXlsbXlsx,		// xlsx -> xlsb -> xlsx
		XlsbInEditor,		// xlsx -> xlsb, opened in the editor (Editor.bin), saved as xlsx
		EditorSavesXlsb		// xlsx opened in the editor, saved as xlsb, opened in the editor again, saved as xlsx
	};

	// The fixture with its sheet changed by `edit`, converted along `route`; returns the sheet.
	bool RunRoute(const std::function<std::string(const std::string&)>& edit, Route route, std::string& sheet)
	{
		std::wstring edited;
		if (!TransformXlsxPart(kSimple, L"xl/worksheets/sheet1.xml", edit, edited))
			return false;

		const std::wstring dir = GetWorkDir();
		const std::wstring xlsb = dir + FILE_SEPARATOR_STR + L"source.xlsb";
		const std::wstring opened = dir + FILE_SEPARATOR_STR + L"opened.bin";
		const std::wstring bin = dir + FILE_SEPARATOR_STR + L"Editor.bin";
		const std::wstring result = dir + FILE_SEPARATOR_STR + L"result.xlsx";
		const int canvas = AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET;
		const int xlsx = AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSX;
		bool ok = false;
		switch (route)
		{
		case Route::XlsxXlsbXlsx:
			ok = Convert(edited, xlsb, 0, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSB) && Convert(xlsb, result, 0, xlsx);
			break;
		case Route::XlsbInEditor:
			ok = Convert(edited, xlsb, 0, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSB) && Convert(xlsb, bin, 0, canvas) &&
				 Convert(bin, result, canvas, xlsx);
			break;
		case Route::EditorSavesXlsb:
			ok = Convert(edited, opened, 0, canvas) &&
				 Convert(opened, xlsb, canvas, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSB) &&
				 Convert(xlsb, bin, 0, canvas) && Convert(bin, result, canvas, xlsx);
			break;
		}
		if (!ok)
			return false;

		std::string error;
		const std::wstring unpacked = dir + FILE_SEPARATOR_STR + L"unpacked";
		if (!Unpack(result, unpacked, error))
		{
			ADD_FAILURE() << error;
			return false;
		}
		sheet = ReadAll(unpacked + FILE_SEPARATOR_STR + kSheetXml);
		return !sheet.empty();
	}

	// Adds a data bar as Excel writes it: kSheetRule + kExtensionRule.
	std::string AddExcelDataBar(const std::string& xml)
	{
		if (xml.find("<extLst>") != std::string::npos || xml.find("<conditionalFormatting") != std::string::npos)
			return xml;
		return InsertBefore(InsertBefore(xml, "<printOptions", kSheetRule), "</worksheet>", kExtensionRule);
	}

	void ExpectBarColours(const std::string& sheet)
	{
		EXPECT_EQ(1u, Count(sheet, "<x14:fillColor rgb=\"FF638EC6\"/>"));
		EXPECT_EQ(1u, Count(sheet, "<x14:borderColor rgb=\"FF123456\"/>"));
		EXPECT_EQ(1u, Count(sheet, "<x14:negativeFillColor rgb=\"FF654321\"/>"));
		EXPECT_EQ(1u, Count(sheet, "<x14:negativeBorderColor rgb=\"FFABCDEF\"/>"));
		EXPECT_EQ(1u, Count(sheet, "<x14:axisColor rgb=\"FF0F1E2D\"/>"));
		EXPECT_EQ(1u, Count(sheet, " border=\"1\""));
		EXPECT_EQ(0u, Count(sheet, "gradient=\"0\""));
		EXPECT_EQ(0u, Count(sheet, "negativeBarColorSameAsPositive=\"1\""));
	}
}

TEST(XlsbX14DataBar, KeepsColoursOfARuleWithItsOwnPriority)
{
	std::string sheet;
	ASSERT_TRUE(RunRoute(
		[](const std::string& xml)
		{
			if (xml.find("<extLst>") != std::string::npos)
				return xml;
			return InsertBefore(xml, "</worksheet>", kOwnRule);
		},
		Route::XlsxXlsbXlsx, sheet));

	ExpectBarColours(sheet);
}

TEST(XlsbX14DataBar, KeepsColoursOfTheExtensionOfASheetRule)
{
	std::string sheet;
	ASSERT_TRUE(RunRoute(AddExcelDataBar, Route::XlsbInEditor, sheet));

	ExpectBarColours(sheet);
}

TEST(XlsbX14DataBar, KeepsColoursWhenTheEditorSavesXlsb)
{
	std::string sheet;
	ASSERT_TRUE(RunRoute(AddExcelDataBar, Route::EditorSavesXlsb, sheet));

	ExpectBarColours(sheet);
}
