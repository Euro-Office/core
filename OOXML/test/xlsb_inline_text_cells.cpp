/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// Text cells stored in an xlsb file as BrtCellSt (the text in the cell record, not in the shared strings table). The
// xlsb writer uses it for inline string cells and for text cells without a formula. The cached text of a formula is a
// BrtFmlaString record and stays the value of a t="str" cell.
// Reading such a file lost the text: the editor got no text at all, and xlsb -> xlsx wrote it as
// <c t="inlineStr"><v>text</v></c>, which has no inline string. The editor also got the cached text of the formula as
// the number 0.
// A workbook embedded as an OLE object in a docx goes through the same editor binary, so saving the docx lost the
// text of an embedded xlsb.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../OfficeUtils/src/OfficeUtils.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <regex>
#include <string>
#include <vector>

namespace
{
	const std::wstring kSimple =
		L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2xlsb" FILE_SEPARATOR_STR L"simple1.xlsx";
	const std::wstring kSheet = L"xl/worksheets/sheet1.xml";

	// A1 and C1 are inline strings (C1 with spaces at both ends), B1 is text without a formula, D1 a number, E1 a
	// formula with a text result.
	const std::string kCells = "<sheetData><row r=\"1\">"
							   "<c r=\"A1\" t=\"inlineStr\"><is><t>inline text</t></is></c>"
							   "<c r=\"B1\" t=\"str\"><v>plain text</v></c>"
							   "<c r=\"C1\" t=\"inlineStr\"><is><t xml:space=\"preserve\"> spaced </t></is></c>"
							   "<c r=\"D1\"><v>7</v></c>"
							   "<c r=\"E1\" t=\"str\"><f>\"a\"&amp;\"b\"</f><v>ab</v></c>"
							   "</row></sheetData>";

	// The record types of an xlsb record stream (MS-XLSB 2.1.4: 7-bit variable-length type and size).
	std::vector<int> RecordTypes(const std::string& bin)
	{
		std::vector<int> types;
		size_t at = 0;
		while (at < bin.size())
		{
			int type = static_cast<unsigned char>(bin[at++]);
			if ((type & 0x80) && at < bin.size())
				type = (type & 0x7F) | ((static_cast<unsigned char>(bin[at++]) & 0x7F) << 7);
			size_t size = 0;
			for (int i = 0, shift = 0; i < 4 && at < bin.size(); ++i, shift += 7)
			{
				const unsigned char c = static_cast<unsigned char>(bin[at++]);
				size |= static_cast<size_t>(c & 0x7F) << shift;
				if (!(c & 0x80))
					break;
			}
			types.push_back(type);
			at += size;
		}
		return types;
	}

	// The concatenated <t> texts of `xml`.
	std::string Texts(const std::string& xml)
	{
		std::string text;
		const std::regex re("<t(?:\\s[^>]*)?>([^<]*)</t>");
		for (std::sregex_iterator it(xml.begin(), xml.end(), re), end; it != end; ++it)
			text += (*it)[1].str();
		return text;
	}

	// The text the cell `ref` shows: its shared string, its inline string or the <v> of a t="str" cell. `found` tells
	// whether a text was found at all (an inline string cell with only a <v> has none).
	std::string CellText(const std::string& sheet, const std::string& sharedStrings, const std::string& ref,
						 bool& found)
	{
		found = false;
		std::smatch m;
		if (!std::regex_search(sheet, m, std::regex("<c r=\"" + ref + "\"([^>]*?)(/>|>([\\s\\S]*?)</c>)")))
			return "";
		const std::string attrs = m[1].str();
		const std::string body = m[3].str();
		std::smatch t;
		const std::string type =
			std::regex_search(attrs, t, std::regex("\\st=\"([^\"]*)\"")) ? t[1].str() : std::string("n");
		std::smatch part;
		if (type == "inlineStr")
		{
			if (!std::regex_search(body, part, std::regex("<is>([\\s\\S]*?)</is>")))
				return "";
			found = true;
			return Texts(part[1].str());
		}
		if (!std::regex_search(body, part, std::regex("<v[^>]*>([^<]*)</v>")))
			return "";
		if (type == "str")
		{
			found = true;
			return part[1].str();
		}
		if (type != "s")
			return "";
		const int index = std::stoi(part[1].str());
		int i = 0;
		const std::regex si("<si>([\\s\\S]*?)</si>");
		for (std::sregex_iterator it(sharedStrings.begin(), sharedStrings.end(), si), end; it != end; ++it, ++i)
		{
			if (i == index)
			{
				found = true;
				return Texts((*it)[1].str());
			}
		}
		return "";
	}

