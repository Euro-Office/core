/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

// Editor.bin starts with a header ("XLSY;v<version>;0;", "DOCY;...", "PPTY;..." or "VSDY;...") and a main table: a
// list of 5-byte entries (type + offset), one for each table. The writers reserve room for a fixed number of entries
// before the first table (128 for workbooks, documents and drawings, after a count byte; 30 for presentations), but
// write only as many entries as there are tables. The unused rest of that room (609 bytes for the usual 6 tables of
// a workbook) was never written, so it held whatever the buffer held before: heap pointers, fragments of the
// workbook's own XML. The output of one x2t was then different on every run, and every client that opened the
// document received those bytes.
//
// The unused room must be zero, whatever the heap held before the conversion.

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"
#include "../../DesktopEditor/common/File.h"
#include "../../OfficeUtils/src/OfficeUtils.h"
#include "../Binary/Document/BinWriter/BinReaderWriterDefines.h"
#include "../Binary/Draw/BinReaderWriterDefines.h"
#include "../Binary/Presentation/BinaryFileReaderWriter.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#if defined(__GLIBC__)
#include <malloc.h>
#endif

namespace
{
	// Makes malloc fill every block it hands out and every block it takes back with a non-zero byte, so a
	// byte the writer forgot to set shows up as non-zero instead of passing by luck on a clean heap. Only
	// glibc has this (mallopt M_PERTURB); elsewhere the test still runs, with a weaker guarantee. Filling
	// freed blocks can also turn a use after free elsewhere in x2t into a failure of these tests.
	class DirtyHeap
	{
	public:
		DirtyHeap()
		{
#if defined(__GLIBC__)
			// glibc takes its start value from MALLOC_PERTURB_; put that back afterwards, not 0
			if (const char* env = std::getenv("MALLOC_PERTURB_"))
				m_previous = std::atoi(env);
			mallopt(M_PERTURB, 0xA5);
#endif
		}
		~DirtyHeap()
		{
#if defined(__GLIBC__)
			mallopt(M_PERTURB, m_previous);
#endif
		}

	private:
		int m_previous = 0;
	};

	// Room the writers reserve for the main table: 128 entries of 5 bytes from the count byte on for workbooks,
	// documents and drawings (GetMainTableSize() in BinaryWriterS.cpp and BinaryWriterV.cpp, nTableCount *
	// nmtItemSize in BinaryWriterD.cpp), 30 entries without a count byte for presentations (WriteReserved in
	// Converter.cpp). The first table starts right after that room.
	constexpr size_t kReservedRoom = 128 * 5;
	constexpr size_t kPresentationRoom = 30 * 5;

	struct MainTable
	{
		size_t start = 0;            // position of the first byte of the main table
		size_t entriesEnd = 0;       // end of the last entry
		size_t roomEnd = 0;          // end of the reserved room
		std::vector<std::pair<unsigned char, size_t>> entries; // type, offset
		bool valid = false;
		std::string problem;
	};

	uint32_t ReadUInt32(const std::vector<unsigned char>& bin, size_t pos)
	{
		return uint32_t(bin[pos]) | (uint32_t(bin[pos + 1]) << 8) | (uint32_t(bin[pos + 2]) << 16) |
			   (uint32_t(bin[pos + 3]) << 24);
	}

	// Position right after "<signature>;v<version>;<size>;", or 0 if there is none in the first 64 bytes
	size_t HeaderEnd(const std::vector<unsigned char>& bin)
	{
		size_t semicolons = 0;
		size_t pos = 0;
		for (; pos < bin.size() && pos < 64 && semicolons < 3; ++pos)
			if (bin[pos] == ';')
				++semicolons;
		return semicolons == 3 ? pos : 0;
	}

	// Every offset must point past the reserved room and into the file: a check that the room is as large as
	// the test thinks, so a change of the room size fails here and not as a confusing "non-zero" further down
	bool CheckOffsets(const std::vector<unsigned char>& bin, MainTable& table)
	{
		for (const auto& entry : table.entries)
		{
			if (entry.second < table.roomEnd || entry.second >= bin.size())
			{
				table.problem = "table type " + std::to_string(entry.first) + " at offset " +
								std::to_string(entry.second) + ", outside " + std::to_string(table.roomEnd) + ".." +
								std::to_string(bin.size()) + ": the reserved room is not the size the test expects";
				return false;
			}
		}
		return true;
	}

