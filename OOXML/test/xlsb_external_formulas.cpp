/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> xlsb -> xlsx: formulas that refer to cells of another workbook ([1]Data!$B$2). The XLSB writer had no
// parse for the [n] book prefix and wrote such a formula as #NAME?. It also wrote one SupSelf record per XTI, so the
// external books (appended after them) were never at the SUP index the [n] of a formula names.

#include "common.h"

#include "../../DesktopEditor/common/File.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../OfficeUtils/src/OfficeUtils.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <regex>
#include <string>
#include <tuple>
#include <vector>

namespace
{
	const std::wstring kSimple =
		L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2xlsb" FILE_SEPARATOR_STR L"simple1.xlsx";
	const std::string kRelationships = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";
	const std::string kMain = "http://schemas.openxmlformats.org/spreadsheetml/2006/main";

	// Row 5 of the first sheet: references into book 1 (sheets Data, My Data) and book 2 (sheet Prices), and one
	// into the second sheet of this workbook.
	const std::string kFormulas[] = {
		"[1]Data!$B$2",
		"SUM([1]Data!A1:B2)",
		"'[1]My Data'!A1",
		"[2]Prices!C3",
		"Second!C4",
	};

	// Also in row 5, after kFormulas: a sheet that book 1 does not have, and a book this workbook does not link to.
	// Both are #REF! in the xlsb (itabFirst -1), and must read back as #REF!, not as a cell of this workbook.
	const std::string kMissing[] = {
		"[1]Missing!$B$2",
		"[3]Data!$B$2",
	};

	// H5: an error reference into the missing sheet. Read back it is #REF! once, not #REF!#REF!.
	const std::string kMissingError = "[1]Missing!#REF!";

	// I5: book 0 with no sheet name. In OOXML [0] is this workbook, but without a sheet the reference names no cell.
	// It matched the internal XTIs (book 0, no sheet name) and read back as a sheet of this workbook; now it is #NAME?.
	const std::string kBookZero = "'[0]'!$B$2";

	// J5, K5: references to a deleted sheet, as Excel writes them and as the reader now reads a missing sheet or book.
	// The writer took #REF! as an error operand and the cell after it as a second operand, with no operator between.
	const std::string kDeletedSheet[] = {
		"#REF!$C$3",
		"SUM(#REF!A1:B2)",
	};

	// L5, M5: workbook-level names of book 1. Tax is its second name, so the name index is checked too.
	const std::string kNames[] = {
		"[1]!Rate",
		"[1]!Tax*2",
	};

	// N5: a name book 1 does not have. It has no name index: #NAME?.
	const std::string kMissingName = "[1]!Nope";

	const unsigned kBrtSupBookSrc = 355;
	const unsigned kBrtSupSelf = 357;
	const unsigned kBrtExternSheet = 362;

	bool Replace(std::string& text, const std::string& what, const std::string& with)
	{
		const size_t at = text.find(what);
		if (at == std::string::npos)
			return false;
		text.replace(at, what.size(), with);
		return true;
	}

