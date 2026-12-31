/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> xlsb -> xlsx: defined names of an external workbook (<externalBook><definedNames>). In xlsb every external
// name is the record sequence BrtSupNameStart BrtSupNameFmla BrtSupNameBits BrtSupNameEnd. The writer left out
// BrtSupNameFmla for a name without refersTo and BrtSupNameBits for a name without sheetId (workbook scope, the usual
// case), and the reader then dropped the whole link: sheet names, names and cached values. The reader also took the
// one-based sheet index of BrtSupNameBits (0 = workbook scope) as the zero-based sheetId. The refersTo of a name
// (BrtSupNameFmla) is a cell or range of the external workbook; the writer parsed it against the sheets of this
// workbook and wrote #NAME? instead of an ExtPtgRef3D / ExtPtgArea3D.

#include "common.h"

#include "../../DesktopEditor/common/File.h"

#include "../../OfficeUtils/src/OfficeUtils.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <regex>
#include <string>

namespace
{
	const std::wstring kSimple =
		L"ExampleFiles" FILE_SEPARATOR_STR L"xlsx2xlsb" FILE_SEPARATOR_STR L"simple1.xlsx";
	const std::string kRelationships = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";

	// Rate: workbook scope (no sheetId) with a formula; Tax: scope of the second sheet of the external workbook, no
	// formula (not defined there).
	const std::string kNames = "<definedNames>"
							   "<definedName name=\"Rate\" refersTo=\"=Data!$C$3\"/>"
							   "<definedName name=\"Tax\" sheetId=\"1\"/>"
							   "</definedNames>";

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

	// Names whose refersTo is a cell or range of the external workbook, in the forms Excel writes: a block, a relative
	// cell, a quoted sheet name, a sheet name in other case, a range with rows above 32768.
	const std::string kRefNames = "<definedNames>"
								  "<definedName name=\"Block\" refersTo=\"=Data!$A$1:$B$2\"/>"
								  "<definedName name=\"Near\" refersTo=\"=Other!B4\"/>"
								  "<definedName name=\"Spaced\" refersTo=\"='My Data'!$D$5\"/>"
								  "<definedName name=\"Lower\" refersTo=\"=data!$C$4\"/>"
								  "<definedName name=\"High\" refersTo=\"=Data!$A$40000:$B$65536\"/>"
								  "</definedNames>";

	// simple1.xlsx with an external workbook link: sheets Data, Other and My Data, the names `names`, Data!C3 = 7
	// cached.
	bool Source(std::wstring& source, const std::string& names)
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
			"\"><externalBook r:id=\"rId1\"><sheetNames><sheetName val=\"Data\"/><sheetName val=\"Other\"/>"
			"<sheetName val=\"My Data\"/></sheetNames>" +
			names +
			"<sheetDataSet><sheetData sheetId=\"0\"><row r=\"3\"><cell r=\"C3\" t=\"n\"><v>7</v></cell></row>"
			"</sheetData></sheetDataSet></externalBook></externalLink>";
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

	// xlsx -> xlsb -> xlsx; the text of the external link part read back.
	void ThroughXlsb(std::string& link, const std::string& names = kNames)
	{
		std::wstring source;
		ASSERT_TRUE(Source(source, names));
		std::string error;
		const std::wstring toXlsbDir = GetWorkDir();
		const std::wstring xlsb = toXlsbDir + FILE_SEPARATOR_STR + L"source.xlsb";
		ASSERT_TRUE(ConvertTo(source, xlsb, toXlsbDir, error)) << error;
		const std::wstring toXlsxDir = GetWorkDir();
		const std::wstring xlsx = toXlsxDir + FILE_SEPARATOR_STR + L"result.xlsx";
		ASSERT_TRUE(ConvertTo(xlsb, xlsx, toXlsxDir, error)) << error;
		const std::wstring dir = GetWorkDir() + FILE_SEPARATOR_STR + L"unpacked";
		ASSERT_TRUE(Unpack(xlsx, dir, error)) << error;
		// The part is found through its relationship: the writer numbers parts per process, so inside this test
		// binary (several conversions in one process) it is not externalLink1.xml.
		const std::string rels = ReadFileBytes(dir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"_rels" FILE_SEPARATOR_STR
											   L"workbook.xml.rels");
		std::smatch m;
		ASSERT_TRUE(std::regex_search(rels, m, std::regex("Type=\"[^\"]*/externalLink\"[^>]*Target=\"([^\"]+)\"")))
			<< "no external link relationship after the round trip:\n" << rels;
		link = ReadFileBytes(dir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR + UTF8_TO_U(m[1].str()));
		ASSERT_FALSE(link.empty()) << "no external link part " << m[1].str() << " after the round trip";
	}

	// The attributes of the external name `name` (the text between "<definedName" and "/>"); `found` tells whether
	// the name exists.
	std::string NameAttributes(const std::string& link, const std::string& name, bool& found)
	{
		std::smatch m;
		found = std::regex_search(link, m, std::regex("<definedName([^>]*\\sname=\"" + name + "\"[^>]*?)/?>"));
		return found ? m[1].str() : "";
	}
}

TEST(XlsbExternalNames, KeepsTheLinkAndTheNames)
{
	std::string link;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(link));
	EXPECT_NE(std::string::npos, link.find("<sheetName val=\"Data\"/>")) << link;
	EXPECT_NE(std::string::npos, link.find("<sheetName val=\"Other\"/>")) << link;
	EXPECT_NE(std::string::npos, link.find("<cell r=\"C3\"")) << "cached value lost:\n" << link;

	bool found = false;
	const std::string rate = NameAttributes(link, "Rate", found);
	EXPECT_TRUE(found) << "Rate missing:\n" << link;
	EXPECT_EQ(std::string::npos, rate.find("sheetId")) << "Rate has workbook scope: " << rate;
	EXPECT_NE(std::string::npos, rate.find("refersTo=\"=Data!$C$3\"")) << "Rate keeps its formula: " << rate;

	const std::string tax = NameAttributes(link, "Tax", found);
	EXPECT_TRUE(found) << "Tax missing:\n" << link;
	EXPECT_NE(std::string::npos, tax.find("sheetId=\"1\"")) << "Tax has the scope of the second sheet: " << tax;
	EXPECT_EQ(std::string::npos, tax.find("refersTo")) << "Tax has no formula: " << tax;
}

TEST(XlsbExternalNames, KeepsReferencesOfTheExternalWorkbook)
{
	std::string link;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(link, kRefNames));
	// As the attribute text of the written part: the writer escapes ' as &apos;.
	const std::pair<const char*, const char*> expected[] = {
		{"Block", "=Data!$A$1:$B$2"},
		{"Near", "=Other!B4"},
		{"Spaced", "=&apos;My Data&apos;!$D$5"},
		{"Lower", "=Data!$C$4"},
		{"High", "=Data!$A$40000:$B$65536"},
	};
	for (const auto& name : expected)
	{
		bool found = false;
		const std::string attributes = NameAttributes(link, name.first, found);
		EXPECT_TRUE(found) << name.first << " missing:\n" << link;
		EXPECT_NE(std::string::npos, attributes.find(std::string("refersTo=\"") + name.second + "\""))
			<< name.first << " should refer to " << name.second << ": " << attributes;
	}
}
