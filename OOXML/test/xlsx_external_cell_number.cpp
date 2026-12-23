/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// Number cells of an external workbook (<externalBook>...<cell t="n"><v>value</v></cell>) whose value is empty, has
// no number or is outside the range of double. The xlsb writer read the value with std::stod, which threw for these
// values (also for 5e-324, a valid double too small for a normal one) and stopped the conversion with no output. Now
// such a value gives 0, a tiny value keeps its value and an empty value gives an empty cell; the editor already
// opened these files. A cell without t is a number too (t defaults to n, Excel leaves it out for numbers), but the
// xlsb writer wrote it as text. A date cell (t="d"; the editor writes the serial number of a cached date) became an
// empty cell in XLSB, which has no date cell: a number now stays a number, any other value stays as text. Saved as
// XLSX from the editor, such a serial number was written with t="d", which wants an ISO 8601 date (LibreOffice skips
// these cells): it is now a number cell without t, as Excel writes it; an ISO 8601 date keeps t="d".

#include "common.h"

#include "../../Common/OfficeFileFormats.h"
#include "../../DesktopEditor/common/Directory.h"
#include "../../DesktopEditor/common/File.h"
#include "../../OfficeUtils/src/OfficeUtils.h"

#include <gtest/gtest.h>

#if !defined(_WIN32)
#include <unistd.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <regex>
#include <string>

namespace
{
	const std::wstring kSimple =
		L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2xlsb" FILE_SEPARATOR_STR L"simple1.xlsx";
	const std::string kRelationships = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";

	// A1 is a number; B1 has no number, C1 is empty, E1 and F1 are outside the range of double, D1 is the smallest
	// double (each stopped the conversion before).
	const std::string kCells = "<row r=\"1\">"
							   "<cell r=\"A1\" t=\"n\"><v>2.5</v></cell>"
							   "<cell r=\"B1\" t=\"n\"><v>x</v></cell>"
							   "<cell r=\"C1\" t=\"n\"><v></v></cell>"
							   "<cell r=\"D1\" t=\"n\"><v>5e-324</v></cell>"
							   "<cell r=\"E1\" t=\"n\"><v>1e-400</v></cell>"
							   "<cell r=\"F1\" t=\"n\"><v>1e999</v></cell>"
							   "</row>";

	// Cached numbers as Excel writes them: no t attribute.
	const std::string kUntypedCells = "<row r=\"1\">"
									  "<cell r=\"A1\"><v>42</v></cell>"
									  "<cell r=\"B1\"><v>-0.125</v></cell>"
									  "</row>";

	// Cached dates (t="d"): A1 and B1 as the editor writes them (the serial number), C1 an ISO 8601 date, D1 empty.
	const std::string kDateCells = "<row r=\"1\">"
								   "<cell r=\"A1\" t=\"d\"><v>45000</v></cell>"
								   "<cell r=\"B1\" t=\"d\"><v>45000.75</v></cell>"
								   "<cell r=\"C1\" t=\"d\"><v>2023-03-15T00:00:00</v></cell>"
								   "<cell r=\"D1\" t=\"d\"><v></v></cell>"
								   "</row>";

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