	bool WriteText(const std::wstring& path, const std::string& text)
	{
		std::filesystem::create_directories(std::filesystem::path(path).parent_path());
		std::ofstream out(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
		out << text;
		return static_cast<bool>(out);
	}

	std::string ExternalLink(const std::string& sheetNames, const std::string& definedNames = "")
	{
		return "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
			   "<externalLink xmlns=\"" + kMain + "\" xmlns:r=\"" + kRelationships +
			   "\"><externalBook r:id=\"rId1\"><sheetNames>" + sheetNames + "</sheetNames>" +
			   (definedNames.empty() ? "" : "<definedNames>" + definedNames + "</definedNames>") +
			   "<sheetDataSet><sheetData sheetId=\"0\"><row r=\"2\"><cell r=\"B2\" t=\"n\"><v>7</v>"
			   "</cell></row></sheetData></sheetDataSet></externalBook></externalLink>";
	}

	std::string LinkRels(const std::string& target)
	{
		return "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
			   "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
			   "<Relationship Id=\"rId1\" Type=\"" + kRelationships + "/externalLinkPath\" Target=\"" + target +
			   "\" TargetMode=\"External\"/></Relationships>";
	}

	// simple1.xlsx with a second sheet, two external workbook links and the formulas kFormulas in row 5. With
	// `localNames`, this workbook also has the defined names LocalA and LocalB. `book1Names` go before the names Rate
	// and Tax of book 1.
	bool Source(std::wstring& source, const bool localNames = false, const std::string& book1Names = "")
	{
		const std::wstring dir = GetWorkDir();
		const std::wstring pkg = dir + FILE_SEPARATOR_STR + L"pkg";
		std::string error;
		if (!Unpack(kSimple, pkg, error))
		{
			ADD_FAILURE() << error;
			return false;
		}
		const std::wstring xl = pkg + FILE_SEPARATOR_STR L"xl";
		const std::wstring workbookPath = xl + FILE_SEPARATOR_STR L"workbook.xml";
		const std::wstring relsPath = xl + FILE_SEPARATOR_STR L"_rels" FILE_SEPARATOR_STR L"workbook.xml.rels";
		const std::wstring typesPath = pkg + FILE_SEPARATOR_STR L"[Content_Types].xml";
		const std::wstring sheets = xl + FILE_SEPARATOR_STR L"worksheets";
		std::string workbook = ReadFileBytes(workbookPath);
		std::string rels = ReadFileBytes(relsPath);
		std::string types = ReadFileBytes(typesPath);
		const std::string second = ReadFileBytes(sheets + FILE_SEPARATOR_STR L"sheet1.xml");
		std::string first = second;

		std::string row = "<row r=\"5\">";
		char column = 'A';
		for (const std::string& formula : kFormulas)
			row += std::string("<c r=\"") + column++ + "5\"><f>" + formula + "</f><v>0</v></c>";
		for (const std::string& formula : kMissing)
			row += std::string("<c r=\"") + column++ + "5\"><f>" + formula + "</f><v>0</v></c>";
		for (const std::string& formula : {kMissingError, kBookZero})
			row += std::string("<c r=\"") + column++ + "5\"><f>" + formula + "</f><v>0</v></c>";
		for (const std::string& formula : kDeletedSheet)
			row += std::string("<c r=\"") + column++ + "5\"><f>" + formula + "</f><v>0</v></c>";
		for (const std::string& formula : kNames)
			row += std::string("<c r=\"") + column++ + "5\"><f>" + formula + "</f><v>0</v></c>";
		row += std::string("<c r=\"") + column++ + "5\"><f>" + kMissingName + "</f><v>0</v></c>";
		row += "</row>";

		std::string definedNames;
		if (localNames)
			definedNames = "<definedNames><definedName name=\"LocalA\">Second!$A$1</definedName>"
						   "<definedName name=\"LocalB\">Second!$A$2</definedName></definedNames>";
		const std::string override = "<Override PartName=\"/xl/";
		const std::string linkType =
			"\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.externalLink+xml\"/>";
		if (!Replace(first, "</row></sheetData>", "</row>" + row + "</sheetData>") ||
			!Replace(workbook, "</sheets>",
					 "<sheet name=\"Second\" sheetId=\"2\" r:id=\"rId8\"/></sheets><externalReferences>"
					 "<externalReference r:id=\"rId9\"/><externalReference r:id=\"rId10\"/></externalReferences>" +
						 definedNames) ||
			!Replace(rels, "</Relationships>",
					 "<Relationship Id=\"rId8\" Type=\"" + kRelationships +
						 "/worksheet\" Target=\"worksheets/sheet2.xml\"/>"
						 "<Relationship Id=\"rId9\" Type=\"" + kRelationships +
						 "/externalLink\" Target=\"externalLinks/externalLink1.xml\"/>"
						 "<Relationship Id=\"rId10\" Type=\"" + kRelationships +
						 "/externalLink\" Target=\"externalLinks/externalLink2.xml\"/></Relationships>") ||
			!Replace(types, "</Types>",
					 override + "worksheets/sheet2.xml\" ContentType=\"application/"
								"vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>" +
						 override + "externalLinks/externalLink1.xml" + linkType + override +
						 "externalLinks/externalLink2.xml" + linkType + "</Types>"))
		{
			ADD_FAILURE() << "simple1.xlsx changed: cannot add the sheet, the links or the formulas";
			return false;
		}
		const std::wstring links = xl + FILE_SEPARATOR_STR L"externalLinks";
		const std::wstring linkRels = links + FILE_SEPARATOR_STR L"_rels" FILE_SEPARATOR_STR;
		if (!WriteText(workbookPath, workbook) || !WriteText(relsPath, rels) || !WriteText(typesPath, types) ||
			!WriteText(sheets + FILE_SEPARATOR_STR L"sheet1.xml", first) ||
			!WriteText(sheets + FILE_SEPARATOR_STR L"sheet2.xml", second) ||
			!WriteText(links + FILE_SEPARATOR_STR L"externalLink1.xml",
					   ExternalLink("<sheetName val=\"Data\"/><sheetName val=\"My Data\"/>",
									book1Names + "<definedName name=\"Rate\" refersTo=\"=Data!$C$3\"/>"
									"<definedName name=\"Tax\" refersTo=\"=Data!$C$4\"/>")) ||
			!WriteText(linkRels + L"externalLink1.xml.rels", LinkRels("data.xlsx")) ||
			!WriteText(links + FILE_SEPARATOR_STR L"externalLink2.xml",
					   ExternalLink("<sheetName val=\"Prices\"/>")) ||
			!WriteText(linkRels + L"externalLink2.xml.rels", LinkRels("prices.xlsx")))
		{
			ADD_FAILURE() << "cannot write the edited package";
			return false;
		}
		source = dir + FILE_SEPARATOR_STR L"source.xlsx";
		COfficeUtils zip(NULL);
		if (S_OK != zip.CompressFileOrDirectory(pkg, source))
		{
			ADD_FAILURE() << "cannot zip the edited package";
			return false;
		}
		return true;
	}

	// xlsx -> xlsb -> xlsx: the unpacked xlsb and the text of every worksheet part of the result (found through the
	// relationships: the writer numbers parts per process, so names differ between tests of this binary). With
	// `editor`, the xlsb is saved the way the editor saves it: xlsx -> Editor.bin -> xlsb.
	void ThroughXlsb(std::wstring& xlsbDir, std::string& worksheets, const bool editor = false,
					 const std::string& book1Names = "")
	{
		std::wstring source;
		ASSERT_TRUE(Source(source, false, book1Names));
		std::string error;
		const std::wstring toXlsbDir = GetWorkDir();
		const std::wstring xlsb = toXlsbDir + FILE_SEPARATOR_STR + L"source.xlsb";
		if (editor)
		{
			const std::wstring bin = GetWorkDir() + FILE_SEPARATOR_STR + L"Editor.bin";
			ASSERT_EQ(0, ConvertFile(CreateParamsFile(source, bin, GetWorkDir(), 0,
													  AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET)))
				<< "xlsx -> Editor.bin";
			ASSERT_EQ(0, ConvertFile(CreateParamsFile(bin, xlsb, toXlsbDir, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET,
													  AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSB)))
				<< "Editor.bin -> xlsb";
		}
		else
			ASSERT_TRUE(ConvertTo(source, xlsb, toXlsbDir, error)) << error;
		xlsbDir = GetWorkDir() + FILE_SEPARATOR_STR + L"xlsb";
		ASSERT_TRUE(Unpack(xlsb, xlsbDir, error)) << error;

		const std::wstring toXlsxDir = GetWorkDir();
		const std::wstring xlsx = toXlsxDir + FILE_SEPARATOR_STR + L"result.xlsx";
		ASSERT_TRUE(ConvertTo(xlsb, xlsx, toXlsxDir, error)) << error;
		const std::wstring dir = GetWorkDir() + FILE_SEPARATOR_STR + L"unpacked";
		ASSERT_TRUE(Unpack(xlsx, dir, error)) << error;
		const std::string rels = ReadFileBytes(dir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"_rels" FILE_SEPARATOR_STR
											   L"workbook.xml.rels");
		const std::regex worksheet("Type=\"[^\"]*/worksheet\"[^>]*Target=\"([^\"]+)\"");
		for (std::sregex_iterator it(rels.begin(), rels.end(), worksheet), end; it != end; ++it)
			worksheets += ReadFileBytes(dir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR + UTF8_TO_U((*it)[1].str()));
		ASSERT_FALSE(worksheets.empty()) << "no worksheet after the round trip:\n" << rels;
		worksheets = std::regex_replace(worksheets, std::regex("&apos;"), "'");
	}

	bool ReadVarUInt(const std::string& data, size_t& pos, int maxBytes, unsigned& value)
	{
		value = 0;
		for (int i = 0; i < maxBytes; ++i)
		{
			if (pos >= data.size())
				return false;
			const unsigned char byte = static_cast<unsigned char>(data[pos++]);
			value |= static_cast<unsigned>(byte & 0x7F) << (7 * i);
			if (!(byte & 0x80))
				return true;
		}
		return false;
	}

	int32_t Int32(const std::string& data, size_t pos)
	{
		uint32_t value = 0;
		for (size_t i = 0; i < 4; ++i)
			value |= static_cast<uint32_t>(static_cast<unsigned char>(data[pos + i])) << (8 * i);
		return static_cast<int32_t>(value);
	}

	// The SUP record types (BrtSupSelf, BrtSupBookSrc) of workbook.bin in file order, and the XTIs of BrtExternSheet
	// as (iSupBook, itabFirst, itabLast).
	bool Externals(const std::string& data, std::vector<unsigned>& sups,
				   std::vector<std::tuple<int32_t, int32_t, int32_t>>& xtis)
	{
		size_t pos = 0;
		while (pos < data.size())
		{
			unsigned recordType = 0, size = 0;
			if (!ReadVarUInt(data, pos, 2, recordType) || !ReadVarUInt(data, pos, 4, size) ||
				size > data.size() - pos)
				return false;
			if (recordType == kBrtSupSelf || recordType == kBrtSupBookSrc)
				sups.push_back(recordType);
			if (recordType == kBrtExternSheet)
			{
				if (size < 4)
					return false;
				const uint32_t count = static_cast<uint32_t>(Int32(data, pos));
				if (count > (size - 4) / 12)
					return false;
				for (uint32_t i = 0; i < count; ++i)
					xtis.emplace_back(Int32(data, pos + 4 + 12 * i), Int32(data, pos + 8 + 12 * i),
									  Int32(data, pos + 12 + 12 * i));
			}
			pos += size;
		}
		return true;
	}

	// The parsed formula (rgce) of the cell at zero-based row and column in the worksheet parts of the unpacked xlsb,
	// from its BrtFmlaString, BrtFmlaNum, BrtFmlaBool or BrtFmlaError record. Fails unless exactly one part has one.
	bool FormulaTokens(const std::wstring& xlsbDir, const uint32_t row, const uint32_t column, std::string& rgce)
	{
		const std::filesystem::path sheets =
			std::filesystem::path(xlsbDir) / "xl" / "worksheets";
		int found = 0;
		for (const auto& entry : std::filesystem::directory_iterator(sheets))
		{
			if (entry.path().extension() != ".bin")
				continue;
			const std::string data = ReadFileBytes(entry.path().wstring());
			size_t pos = 0;
			int32_t currentRow = -1;
			while (pos < data.size())
			{
				unsigned recordType = 0, size = 0;
				if (!ReadVarUInt(data, pos, 2, recordType) || !ReadVarUInt(data, pos, 4, size) ||
					size > data.size() - pos)
					return false;
				const std::string record = data.substr(pos, size);
				pos += size;
				if (recordType == 0 && size >= 4) // BrtRowHdr
					currentRow = Int32(record, 0);
				if (recordType < 8 || recordType > 11 || size < 8 || currentRow != static_cast<int32_t>(row) ||
					static_cast<uint32_t>(Int32(record, 0)) != column)
					continue;
				size_t at = 8; // Cell: column, iStyleRef and flags
				if (recordType == 9) // BrtFmlaNum: Xnum
					at += 8;
				else if (recordType != 8) // BrtFmlaBool, BrtFmlaError: one byte
					at += 1;
				else if (size >= at + 4) // BrtFmlaString: XLWideString
					at += 4 + 2 * static_cast<size_t>(static_cast<uint32_t>(Int32(record, at)));
				at += 2; // grbitFlags
				if (size < at + 4)
					return false;
				const uint32_t cce = static_cast<uint32_t>(Int32(record, at));
				if (cce > size - at - 4)
					return false;
				rgce = record.substr(at + 4, cce);
				++found;
			}
		}
		return found == 1;
	}
}

TEST(XlsbExternalFormulas, KeepTheReferencesToOtherWorkbooks)
{
	std::wstring xlsbDir;
	std::string worksheets;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(xlsbDir, worksheets));
	for (const std::string& formula : kFormulas)
		EXPECT_NE(std::string::npos, worksheets.find("<f>" + formula + "</f>"))
			<< formula << " lost after the round trip:\n" << worksheets;
}

