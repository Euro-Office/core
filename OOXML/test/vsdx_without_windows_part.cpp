/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

// vsdx -> Editor.bin: the windows part (visio/windows.xml) is optional. Visio always writes one, other tools may not.
// CDocumentFile::toPPTY checked the pages part before it wrote the windows part, so a drawing with pages but no
// windows part crashed x2t (null pointer). A drawing that has a windows part must still keep it.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"
#include "../../DesktopEditor/common/File.h"
#include "../../OfficeUtils/src/OfficeUtils.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace
{
	// Writes `text` to the part `part` (relative to `root`), creating its folders
	bool WritePart(const std::wstring& root, const std::wstring& part, const std::string& text)
	{
		const std::filesystem::path path = std::filesystem::path(root) / std::filesystem::path(part);
		std::error_code ec;
		std::filesystem::create_directories(path.parent_path(), ec);
		std::ofstream out(path, std::ios::binary | std::ios::trunc);
		out << text;
		return static_cast<bool>(out);
	}

	// A small drawing with one empty page; with `windows`, also a windows part with ClientWidth 1234
	bool MakeVsdx(bool windows, std::wstring& result, std::string& error)
	{
		const std::wstring dir = GetWorkDir();
		const std::wstring pkg = dir + FILE_SEPARATOR_STR L"vsdx";
		const std::string xml = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>";
		const std::string visio = " xmlns=\"http://schemas.microsoft.com/office/visio/2012/main\""
								  " xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\""
								  " xml:space=\"preserve\"";
		const std::string rels = "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";

		std::vector<std::pair<std::wstring, std::string>> parts = {
			{L"[Content_Types].xml",
			 "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
			 "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
			 "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
			 "<Override PartName=\"/visio/document.xml\" ContentType=\"application/vnd.ms-visio.drawing.main+xml\"/>" +
				 std::string(windows ? "<Override PartName=\"/visio/windows.xml\" "
									   "ContentType=\"application/vnd.ms-visio.windows+xml\"/>"
									 : "") +
				 "<Override PartName=\"/visio/pages/pages.xml\" ContentType=\"application/vnd.ms-visio.pages+xml\"/>"
				 "<Override PartName=\"/visio/pages/page1.xml\" ContentType=\"application/vnd.ms-visio.page+xml\"/>"
				 "</Types>"},
			{L"_rels/.rels",
			 rels +
				 "<Relationship Id=\"rId1\" Type=\"http://schemas.microsoft.com/visio/2010/relationships/document\" "
				 "Target=\"visio/document.xml\"/></Relationships>"},
			{L"visio/document.xml", "<VisioDocument" + visio + "><DocumentSettings/></VisioDocument>"},
			{L"visio/_rels/document.xml.rels",
			 rels +
				 "<Relationship Id=\"rId1\" Type=\"http://schemas.microsoft.com/visio/2010/relationships/pages\" "
				 "Target=\"pages/pages.xml\"/>" +
				 std::string(windows ? "<Relationship Id=\"rId2\" "
									   "Type=\"http://schemas.microsoft.com/visio/2010/relationships/windows\" "
									   "Target=\"windows.xml\"/>"
									 : "") +
				 "</Relationships>"},
			{L"visio/pages/pages.xml",
			 "<Pages" + visio +
				 "><Page ID=\"0\" NameU=\"Page-1\" Name=\"Page-1\"><PageSheet/><Rel r:id=\"rId1\"/></Page></Pages>"},
			{L"visio/pages/_rels/pages.xml.rels",
			 rels +
				 "<Relationship Id=\"rId1\" Type=\"http://schemas.microsoft.com/visio/2010/relationships/page\" "
				 "Target=\"page1.xml\"/></Relationships>"},
			{L"visio/pages/page1.xml", "<PageContents" + visio + "/>"},
		};
		if (windows)
			parts.emplace_back(L"visio/windows.xml",
							   "<Windows" + visio + " ClientWidth=\"1234\" ClientHeight=\"800\"/>");

		for (const auto& part : parts)
		{
			if (!WritePart(pkg, part.first, xml + part.second))
			{
				error = "cannot write " + U_TO_UTF8(part.first);
				return false;
			}
		}

		result = dir + FILE_SEPARATOR_STR L"drawing.vsdx";
		COfficeUtils zip(NULL);
		if (S_OK != zip.CompressFileOrDirectory(pkg, result))
		{
			error = "cannot zip the drawing";
			return false;
		}
		return true;
	}

	// Converts `from` to `to` with explicit formats; false and a message in `error` if x2t fails
	bool Convert(const std::wstring& from, const std::wstring& to, int formatFrom, int formatTo, std::string& error)
	{
		const std::wstring tempDir = GetWorkDir() + FILE_SEPARATOR_STR L"temp";
		NSDirectory::CreateDirectory(tempDir);
		const int code = ConvertFile(CreateParamsFile(from, to, tempDir, formatFrom, formatTo));
		if (code != 0 || !NSFile::CFileBinary::Exists(to))
		{
			error = U_TO_UTF8(from) + " -> " + U_TO_UTF8(to) + ": x2t returned " + std::to_string(code);
			return false;
		}
		return true;
	}

	std::string Header(const std::wstring& path)
	{
		std::ifstream file(std::filesystem::path(path), std::ios::binary);
		std::string start(5, '\0');
		file.read(&start[0], 5);
		return file ? start : std::string();
	}
}

TEST(VsdxWindowsPart, DrawingWithoutWindowsPartConvertsToEditorBin)
{
	std::wstring vsdx;
	std::string error;
	ASSERT_TRUE(MakeVsdx(false, vsdx, error)) << error;

	const std::wstring bin = GetWorkDir() + FILE_SEPARATOR_STR L"Editor.bin";
	ASSERT_TRUE(Convert(vsdx, bin, 0, AVS_OFFICESTUDIO_FILE_CANVAS_DRAW, error)) << error;
	EXPECT_EQ(Header(bin), "VSDY;");
}

// The windows part must still go through Editor.bin and back when the drawing has one
TEST(VsdxWindowsPart, WindowsPartSurvivesARoundTrip)
{
	std::wstring vsdx;
	std::string error;
	ASSERT_TRUE(MakeVsdx(true, vsdx, error)) << error;

	const std::wstring dir = GetWorkDir();
	const std::wstring bin = dir + FILE_SEPARATOR_STR L"Editor.bin";
	ASSERT_TRUE(Convert(vsdx, bin, 0, AVS_OFFICESTUDIO_FILE_CANVAS_DRAW, error)) << error;
	ASSERT_EQ(Header(bin), "VSDY;");

	const std::wstring back = dir + FILE_SEPARATOR_STR L"back.vsdx";
	ASSERT_TRUE(Convert(bin, back, AVS_OFFICESTUDIO_FILE_CANVAS_DRAW, AVS_OFFICESTUDIO_FILE_DRAW_VSDX, error)) << error;

	const std::wstring unpacked = dir + FILE_SEPARATOR_STR L"back";
	ASSERT_TRUE(Unpack(back, unpacked, error)) << error;
	const std::string windows = ReadFileBytes(unpacked + FILE_SEPARATOR_STR L"visio" FILE_SEPARATOR_STR L"windows.xml");
	ASSERT_FALSE(windows.empty()) << "the windows part was lost";
	EXPECT_NE(windows.find("ClientWidth=\"1234\""), std::string::npos) << windows;
}