	// A workbook or document main table at `start`: a count byte, then `count` entries
	MainTable ParseMainTableAt(const std::vector<unsigned char>& bin, size_t start)
	{
		MainTable table;
		table.start = start;
		if (start >= bin.size())
		{
			table.problem = "file ends before the main table";
			return table;
		}
		const size_t count = bin[start];
		table.entriesEnd = start + 1 + 5 * count;
		table.roomEnd = start + kReservedRoom;
		if (count == 0 || count > 128)
		{
			table.problem = "bad table count " + std::to_string(count);
			return table;
		}
		if (table.roomEnd > bin.size())
		{
			table.problem = "file ends inside the main table";
			return table;
		}
		for (size_t i = 0; i < count; ++i)
		{
			const size_t entry = start + 1 + 5 * i;
			table.entries.emplace_back(bin[entry], ReadUInt32(bin, entry + 1));
		}
		table.valid = CheckOffsets(bin, table);
		return table;
	}

	MainTable ParseMainTable(const std::vector<unsigned char>& bin)
	{
		const size_t start = HeaderEnd(bin);
		if (start == 0)
		{
			MainTable table;
			table.problem = "no header in the first 64 bytes";
			return table;
		}
		return ParseMainTableAt(bin, start);
	}

	// A presentation main table at `start` has no count byte: the entries in use are the leading ones that point
	// into the file. The first one (Main) starts right after the room.
	MainTable ParsePresentationMainTableAt(const std::vector<unsigned char>& bin, size_t start)
	{
		MainTable table;
		table.start = start;
		table.roomEnd = table.start + kPresentationRoom;
		if (table.roomEnd > bin.size())
		{
			table.problem = "file ends inside the main table";
			return table;
		}
		size_t pos = table.start;
		for (; pos + 5 <= table.roomEnd; pos += 5)
		{
			const size_t offset = ReadUInt32(bin, pos + 1);
			if (offset < table.roomEnd || offset >= bin.size())
				break;
			table.entries.emplace_back(bin[pos], offset);
		}
		table.entriesEnd = pos;
		if (table.entries.empty() || table.entries.front().second != table.roomEnd)
		{
			table.problem = "the first table does not start right after the reserved room";
			return table;
		}
		table.valid = true;
		return table;
	}

	MainTable ParsePresentationMainTable(const std::vector<unsigned char>& bin)
	{
		const size_t start = HeaderEnd(bin);
		if (start == 0)
		{
			MainTable table;
			table.problem = "no header in the first 64 bytes";
			return table;
		}
		return ParsePresentationMainTableAt(bin, start);
	}

	// The bytes of the base64 text (no line breaks) from `from` on; false if it is not base64
	bool DecodeBase64(const std::vector<unsigned char>& text, size_t from, std::vector<unsigned char>& out)
	{
		out.clear();
		uint32_t buffer = 0;
		int bits = 0;
		for (size_t i = from; i < text.size() && text[i] != '='; ++i)
		{
			const unsigned char c = text[i];
			int value = -1;
			if (c >= 'A' && c <= 'Z')
				value = c - 'A';
			else if (c >= 'a' && c <= 'z')
				value = c - 'a' + 26;
			else if (c >= '0' && c <= '9')
				value = c - '0' + 52;
			else if (c == '+')
				value = 62;
			else if (c == '/')
				value = 63;
			if (value < 0)
				return false;
			buffer = ((buffer << 6) | uint32_t(value)) & 0xFFFFFF;
			bits += 6;
			if (bits >= 8)
			{
				bits -= 8;
				out.push_back(static_cast<unsigned char>((buffer >> bits) & 0xFF));
			}
		}
		return true;
	}