TEST(XlsbExternalFormulas, BookNIsSupN)
{
	std::wstring xlsbDir;
	std::string worksheets;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(xlsbDir, worksheets));
	const std::string workbook = ReadFileBytes(xlsbDir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"workbook.bin");
	ASSERT_FALSE(workbook.empty());
	std::vector<unsigned> sups;
	std::vector<std::tuple<int32_t, int32_t, int32_t>> xtis;
	ASSERT_TRUE(Externals(workbook, sups, xtis)) << "workbook.bin is cut short";

	// One SupSelf for this workbook, then the two books in the order of externalReferences.
	EXPECT_EQ((std::vector<unsigned>{kBrtSupSelf, kBrtSupBookSrc, kBrtSupBookSrc}), sups);

	const auto has = [&](int32_t sup, int32_t first, int32_t last) {
		return std::find(xtis.begin(), xtis.end(), std::make_tuple(sup, first, last)) != xtis.end();
	};
	EXPECT_TRUE(has(0, 0, 0)) << "first sheet of this workbook";
	EXPECT_TRUE(has(0, 1, 1)) << "Second";
	EXPECT_TRUE(has(1, 0, 0)) << "[1]Data";
	EXPECT_TRUE(has(1, 1, 1)) << "[1]My Data";
	EXPECT_TRUE(has(2, 0, 0)) << "[2]Prices";
	for (const auto& xti : xtis)
		EXPECT_LT(std::get<0>(xti), 3) << "an XTI points past the SUP records";
}