	// simple1.xlsx with an external workbook link whose cached sheet holds `cells`.
	bool Source(std::wstring& source, const std::string& cells)
	{
		const std::wstring dir = GetWorkDir();
		const std::wstring pkg = dir + FILE_SEPARATOR_STR + L"pkg";
		std::string error;
		if (!Unpack(kSimple, pkg, error))
		{
			ADD_FAILURE() << error;
			return false;
		}
		const std::wstring workbookPath = pkg + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"workbook.xml";
		const std::wstring relsPath =
			pkg + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"_rels" FILE_SEPARATOR_STR L"workbook.xml.rels";
		const std::wstring typesPath = pkg + FILE_SEPARATOR_STR L"[Content_Types].xml";
		std::string workbook = ReadFileBytes(workbookPath);
		std::string rels = ReadFileBytes(relsPath);
		std::string types = ReadFileBytes(typesPath);
		if (!Replace(workbook, "</sheets>",
					 "</sheets><externalReferences><externalReference r:id=\"rId9\"/></externalReferences>") ||
			!Replace(rels, "</Relationships>",
					 "<Relationship Id=\"rId9\" Type=\"" + kRelationships +
						 "/externalLink\" Target=\"externalLinks/externalLink1.xml\"/></Relationships>") ||
			!Replace(types, "</Types>",
					 "<Override PartName=\"/xl/externalLinks/externalLink1.xml\" ContentType=\"application/"
					 "vnd.openxmlformats-officedocument.spreadsheetml.externalLink+xml\"/></Types>"))
		{
			ADD_FAILURE() << "simple1.xlsx changed: cannot add the external link";
			return false;
		}
		const std::string link =
			"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
			"<externalLink xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" xmlns:r=\"" +
			kRelationships +
			"\"><externalBook r:id=\"rId1\"><sheetNames><sheetName val=\"S\"/></sheetNames><sheetDataSet>"
			"<sheetData sheetId=\"0\">" +
			cells + "</sheetData></sheetDataSet></externalBook></externalLink>";
		const std::string linkRels =
			"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
			"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
			"<Relationship Id=\"rId1\" Type=\"" +
			kRelationships + "/externalLinkPath\" Target=\"other.xlsx\" TargetMode=\"External\"/></Relationships>";
		const std::wstring links = pkg + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"externalLinks";
		if (!WriteText(workbookPath, workbook) || !WriteText(relsPath, rels) || !WriteText(typesPath, types) ||
			!WriteText(links + FILE_SEPARATOR_STR L"externalLink1.xml", link) ||
			!WriteText(links + FILE_SEPARATOR_STR L"_rels" FILE_SEPARATOR_STR L"externalLink1.xml.rels", linkRels))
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

	// The text of the external link part of `xlsx`.
	void ReadLink(const std::wstring& xlsx, std::string& link)
	{
		std::string error;
		const std::wstring dir = GetWorkDir() + FILE_SEPARATOR_STR + L"unpacked";
		ASSERT_TRUE(Unpack(xlsx, dir, error)) << error;
		// The part is found through its relationship: parts are numbered with a process-wide counter
		// (IFileContainer::m_mapEnumeratedGlobal) that a child inherits and that the xlsb conversions never reset, so
		// after an earlier conversion in this test binary the part is not externalLink1.xml.
		const std::wstring xl = dir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR;
		const std::string rels = ReadFileBytes(xl + L"_rels" FILE_SEPARATOR_STR L"workbook.xml.rels");
		std::smatch m;
		ASSERT_TRUE(std::regex_search(rels, m, std::regex("Type=\"[^\"]*/externalLink\"[^>]*Target=\"([^\"]+)\"")))
			<< "no external link relationship after the round trip:\n" << rels;
		link = ReadFileBytes(xl + UTF8_TO_U(m[1].str()));
		ASSERT_FALSE(link.empty()) << "no external link part " << m[1].str() << " after the round trip";
	}

	// One x2t run with formats given and a temp dir of its own.
	bool Convert(const std::wstring& from, const std::wstring& to, int formatFrom, int formatTo, std::string& error)
	{
		const int code = ConvertFile(CreateParamsFile(from, to, GetWorkDir(), formatFrom, formatTo));
		if (code != 0 || !NSFile::CFileBinary::Exists(to))
		{
			error = "x2t returned " + std::to_string(code) + " converting " + U_TO_UTF8(from) + " to " + U_TO_UTF8(to);
			return false;
		}
		return true;
	}

	// xlsx -> Editor.bin -> xlsx, as the editor opens and saves the workbook; the text of the external link part.
	void ThroughEditor(std::string& link, const std::string& cells)
	{
		std::wstring source;
		ASSERT_TRUE(Source(source, cells));
		const std::wstring dir = GetWorkDir();
		const std::wstring bin = dir + FILE_SEPARATOR_STR L"Editor.bin";
		const std::wstring xlsx = dir + FILE_SEPARATOR_STR L"saved.xlsx";
		std::string error;
		ASSERT_TRUE(Convert(source, bin, 0, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET, error)) << error;
		ASSERT_TRUE(Convert(bin, xlsx, AVS_OFFICESTUDIO_FILE_CANVAS_SPREADSHEET, AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSX,
							error))
			<< error;
		ReadLink(xlsx, link);
	}

	// xlsx -> xlsb -> xlsx; the text of the external link part read back. Each leg runs in its own death-test child
	// with a time limit: the xlsx -> xlsb leg aborted on these cells, which must fail this test, not the whole suite.
	// A failing leg prints the conversion error.
	void ThroughXlsb(std::string& link, const std::string& cells = kCells)
	{
#if GTEST_HAS_DEATH_TEST && !defined(_WIN32)
		std::wstring source;
		ASSERT_TRUE(Source(source, cells));
		const std::wstring toXlsbDir = GetWorkDir();
		const std::wstring xlsb = toXlsbDir + FILE_SEPARATOR_STR + L"source.xlsb";
		const std::wstring toXlsxDir = GetWorkDir();
		const std::wstring xlsx = toXlsxDir + FILE_SEPARATOR_STR + L"result.xlsx";
		ASSERT_EXIT(
			{
				alarm(30);
				std::string childError;
				const bool converted = ConvertTo(source, xlsb, toXlsbDir, childError);
				if (!converted)
					std::fprintf(stderr, "%s\n", childError.c_str());
				_exit(converted ? 0 : 1);
			},
			::testing::ExitedWithCode(0), "");
		ASSERT_EXIT(
			{
				alarm(30);
				std::string childError;
				const bool converted = ConvertTo(xlsb, xlsx, toXlsxDir, childError);
				if (!converted)
					std::fprintf(stderr, "%s\n", childError.c_str());
				_exit(converted ? 0 : 1);
			},
			::testing::ExitedWithCode(0), "");
		ReadLink(xlsx, link);
#else
		GTEST_SKIP() << "needs death tests";
#endif
	}

	// The <v> text of the external cell `ref`; `found` tells whether the cell exists at all, `attributes` gets the
	// attributes of its <cell> element.
	std::string Value(const std::string& link, const std::string& ref, bool& found, std::string* attributes = nullptr)
	{
		const std::regex re("<cell r=\"" + ref + "\"([^>]*?)(/>|>([\\s\\S]*?)</cell>)");
		std::smatch m;
		found = std::regex_search(link, m, re);
		if (!found)
			return "";
		if (attributes)
			*attributes = m[1].str();
		const std::string body = m[3].str();
		std::smatch v;
		if (std::regex_search(body, v, std::regex("<v[^>]*>([^<]*)</v>")))
			return v[1].str();
		return "";
	}

	void ExpectNumber(const std::string& link, const std::string& ref, double expected)
	{
		bool found = false;
		const std::string value = Value(link, ref, found);
		ASSERT_TRUE(found) << ref << " missing:\n" << link;
		ASSERT_FALSE(value.empty()) << ref << " has no value";
		EXPECT_EQ(expected, std::strtod(value.c_str(), nullptr)) << ref << " = " << value;
	}

	// The cell holds `expected` as a number: t is n or left out.
	void ExpectTypedNumber(const std::string& link, const std::string& ref, double expected)
	{
		ExpectNumber(link, ref, expected);
		bool found = false;
		std::string attributes;
		Value(link, ref, found, &attributes);
		std::smatch t;
		if (std::regex_search(attributes, t, std::regex("\\bt=\"([^\"]*)\"")))
		{
			EXPECT_EQ("n", t[1].str()) << ref << " is not a number:\n" << link;
		}
	}
}

TEST(XlsxExternalCellNumber, ConvertsInvalidNumbersToXlsb)
{
	std::string link;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(link));
	if (IsSkipped())
		return;
	ExpectNumber(link, "A1", 2.5);
	ExpectNumber(link, "B1", 0);
	bool found = false;
	EXPECT_TRUE(Value(link, "C1", found).empty()) << "C1 should have no value:\n" << link;
	EXPECT_TRUE(found) << "C1 missing:\n" << link;
	ExpectNumber(link, "D1", std::strtod("5e-324", nullptr));
	ExpectNumber(link, "E1", 0);
	ExpectNumber(link, "F1", 0);
}