	// An Editor.bin in base64: "<signature>;v<version>;<size>;" and the data as base64, where <size> is the
	// length of the decoded data. The main table is at the start of the decoded data.
	bool DecodeEditorBinBase64(const std::vector<unsigned char>& text, std::vector<unsigned char>& bin, std::string& error)
	{
		const size_t headerEnd = HeaderEnd(text);
		if (headerEnd == 0)
		{
			error = "no header in the first 64 bytes";
			return false;
		}
		const std::string header(text.begin(), text.begin() + headerEnd);
		const size_t sizeStart = header.rfind(';', header.size() - 2) + 1;
		const std::string size = header.substr(sizeStart, header.size() - 1 - sizeStart);
		if (!DecodeBase64(text, headerEnd, bin))
		{
			error = "the data after the header " + header + " is not base64";
			return false;
		}
		if (size != std::to_string(bin.size()))
		{
			error = "the header " + header + " gives a size of " + size + ", the data decodes to " +
					std::to_string(bin.size()) + " bytes";
			return false;
		}
		return true;
	}

	void ExpectUnusedRoomIsZero(const std::vector<unsigned char>& bin, const MainTable& table, const std::string& what)
	{
		// The reserved room is larger than the handful of tables a file has
		ASSERT_LT(table.entriesEnd, table.roomEnd) << what << ": no unused room to check";

		size_t nonZero = 0;
		size_t firstNonZero = 0;
		for (size_t i = table.entriesEnd; i < table.roomEnd; ++i)
		{
			if (bin[i] != 0)
			{
				if (nonZero == 0)
					firstNonZero = i;
				++nonZero;
			}
		}
		EXPECT_EQ(nonZero, 0u) << what << ": " << nonZero << " of the " << (table.roomEnd - table.entriesEnd)
							   << " unused main table bytes (" << table.entriesEnd << ".." << table.roomEnd
							   << ") are not zero, the first at " << firstNonZero;
	}