// A missing sheet or book is written as an XTI with itabFirst -1. The reader skipped -1: the missing book came back
// as $B$2 (a cell of this workbook), the missing sheet as rId2!$B$2.
TEST(XlsbExternalFormulas, MissingSheetOrBookReadsBackAsRef)
{
	std::wstring xlsbDir;
	std::string worksheets;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(xlsbDir, worksheets));
	const std::string workbook = ReadFileBytes(xlsbDir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"workbook.bin");
	std::vector<unsigned> sups;
	std::vector<std::tuple<int32_t, int32_t, int32_t>> xtis;
	ASSERT_TRUE(Externals(workbook, sups, xtis)) << "workbook.bin is cut short";
	const auto has = [&](int32_t sup, int32_t first, int32_t last) {
		return std::find(xtis.begin(), xtis.end(), std::make_tuple(sup, first, last)) != xtis.end();
	};
	EXPECT_TRUE(has(1, -1, -1)) << "[1]Missing";
	EXPECT_TRUE(has(0, -1, -1)) << "[3]Data";

	size_t refs = 0;
	for (size_t at = worksheets.find("<f>#REF!$B$2</f>"); at != std::string::npos;
		 at = worksheets.find("<f>#REF!$B$2</f>", at + 1))
		++refs;
	EXPECT_EQ(2u, refs) << worksheets;
	EXPECT_EQ(std::string::npos, worksheets.find("<f>$B$2</f>")) << worksheets;
	EXPECT_EQ(std::string::npos, worksheets.find("<f>rId")) << worksheets;
}