	// The sheet and shared strings of an xlsx file.
	void ReadXlsx(const std::wstring& xlsx, std::string& sheet, std::string& sharedStrings)
	{
		const std::wstring dir = GetWorkDir() + FILE_SEPARATOR_STR + L"unpacked";
		std::string error;
		ASSERT_TRUE(Unpack(xlsx, dir, error)) << error;
		sheet = ReadFileBytes(dir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR
							  L"sheet1.xml");
		sharedStrings = ReadFileBytes(dir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"sharedStrings.xml");
		ASSERT_FALSE(sheet.empty()) << "no sheet1.xml";
	}

	void ExpectText(const std::string& sheet, const std::string& sharedStrings, const std::string& ref,
					const std::string& expected)
	{
		bool found = false;
		const std::string text = CellText(sheet, sharedStrings, ref, found);
		EXPECT_TRUE(found) << ref << " has no text:\n" << sheet;
		EXPECT_EQ(expected, text) << ref;
	}

	void ExpectCells(const std::string& sheet, const std::string& sharedStrings)
	{
		ExpectText(sheet, sharedStrings, "A1", "inline text");
		ExpectText(sheet, sharedStrings, "B1", "plain text");
		ExpectText(sheet, sharedStrings, "C1", " spaced ");
		std::smatch m;
		ASSERT_TRUE(std::regex_search(sheet, m, std::regex("<c r=\"D1\"[^>]*><v>([^<]*)</v>"))) << sheet;
		EXPECT_EQ("7", m[1].str());
		// E1 stays a formula cell whose cached text is its value, not an inline string.
		ASSERT_TRUE(std::regex_search(sheet, m, std::regex("<c r=\"E1\"([^>]*)>([\\s\\S]*?)</c>"))) << sheet;
		EXPECT_NE(std::string::npos, m[1].str().find("t=\"str\"")) << m[0].str();
		EXPECT_NE(std::string::npos, m[2].str().find("<f")) << m[0].str();
		EXPECT_NE(std::string::npos, m[2].str().find("<v>ab</v>")) << m[0].str();
	}