TEST(XlsxExternalCellNumber, KeepsNumbersWithoutTypeInXlsb)
{
	std::string link;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(link, kUntypedCells));
	if (IsSkipped())
		return;
	ExpectTypedNumber(link, "A1", 42);
	ExpectTypedNumber(link, "B1", -0.125);
}

TEST(XlsxExternalCellNumber, KeepsDatesInXlsb)
{
	std::string link;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(link, kDateCells));
	if (IsSkipped())
		return;
	ExpectTypedNumber(link, "A1", 45000);
	ExpectTypedNumber(link, "B1", 45000.75);
	bool found = false;
	std::string attributes;
	EXPECT_EQ("2023-03-15T00:00:00", Value(link, "C1", found, &attributes)) << "C1 lost its value:\n" << link;
	EXPECT_TRUE(found) << "C1 missing:\n" << link;
	EXPECT_NE(std::string::npos, attributes.find("t=\"str\"")) << "C1 is not text:\n" << link;
	EXPECT_TRUE(Value(link, "D1", found).empty()) << "D1 should have no value:\n" << link;
	EXPECT_TRUE(found) << "D1 missing:\n" << link;
}

TEST(XlsxExternalCellNumber, WritesDateSerialsAsNumbersInXlsx)
{
	std::string link;
	ASSERT_NO_FATAL_FAILURE(ThroughEditor(link, kDateCells));
	ExpectTypedNumber(link, "A1", 45000);
	ExpectTypedNumber(link, "B1", 45000.75);
	bool found = false;
	std::string attributes;
	EXPECT_EQ("2023-03-15T00:00:00", Value(link, "C1", found, &attributes)) << "C1 lost its value:\n" << link;
	EXPECT_TRUE(found) << "C1 missing:\n" << link;
	EXPECT_NE(std::string::npos, attributes.find("t=\"d\"")) << "C1 is no longer a date:\n" << link;
	EXPECT_TRUE(Value(link, "D1", found, &attributes).empty()) << "D1 should have no value:\n" << link;
	EXPECT_TRUE(found) << "D1 missing:\n" << link;
	EXPECT_NE(std::string::npos, attributes.find("t=\"d\"")) << "D1 is no longer a date:\n" << link;
}