// The formula of cell <ref> in the worksheets, or "" when the cell has none.
static std::string FormulaOf(const std::string& worksheets, const std::string& ref)
{
	const size_t cell = worksheets.find("<c r=\"" + ref + "\"");
	if (cell == std::string::npos)
		return "";
	const size_t end = worksheets.find("</c>", cell);
	const size_t f = worksheets.find("<f>", cell);
	if (f == std::string::npos || f > end)
		return "";
	return worksheets.substr(f + 3, worksheets.find("</f>", f) - f - 3);
}

TEST(XlsbExternalFormulas, ErrorReferenceToMissingSheetReadsBackAsOneRef)
{
	std::wstring xlsbDir;
	std::string worksheets;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(xlsbDir, worksheets));
	EXPECT_EQ("#REF!", FormulaOf(worksheets, "H5")) << kMissingError << "\n" << worksheets;
}

TEST(XlsbExternalFormulas, BookZeroIsNotThisWorkbook)
{
	std::wstring xlsbDir;
	std::string worksheets;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(xlsbDir, worksheets));
	const std::string formula = FormulaOf(worksheets, "I5");
	EXPECT_EQ(std::string::npos, formula.find("Second")) << kBookZero << " -> " << formula;
	EXPECT_EQ(std::string::npos, formula.find("\xD0\x9B")) << kBookZero << " -> " << formula; // the first sheet, Л...
	EXPECT_NE("$B$2", formula) << kBookZero;
	EXPECT_EQ("#NAME?", formula) << kBookZero;
}