	// kCells -> xlsb; checks that the xlsb holds the text cells as BrtCellSt (record type 6) and E1 as BrtFmlaString
	// (8).
	void MakeXlsb(std::wstring& xlsb)
	{
		std::wstring xlsx;
		ASSERT_TRUE(EditXlsxPart(kSimple, kSheet, "<sheetData>[\\s\\S]*?</sheetData>", kCells, xlsx));
		const std::wstring dir = GetWorkDir();
		xlsb = dir + FILE_SEPARATOR_STR + L"source.xlsb";
		std::string error;
		ASSERT_TRUE(ConvertTo(xlsx, xlsb, dir, error)) << error;
		const std::wstring unpacked = dir + FILE_SEPARATOR_STR + L"unpacked";
		ASSERT_TRUE(Unpack(xlsb, unpacked, error)) << error;
		const std::vector<int> types = RecordTypes(ReadFileBytes(
			unpacked + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR L"sheet1.bin"));
		int cellSt = 0, fmlaString = 0;
		for (int type : types)
		{
			cellSt += 6 == type ? 1 : 0;
			fmlaString += 8 == type ? 1 : 0;
		}
		ASSERT_EQ(3, cellSt) << "the xlsb should hold A1, B1 and C1 as BrtCellSt";
		ASSERT_EQ(1, fmlaString) << "the xlsb should hold E1 as BrtFmlaString";
	}
	// A docx with one paragraph that holds `workbook` as an embedded OLE object (an Excel binary worksheet, the way
	// Word embeds an xlsb file) with a 1x1 PNG preview.
	void MakeDocxWithWorkbook(const std::wstring& workbook, std::wstring& docx)
	{
		const std::wstring dir = GetWorkDir();
		const std::filesystem::path pkg = std::filesystem::path(dir) / L"docx";
		const std::string rels =
			"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";
		const unsigned char png[] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48,
									 0x44, 0x52, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x02, 0x00, 0x00,
									 0x00, 0x90, 0x77, 0x53, 0xDE, 0x00, 0x00, 0x00, 0x0C, 0x49, 0x44, 0x41, 0x54, 0x78,
									 0x9C, 0x63, 0xF8, 0xFF, 0xFF, 0x3F, 0x00, 0x05, 0xFE, 0x02, 0xFE, 0x0D, 0xEF, 0x46,
									 0xB8, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82};
		const std::vector<std::pair<std::wstring, std::string>> parts = {
			{L"[Content_Types].xml",
			 "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
			 "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
			 "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
			 "<Default Extension=\"png\" ContentType=\"image/png\"/>"
			 "<Default Extension=\"xlsb\" ContentType=\"application/vnd.ms-excel.sheet.binary.macroEnabled.12\"/>"
			 "<Override PartName=\"/word/document.xml\" "
			 "ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
			 "</Types>"},
			{L"_rels/.rels",
			 rels + "<Relationship Id=\"rId1\" "
					"Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" "
					"Target=\"word/document.xml\"/></Relationships>"},
			{L"word/_rels/document.xml.rels",
			 rels + "<Relationship Id=\"rId2\" "
					"Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/image\" "
					"Target=\"media/image1.png\"/>"
					"<Relationship Id=\"rId3\" "
					"Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/package\" "
					"Target=\"embeddings/Microsoft_Excel_Binary_Worksheet.xlsb\"/></Relationships>"},
			{L"word/document.xml",
			 "<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\" "
			 "xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" "
			 "xmlns:v=\"urn:schemas-microsoft-com:vml\" xmlns:o=\"urn:schemas-microsoft-com:office:office\"><w:body>"
			 "<w:p><w:r><w:object w:dxaOrig=\"4000\" w:dyaOrig=\"1000\">"
			 "<v:shape id=\"_x0000_i1025\" type=\"#_x0000_t75\" style=\"width:200pt;height:50pt\" o:ole=\"\">"
			 "<v:imagedata r:id=\"rId2\" o:title=\"\"/></v:shape>"
			 "<o:OLEObject Type=\"Embed\" ProgID=\"Excel.SheetBinaryMacroEnabled.12\" ShapeID=\"_x0000_i1025\" "
			 "DrawAspect=\"Content\" ObjectID=\"_1\" r:id=\"rId3\"/></w:object></w:r></w:p>"
			 "<w:sectPr><w:pgSz w:w=\"11906\" w:h=\"16838\"/></w:sectPr></w:body></w:document>"},
			{L"word/media/image1.png", std::string(reinterpret_cast<const char*>(png), sizeof(png))},
			{L"word/embeddings/Microsoft_Excel_Binary_Worksheet.xlsb", ReadFileBytes(workbook)},
		};
		for (const auto& part : parts)
		{
			ASSERT_FALSE(part.second.empty()) << "empty part";
			const std::filesystem::path path = pkg / part.first;
			std::filesystem::create_directories(path.parent_path());
			std::ofstream out(path, std::ios::binary | std::ios::trunc);
			out << part.second;
			ASSERT_TRUE(out.good()) << "cannot write a docx part";
		}
		docx = dir + FILE_SEPARATOR_STR L"ole.docx";
		COfficeUtils zip(NULL);
		ASSERT_EQ(S_OK, zip.CompressFileOrDirectory(pkg.wstring(), docx)) << "cannot zip the docx";
	}
}