	// Inserts `insert` in front of the last `marker` in the file
	bool ReplaceInFile(const std::wstring& path, const std::string& marker, const std::string& insert)
	{
		std::string text = ReadFileBytes(path);
		const size_t at = text.rfind(marker);
		if (at == std::string::npos)
			return false;
		text.insert(at, insert);
		std::ofstream out(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
		out << text;
		return static_cast<bool>(out);
	}

	// Converts a file to Editor.bin the way the document server asks for it (no base64), or as base64 text when
	// `base64` is set (m_bIsNoBase64 false)
	bool ConvertToEditorBin(const std::wstring& source, int formatTo, std::vector<unsigned char>& bin, std::string& error,
							bool base64 = false)
	{
		if (!NSFile::CFileBinary::Exists(source))
		{
			error = "missing input " + U_TO_UTF8(source);
			return false;
		}
		const std::wstring workDir = GetWorkDir();
		const std::wstring tempDir = workDir + FILE_SEPARATOR_STR L"temp";
		const std::wstring path = workDir + FILE_SEPARATOR_STR L"Editor.bin";
		NSDirectory::CreateDirectory(tempDir);

		const std::wstring params = CreateParamsFile(source, path, tempDir, 0, formatTo);
		if (base64 && !ReplaceInFile(params, "</TaskQueueDataConvert>", "<m_bIsNoBase64>false</m_bIsNoBase64>"))
		{
			error = "cannot ask for base64 in " + U_TO_UTF8(params);
			return false;
		}
		const int code = ConvertFile(params);
		if (code != 0)
		{
			error = U_TO_UTF8(source) + " -> Editor.bin: x2t returned " + std::to_string(code);
			return false;
		}
		std::ifstream file(std::filesystem::path(path), std::ios::binary);
		if (!file)
		{
			error = "no Editor.bin for " + U_TO_UTF8(source);
			return false;
		}
		bin.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
		return true;
	}

	std::wstring Fixture(const std::wstring& name)
	{
		return L"ExampleFiles" FILE_SEPARATOR_STR + name;
	}

	void ExpectUnusedMainTableIsZero(const std::wstring& fixture, int formatTo)
	{
		DirtyHeap dirty;
		std::vector<unsigned char> bin;
		std::string error;
		ASSERT_TRUE(ConvertToEditorBin(Fixture(fixture), formatTo, bin, error)) << error;

		const MainTable table = ParseMainTable(bin);
		ASSERT_TRUE(table.valid) << U_TO_UTF8(fixture) << ": " << table.problem;
		ExpectUnusedRoomIsZero(bin, table, U_TO_UTF8(fixture));
	}

	void ExpectUnusedMainTableIsZeroInBase64(const std::wstring& fixture, int formatTo)
	{
		DirtyHeap dirty;
		std::vector<unsigned char> text;
		std::string error;
		ASSERT_TRUE(ConvertToEditorBin(Fixture(fixture), formatTo, text, error, true)) << error;

		std::vector<unsigned char> bin;
		ASSERT_TRUE(DecodeEditorBinBase64(text, bin, error)) << U_TO_UTF8(fixture) << ": " << error;
		const MainTable table = formatTo == AVS_OFFICESTUDIO_FILE_CANVAS_PRESENTATION
									? ParsePresentationMainTableAt(bin, 0)
									: ParseMainTableAt(bin, 0);
		ASSERT_TRUE(table.valid) << U_TO_UTF8(fixture) << " (base64): " << table.problem;
		ExpectUnusedRoomIsZero(bin, table, U_TO_UTF8(fixture) + " (base64)");
	}

	// A copy of a fixture document with a glossary (building blocks): word/glossary/document.xml with one
	// docPart, its relationship and its content type. With `padding`, the body starts with a paragraph of that many
	// characters, which moves the glossary further back in Editor.bin.
	bool MakeDocxWithGlossary(const std::wstring& source, std::wstring& result, std::string& error, size_t padding = 0)
	{
		const std::wstring dir = GetWorkDir();
		const std::wstring pkg = dir + FILE_SEPARATOR_STR L"pkg";
		if (!Unpack(source, pkg, error))
			return false;

		const std::wstring word = pkg + FILE_SEPARATOR_STR L"word";
		if (padding > 0)
		{
			const std::wstring body = word + FILE_SEPARATOR_STR L"document.xml";
			std::string xml = ReadFileBytes(body);
			const size_t at = xml.find("<w:body>");
			if (at == std::string::npos)
			{
				error = "no <w:body> in word/document.xml";
				return false;
			}
			// Paragraphs of 100 characters: the writer grows its buffer for a string before it writes it, by more than
			// the string takes. With paragraphs of 1000 characters the buffer grew about 1 KB before the glossary,
			// so its main table could never start near the end of the buffer.
			std::string paragraphs;
			for (size_t done = 0; done < padding; done += 100)
				paragraphs += "<w:p><w:r><w:t>" + std::string(std::min<size_t>(100, padding - done), 'x') +
							  "</w:t></w:r></w:p>";
			xml.insert(at + 8, paragraphs);
			std::ofstream out(std::filesystem::path(body), std::ios::binary | std::ios::trunc);
			out << xml;
			if (!out)
			{
				error = "cannot write the padded word/document.xml";
				return false;
			}
		}
		const std::wstring glossaryDir = word + FILE_SEPARATOR_STR L"glossary";
		NSDirectory::CreateDirectory(glossaryDir);
		{
			std::ofstream out(std::filesystem::path(glossaryDir + FILE_SEPARATOR_STR L"document.xml"), std::ios::binary);
			out << "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
				   "<w:glossaryDocument xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
				   "<w:docParts><w:docPart><w:docPartPr><w:name w:val=\"Block\"/>"
				   "<w:category><w:name w:val=\"General\"/><w:gallery w:val=\"placeholder\"/></w:category>"
				   "<w:guid w:val=\"{6F1B7C2A-3D4E-4F50-8A61-72B3C4D5E6F7}\"/></w:docPartPr>"
				   "<w:docPartBody><w:p><w:r><w:t>Block text</w:t></w:r></w:p></w:docPartBody>"
				   "</w:docPart></w:docParts></w:glossaryDocument>";
			if (!out)
			{
				error = "cannot write the glossary part";
				return false;
			}
		}
		if (!ReplaceInFile(word + FILE_SEPARATOR_STR L"_rels" FILE_SEPARATOR_STR L"document.xml.rels", "</Relationships>",
						   "<Relationship Id=\"rIdGlossaryTest\" "
						   "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/glossaryDocument\" "
						   "Target=\"glossary/document.xml\"/>"))
		{
			error = "no word/_rels/document.xml.rels to add the glossary to";
			return false;
		}
		if (!ReplaceInFile(pkg + FILE_SEPARATOR_STR L"[Content_Types].xml", "</Types>",
						   "<Override PartName=\"/word/glossary/document.xml\" ContentType=\"application/"
						   "vnd.openxmlformats-officedocument.wordprocessingml.document.glossary+xml\"/>"))
		{
			error = "no [Content_Types].xml to add the glossary to";
			return false;
		}

		result = dir + FILE_SEPARATOR_STR L"with_glossary.docx";
		COfficeUtils zip(NULL);
		if (S_OK != zip.CompressFileOrDirectory(pkg, result))
		{
			error = "cannot zip the document with a glossary";
			return false;
		}
		return true;
	}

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

	// There is no Visio file among the fixtures: a small drawing with the parts the Visio writer turns into tables
	// of their own (app and core properties, and the document with one empty page)
	bool MakeMinimalVsdx(std::wstring& result, std::string& error)
	{
		const std::wstring dir = GetWorkDir();
		const std::wstring pkg = dir + FILE_SEPARATOR_STR L"vsdx";
		const std::string xml = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>";
		const std::string visio = " xmlns=\"http://schemas.microsoft.com/office/visio/2012/main\""
								  " xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\""
								  " xml:space=\"preserve\"";
		const std::string rels = "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";
		const std::pair<std::wstring, std::string> parts[] = {
			{L"[Content_Types].xml",
			 "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
			 "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
			 "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
			 "<Override PartName=\"/visio/document.xml\" ContentType=\"application/vnd.ms-visio.drawing.main+xml\"/>"
			 "<Override PartName=\"/visio/windows.xml\" ContentType=\"application/vnd.ms-visio.windows+xml\"/>"
			 "<Override PartName=\"/visio/pages/pages.xml\" ContentType=\"application/vnd.ms-visio.pages+xml\"/>"
			 "<Override PartName=\"/visio/pages/page1.xml\" ContentType=\"application/vnd.ms-visio.page+xml\"/>"
			 "<Override PartName=\"/docProps/core.xml\" "
			 "ContentType=\"application/vnd.openxmlformats-package.core-properties+xml\"/>"
			 "<Override PartName=\"/docProps/app.xml\" "
			 "ContentType=\"application/vnd.openxmlformats-officedocument.extended-properties+xml\"/>"
			 "</Types>"},
			{L"_rels/.rels",
			 rels +
				 "<Relationship Id=\"rId1\" Type=\"http://schemas.microsoft.com/visio/2010/relationships/document\" "
				 "Target=\"visio/document.xml\"/>"
				 "<Relationship Id=\"rId2\" "
				 "Type=\"http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties\" "
				 "Target=\"docProps/core.xml\"/>"
				 "<Relationship Id=\"rId3\" "
				 "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/extended-properties\" "
				 "Target=\"docProps/app.xml\"/>"
				 "</Relationships>"},
			{L"docProps/app.xml",
			 "<Properties xmlns=\"http://schemas.openxmlformats.org/officeDocument/2006/extended-properties\">"
			 "<Application>ooxml_test</Application></Properties>"},
			{L"docProps/core.xml",
			 "<cp:coreProperties xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\" "
			 "xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:title>Main table</dc:title></cp:coreProperties>"},
			{L"visio/document.xml", "<VisioDocument" + visio + "><DocumentSettings/></VisioDocument>"},
			{L"visio/_rels/document.xml.rels",
			 rels +
				 "<Relationship Id=\"rId1\" Type=\"http://schemas.microsoft.com/visio/2010/relationships/pages\" "
				 "Target=\"pages/pages.xml\"/>"
				 "<Relationship Id=\"rId2\" Type=\"http://schemas.microsoft.com/visio/2010/relationships/windows\" "
				 "Target=\"windows.xml\"/></Relationships>"},
			// x2t crashes on a drawing with pages but no windows part (CDocumentFile::toPPTY checks pPages, then
			// writes pWindows): Visio always writes one
			{L"visio/windows.xml", "<Windows" + visio + " ClientWidth=\"1000\" ClientHeight=\"800\"/>"},
			{L"visio/pages/pages.xml",
			 "<Pages" + visio +
				 "><Page ID=\"0\" NameU=\"Page-1\" Name=\"Page-1\"><PageSheet/><Rel r:id=\"rId1\"/></Page></Pages>"},
			{L"visio/pages/_rels/pages.xml.rels",
			 rels +
				 "<Relationship Id=\"rId1\" Type=\"http://schemas.microsoft.com/visio/2010/relationships/page\" "
				 "Target=\"page1.xml\"/></Relationships>"},
			{L"visio/pages/page1.xml", "<PageContents" + visio + "/>"},
		};
		for (const auto& part : parts)
		{
			if (!WritePart(pkg, part.first, xml + part.second))
			{
				error = "cannot write " + U_TO_UTF8(part.first);
				return false;
			}
		}

		result = dir + FILE_SEPARATOR_STR L"minimal.vsdx";
		COfficeUtils zip(NULL);
		if (S_OK != zip.CompressFileOrDirectory(pkg, result))
		{
			error = "cannot zip the drawing";
			return false;
		}
		return true;
	}

	// Gives a test access to how much the stream has allocated
	class ProbeStream : public NSBinPptxRW::CBinaryFileWriter
	{
	public:
		_UINT32 Capacity() const
		{
			return m_lSize;
		}
	};
}

TEST(EditorBinMainTable, UnusedRoomIsZeroForXlsx)
{
	ExpectUnusedMainTableIsZero(L"xlsx2xlsb" FILE_SEPARATOR_STR L"simple1.xlsx", AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET);
}

TEST(EditorBinMainTable, UnusedRoomIsZeroForXlsxWithDrawing)
{
	ExpectUnusedMainTableIsZero(L"xlsx2bin" FILE_SEPARATOR_STR L"checkbox.xlsx", AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET);
}

// An XLSB source does not write records while it reads, so the file is written in one piece
TEST(EditorBinMainTable, UnusedRoomIsZeroForXlsb)
{
	ExpectUnusedMainTableIsZero(L"xlsb2xlsx" FILE_SEPARATOR_STR L"simple1.xlsb", AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET);
}

TEST(EditorBinMainTable, UnusedRoomIsZeroForOds)
{
	ExpectUnusedMainTableIsZero(L"ods2bin" FILE_SEPARATOR_STR L"plain.ods", AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET);
}

TEST(EditorBinMainTable, UnusedRoomIsZeroForDocx)
{
	ExpectUnusedMainTableIsZero(L"docx2bin" FILE_SEPARATOR_STR L"page_background_picture.docx",
								AVS_OFFICESTUDIO_FILE_CANVAS_WORD);
}

TEST(EditorBinMainTable, UnusedRoomIsZeroForPresentation)
{
	DirtyHeap dirty;
	std::vector<unsigned char> bin;
	std::string error;
	ASSERT_TRUE(ConvertToEditorBin(Fixture(L"odp2bin" FILE_SEPARATOR_STR L"notes-bareframe.odp"),
								   AVS_OFFICESTUDIO_FILE_CANVAS_PRESENTATION, bin, error)) << error;

	const MainTable table = ParsePresentationMainTable(bin);
	ASSERT_TRUE(table.valid) << table.problem;
	ExpectUnusedRoomIsZero(bin, table, "notes-bareframe.odp");
}

TEST(EditorBinMainTable, UnusedRoomIsZeroForVsdx)
{
	std::wstring vsdx;
	std::string error;
	ASSERT_TRUE(MakeMinimalVsdx(vsdx, error)) << error;

	DirtyHeap dirty;
	std::vector<unsigned char> bin;
	ASSERT_TRUE(ConvertToEditorBin(vsdx, AVS_OFFICESTUDIO_FILE_CANVAS_DRAW, bin, error)) << error;
	ASSERT_GE(bin.size(), 5u);
	ASSERT_EQ(std::string(bin.begin(), bin.begin() + 5), "VSDY;") << "not a drawing Editor.bin";

	const MainTable table = ParseMainTable(bin);
	ASSERT_TRUE(table.valid) << "minimal.vsdx: " << table.problem;
	bool hasDocument = false;
	for (const auto& entry : table.entries)
		if (entry.first == BinVsdxRW::c_oSerTableTypes::Document)
			hasDocument = true;
	EXPECT_TRUE(hasDocument) << "no Document table: x2t did not read the drawing";
	ExpectUnusedRoomIsZero(bin, table, "minimal.vsdx");
}

// The glossary has a main table of its own, written inside the document's Glossary table
TEST(EditorBinMainTable, UnusedRoomIsZeroForDocxGlossary)
{
	std::wstring docx;
	std::string error;
	ASSERT_TRUE(MakeDocxWithGlossary(Fixture(L"docx2bin" FILE_SEPARATOR_STR L"page_background_picture.docx"), docx, error))
		<< error;

	DirtyHeap dirty;
	std::vector<unsigned char> bin;
	ASSERT_TRUE(ConvertToEditorBin(docx, AVS_OFFICESTUDIO_FILE_CANVAS_WORD, bin, error)) << error;

	const MainTable table = ParseMainTable(bin);
	ASSERT_TRUE(table.valid) << table.problem;
	ExpectUnusedRoomIsZero(bin, table, "document");

	size_t glossary = 0;
	for (const auto& entry : table.entries)
		if (entry.first == BinDocxRW::c_oSerTableTypes::Glossary)
			glossary = entry.second;
	ASSERT_NE(glossary, 0u) << "the document has no Glossary table: the glossary was not read";

	const MainTable nested = ParseMainTableAt(bin, glossary);
	ASSERT_TRUE(nested.valid) << "glossary: " << nested.problem;
	ExpectUnusedRoomIsZero(bin, nested, "glossary");
}

// The glossary's main table starts where the document's tables end, which can be just before the end of the
// stream's first 1 MB buffer (see RoomNearTheBufferEndGrowsTheBuffer). Clearing its room without growing the buffer
// first (a raw memset) writes up to 640 bytes past the buffer: glibc then aborts on the damaged heap ("corrupted
// double-linked list"). If it does not, the buffer grows while the first entry is written and the new buffer is
// copied only up to that entry, so the rest of the room holds whatever the heap held, not zeros.
TEST(EditorBinMainTable, UnusedRoomIsZeroForDocxGlossaryAtTheBufferEnd)
{
	const std::wstring source = Fixture(L"docx2bin" FILE_SEPARATOR_STR L"page_background_picture.docx");
	const long long bufferEnd = 1024 * 1024;
	// The buffer grows inside the room when the count byte and the first entry's type still fit before its end and
	// the entry's 4-byte offset does not: the main table starts 2 to 6 bytes before the end
	const long long nearest = 2;
	const long long farthest = 6;
	const long long target = bufferEnd - 4;

	DirtyHeap dirty;
	std::vector<unsigned char> bin;
	std::string error;
	// Converts the document padded with `padding` characters; returns where its glossary's main table starts, or 0
	auto glossaryAt = [&](long long padding) -> long long
	{
		std::wstring docx;
		if (!MakeDocxWithGlossary(source, docx, error, static_cast<size_t>(padding)) ||
			!ConvertToEditorBin(docx, AVS_OFFICESTUDIO_FILE_CANVAS_WORD, bin, error))
			return 0;
		const MainTable table = ParseMainTable(bin);
		if (!table.valid)
		{
			error = table.problem;
			return 0;
		}
		for (const auto& entry : table.entries)
			if (entry.first == BinDocxRW::c_oSerTableTypes::Glossary)
				return static_cast<long long>(entry.second);
		error = "the document has no Glossary table";
		return 0;
	};
	auto inWindow = [&](long long at) { return bufferEnd - at >= nearest && bufferEnd - at <= farthest; };

	// Two conversions give how far one character of padding moves the glossary; then aim for the target
	const long long padding0 = 100000;
	const long long at0 = glossaryAt(padding0);
	ASSERT_NE(at0, 0) << error;
	long long padding = 300000;
	long long at = glossaryAt(padding);
	ASSERT_NE(at, 0) << error;
	const double perCharacter = double(at - at0) / double(padding - padding0);
	ASSERT_GT(perCharacter, 0.5) << "the padding does not move the glossary";
	for (int attempt = 0; attempt < 8 && !inWindow(at); ++attempt)
	{
		long long step = std::llround(double(target - at) / perCharacter);
		if (step == 0)
			step = target > at ? 1 : -1;
		padding += step;
		ASSERT_GT(padding, 0);
		at = glossaryAt(padding);
		ASSERT_NE(at, 0) << error;
	}
	ASSERT_TRUE(inWindow(at)) << "could not start the glossary 2 to 6 bytes before the end of the 1 MB buffer: it "
							  << "starts at " << at << " with " << padding << " characters of padding";

	const MainTable nested = ParseMainTableAt(bin, static_cast<size_t>(at));
	ASSERT_TRUE(nested.valid) << "glossary: " << nested.problem;
	ExpectUnusedRoomIsZero(bin, nested,
						   "glossary " + std::to_string(bufferEnd - at) + " bytes before the end of the buffer");
}

// The document server can also ask for Editor.bin as base64 text; the main table is then at the start of the
// decoded data
TEST(EditorBinMainTable, UnusedRoomIsZeroForXlsxInBase64)
{
	ExpectUnusedMainTableIsZeroInBase64(L"xlsx2xlsb" FILE_SEPARATOR_STR L"simple1.xlsx",
										AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET);
}

TEST(EditorBinMainTable, UnusedRoomIsZeroForDocxInBase64)
{
	ExpectUnusedMainTableIsZeroInBase64(L"docx2bin" FILE_SEPARATOR_STR L"page_background_picture.docx",
										AVS_OFFICESTUDIO_FILE_CANVAS_WORD);
}

TEST(EditorBinMainTable, UnusedRoomIsZeroForPresentationInBase64)
{
	ExpectUnusedMainTableIsZeroInBase64(L"odp2bin" FILE_SEPARATOR_STR L"notes-bareframe.odp",
										AVS_OFFICESTUDIO_FILE_CANVAS_PRESENTATION);
}

// The workbook, document and Visio writers reserve their main table with ReserveZeroed. The glossary's main table
// starts wherever the document's tables end, which can be a few bytes before the end of the stream's buffer: the
// room must then grow the buffer, not run past it.
TEST(EditorBinMainTable, RoomNearTheBufferEndGrowsTheBuffer)
{
	ProbeStream stream;

	// The first write allocates a 1 MB buffer; fill it up to 100 bytes before its end
	const _UINT32 firstBuffer = 1024 * 1024;
	const std::vector<BYTE> filler(firstBuffer - 100, 0x11);
	stream.WriteBYTEArray(filler.data(), filler.size());
	ASSERT_EQ(stream.Capacity(), firstBuffer) << "the stream no longer starts with a 1 MB buffer; adjust the filler";
	const _UINT32 start = stream.GetPosition();

	stream.ReserveZeroed(kReservedRoom);

	ASSERT_GE(stream.Capacity(), start + kReservedRoom) << "the reserved room ends past the buffer";
	EXPECT_EQ(stream.GetPosition(), start) << "the stream is not back at the start of the room";
	const BYTE* data = stream.GetBuffer();
	EXPECT_EQ(data[0], 0x11) << "the data before the room was not kept when the buffer grew";
	EXPECT_EQ(data[start - 1], 0x11) << "the data before the room was not kept when the buffer grew";
	size_t nonZero = 0;
	for (size_t i = start; i < start + kReservedRoom; ++i)
		if (data[i] != 0)
			++nonZero;
	EXPECT_EQ(nonZero, 0u) << "bytes of the reserved room are not zero";
}