TEST(XlsbExternalFormulas, DeletedSheetReferenceKeepsItsCell)
{
	std::wstring xlsbDir;
	std::string worksheets;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(xlsbDir, worksheets));
	EXPECT_EQ(kDeletedSheet[0], FormulaOf(worksheets, "J5")) << worksheets;
	EXPECT_EQ(kDeletedSheet[1], FormulaOf(worksheets, "K5")) << worksheets;
}

// The editor keeps the links in Editor.bin. Saved as xlsb they were written as xml parts, which the xlsb reader
// does not read as links: a reference into book 1 came back as rId1!$B$2.
TEST(XlsbExternalFormulas, EditorSavesTheLinksAsBinaryParts)
{
	std::wstring xlsbDir;
	std::string worksheets;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(xlsbDir, worksheets, true));

	const std::wstring relsDir = xlsbDir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"_rels";
	const std::string rels = ReadFileBytes(relsDir + FILE_SEPARATOR_STR L"workbook.bin.rels");
	const std::regex link("Type=\"[^\"]*/externalLink\"[^>]*Target=\"([^\"]+)\"");
	std::vector<std::string> targets;
	for (std::sregex_iterator it(rels.begin(), rels.end(), link), end; it != end; ++it)
		targets.push_back((*it)[1].str());
	ASSERT_EQ(2u, targets.size()) << rels;
	for (const std::string& target : targets)
		EXPECT_TRUE(std::regex_match(target, std::regex("externalLinks/externalLink\\d+\\.bin"))) << target;

	for (const std::string& formula : kFormulas)
		EXPECT_NE(std::string::npos, worksheets.find("<f>" + formula + "</f>"))
			<< formula << " lost after the round trip:\n" << worksheets;
}

// [1]!Rate was written as #NAME?. It is a PtgNameX through an XTI with book 1 and itabFirst -2 (the book itself), and
// the name index counts the names of book 1. The reader looked the index up among the names of this workbook and
// kept the relationship id as the book: it now reads [1]!Rate back.
TEST(XlsbExternalFormulas, NamesOfAnotherWorkbook)
{
	for (const bool editor : {false, true})
	{
		std::wstring xlsbDir;
		std::string worksheets;
		ASSERT_NO_FATAL_FAILURE(ThroughXlsb(xlsbDir, worksheets, editor));
		EXPECT_EQ(kNames[0], FormulaOf(worksheets, "L5")) << (editor ? "editor" : "convert") << "\n" << worksheets;
		EXPECT_EQ(kNames[1], FormulaOf(worksheets, "M5")) << (editor ? "editor" : "convert") << "\n" << worksheets;

		const std::string workbook =
			ReadFileBytes(xlsbDir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"workbook.bin");
		std::vector<unsigned> sups;
		std::vector<std::tuple<int32_t, int32_t, int32_t>> xtis;
		ASSERT_TRUE(Externals(workbook, sups, xtis)) << "workbook.bin is cut short";
		EXPECT_EQ(1, std::count(xtis.begin(), xtis.end(), std::make_tuple(1, -2, -2)))
			<< "one XTI for book 1 itself" << (editor ? " (editor)" : "");
		EXPECT_EQ("#NAME?", FormulaOf(worksheets, "N5")) << kMissingName << (editor ? " (editor)" : "");
	}
}