TEST(XlsbInlineTextCells, KeepsTextInXlsx)
{
	std::wstring xlsb;
	ASSERT_NO_FATAL_FAILURE(MakeXlsb(xlsb));
	const std::wstring dir = GetWorkDir();
	const std::wstring xlsx = dir + FILE_SEPARATOR_STR + L"result.xlsx";
	std::string error;
	ASSERT_TRUE(ConvertTo(xlsb, xlsx, dir, error)) << error;
	std::string sheet, sharedStrings;
	ASSERT_NO_FATAL_FAILURE(ReadXlsx(xlsx, sheet, sharedStrings));
	ExpectCells(sheet, sharedStrings);
	EXPECT_EQ(std::string::npos, sheet.find("t=\"inlineStr\"><v>")) << sheet;
}

TEST(XlsbInlineTextCells, KeepsTextInEditor)
{
	std::wstring xlsb;
	ASSERT_NO_FATAL_FAILURE(MakeXlsb(xlsb));
	const std::wstring openDir = GetWorkDir();
	const std::wstring saveDir = GetWorkDir();
	const std::wstring bin = openDir + FILE_SEPARATOR_STR + L"Editor.bin";
	const std::wstring back = saveDir + FILE_SEPARATOR_STR + L"result.xlsx";
	ASSERT_EQ(0, ConvertFile(CreateParamsFile(xlsb, bin, openDir, 0, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET)))
		<< "xlsb -> Editor.bin";
	ASSERT_EQ(0, ConvertFile(CreateParamsFile(bin, back, saveDir, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET,
											  AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSX)))
		<< "Editor.bin -> xlsx";
	std::string sheet, sharedStrings;
	ASSERT_NO_FATAL_FAILURE(ReadXlsx(back, sheet, sharedStrings));
	ExpectCells(sheet, sharedStrings);
}

// Opening a docx turns an embedded workbook into the editor binary and saving it writes the workbook back as xlsx.
// Without PrepareInlineStr in that path, the text cells of an embedded xlsb came back without their text, and the
// cached text of a formula as 0.
TEST(XlsbInlineTextCells, KeepsTextOfEmbeddedWorkbook)
{
	std::wstring xlsb, docx;
	ASSERT_NO_FATAL_FAILURE(MakeXlsb(xlsb));
	ASSERT_NO_FATAL_FAILURE(MakeDocxWithWorkbook(xlsb, docx));
	const std::wstring openDir = GetWorkDir();
	const std::wstring saveDir = GetWorkDir();
	const std::wstring bin = openDir + FILE_SEPARATOR_STR + L"Editor.bin";
	const std::wstring back = saveDir + FILE_SEPARATOR_STR + L"result.docx";
	ASSERT_EQ(0, ConvertFile(CreateParamsFile(docx, bin, openDir, AVS_OFFICESTUDIO_FILE_DOCUMENT_DOCX,
											  AVS_OFFICESTUDIO_FILE_CANVAS_WORD)))
		<< "docx -> Editor.bin";
	ASSERT_EQ(0, ConvertFile(CreateParamsFile(bin, back, saveDir, AVS_OFFICESTUDIO_FILE_CANVAS_WORD,
											  AVS_OFFICESTUDIO_FILE_DOCUMENT_DOCX)))
		<< "Editor.bin -> docx";
	const std::wstring unpacked = GetWorkDir() + FILE_SEPARATOR_STR + L"docx";
	std::string error;
	ASSERT_TRUE(Unpack(back, unpacked, error)) << error;
	std::vector<std::wstring> embedded;
	const std::filesystem::path embeddings = std::filesystem::path(unpacked) / L"word" / L"embeddings";
	ASSERT_TRUE(std::filesystem::is_directory(embeddings)) << "the saved docx has no embedded workbook";
	for (const auto& entry : std::filesystem::directory_iterator(embeddings))
		embedded.push_back(entry.path().wstring());
	ASSERT_EQ(1u, embedded.size()) << "the saved docx should hold one embedded workbook";
	std::string sheet, sharedStrings;
	ASSERT_NO_FATAL_FAILURE(ReadXlsx(embedded[0], sheet, sharedStrings));
	ExpectCells(sheet, sharedStrings);
}