// [1]!Rate is the workbook-level name of book 1. When book 1 also has a sheet-scoped Rate before it, the PtgNameX
// took the first Rate, the sheet-scoped one (name index 1); it now takes the workbook-level one (index 2). The
// reader does not look at the scope, so only the name index in the sheet part shows it.
TEST(XlsbExternalFormulas, WorkbookNameBeforeSheetScopedName)
{
	for (const bool editor : {false, true})
	{
		std::wstring xlsbDir;
		std::string worksheets;
		ASSERT_NO_FATAL_FAILURE(ThroughXlsb(xlsbDir, worksheets, editor,
											"<definedName name=\"Rate\" refersTo=\"=Data!$C$9\" sheetId=\"0\"/>"));
		const char* route = editor ? "editor" : "convert";
		EXPECT_EQ(kNames[0], FormulaOf(worksheets, "L5")) << route << "\n" << worksheets;

		const std::string workbook =
			ReadFileBytes(xlsbDir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"workbook.bin");
		std::vector<unsigned> sups;
		std::vector<std::tuple<int32_t, int32_t, int32_t>> xtis;
		ASSERT_TRUE(Externals(workbook, sups, xtis)) << "workbook.bin is cut short";
		const auto book1 = std::find(xtis.begin(), xtis.end(), std::make_tuple(1, -2, -2));
		ASSERT_NE(xtis.end(), book1) << "no XTI for book 1 itself (" << route << ")";
		const auto ixti = static_cast<unsigned>(book1 - xtis.begin());

		// PtgNameX: ptg (0x39, 0x59 or 0x79), ixti (2 bytes), nameindex (4 bytes); L5 is row 4, column 11.
		const auto nameIndexAt = [&](const uint32_t column, uint32_t& nameIndex) {
			std::string rgce;
			if (!FormulaTokens(xlsbDir, 4, column, rgce) || rgce.size() < 7 || (rgce[0] & 0x1F) != 0x19)
				return false;
			const unsigned xti = static_cast<unsigned char>(rgce[1]) | static_cast<unsigned char>(rgce[2]) << 8;
			nameIndex = static_cast<uint32_t>(Int32(rgce, 3));
			return xti == ixti;
		};
		uint32_t rate = 0, tax = 0;
		ASSERT_TRUE(nameIndexAt(11, rate)) << "L5 is no PtgNameX through book 1 (" << route << ")";
		EXPECT_EQ(2u, rate) << "[1]!Rate is the second name of book 1, the first is sheet-scoped (" << route << ")";
		ASSERT_TRUE(nameIndexAt(12, tax)) << "M5 is no PtgNameX through book 1 (" << route << ")";
		EXPECT_EQ(3u, tax) << "[1]!Tax (" << route << ")";
	}
}

// XLS has no external books. [1]!Rate was written as a PtgNameX through this workbook's own SUPBOOK and read back as a
// defined name of this workbook (#REF!LocalA); it stays #NAME?, as it was before names of other workbooks were kept.
TEST(XlsbExternalFormulas, XlsKeepsNoNamesOfOtherWorkbooks)
{
	std::wstring source;
	ASSERT_TRUE(Source(source, true));
	std::string error;
	const std::wstring xls = GetWorkDir() + FILE_SEPARATOR_STR + L"source.xls";
	ASSERT_TRUE(ConvertTo(source, xls, GetWorkDir(), error)) << error;
	const std::wstring xlsx = GetWorkDir() + FILE_SEPARATOR_STR + L"result.xlsx";
	ASSERT_TRUE(ConvertTo(xls, xlsx, GetWorkDir(), error)) << error;
	const std::wstring dir = GetWorkDir() + FILE_SEPARATOR_STR + L"unpacked";
	ASSERT_TRUE(Unpack(xlsx, dir, error)) << error;
	const std::string rels = ReadFileBytes(dir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"_rels" FILE_SEPARATOR_STR
										   L"workbook.xml.rels");
	const std::regex worksheet("Type=\"[^\"]*/worksheet\"[^>]*Target=\"([^\"]+)\"");
	std::string worksheets;
	for (std::sregex_iterator it(rels.begin(), rels.end(), worksheet), end; it != end; ++it)
		worksheets += ReadFileBytes(dir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR + UTF8_TO_U((*it)[1].str()));
	ASSERT_FALSE(worksheets.empty()) << "no worksheet after xlsx -> xls -> xlsx:\n" << rels;

	EXPECT_EQ("#NAME?", FormulaOf(worksheets, "L5")) << kNames[0] << "\n" << worksheets;
	EXPECT_EQ("#NAME?", FormulaOf(worksheets, "M5")) << kNames[1] << "\n" << worksheets;
}
