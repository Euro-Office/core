/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

// DDE and OLE links (<ddeLink>, <oleLink> in an external link part) saved as XLSB and read back. The xlsb reader tried
// the external workbook grammar first on every link; a failed read does not rewind, so on a DDE or OLE link it used up
// the records of the first item and every item of the link was lost. Now the link type in BrtBeginSupBook picks the
// grammar.
// The xlsb writer left out records the items need: BrtSupNameStart of an item without a name and BrtSupNameBits of an
// item with none of its flags set (the item was lost when the file was read again, and with it every later item of
// the link), and BrtSupNameValueStart of the cached values of a DDE item. With rows or cols on <values> it wrote them
// through a null pointer and the conversion stopped; otherwise the values were lost when the file was read again. Now
// these records are always written, with the schema defaults (name "0" for a DDE item, flags false, rows and cols 1)
// for what the item does not set.
// The cached values themselves were never written: the writer compared the value type of <value t> with record ids,
// so no type matched. Now each value is written as the record of its type (t defaults to "n"); a number or boolean
// that cannot be read gives 0 or false, an unknown error text #N/A, and rows and cols are kept in the range of xlsb.
// A BrtBeginSupBook too short for its link type left the type unset and the reader stopped the conversion when it
// looked at it (in BrtBeginSupBook and in BrtSupNameBits of the items); now those records are read without it.

#include "common.h"

#include "../../DesktopEditor/common/Directory.h"
#include "../../OfficeUtils/src/OfficeUtils.h"

#include <gtest/gtest.h>

#if !defined(_WIN32)
#include <unistd.h>
#endif

#include <cstdint>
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
	const std::string kDdeLink = "<ddeLink ddeService=\"Excel\" ddeTopic=\"C:\\a.xls\"><ddeItems>";
	const std::string kDdeLinkEnd = "</ddeItems></ddeLink>";
	// An OLE link needs the relationship of its r:id.
	const std::string kOleLink = "<oleLink r:id=\"rId1\" progId=\"Excel.Sheet.12\"><oleItems>";
	const std::string kOleLinkEnd = "</oleItems></oleLink>";
	const std::string kOleRels =
		"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
		"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
		"<Relationship Id=\"rId1\" Type=\"" +
		kRelationships + "/oleObject\" Target=\"file:///C:/a.xlsx\" TargetMode=\"External\"/></Relationships>";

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

	// simple1.xlsx with one external link part whose content is `linkElement` (a <ddeLink> or an <oleLink>);
	// `linkRels`, when not empty, becomes the relationships part of the external link.
	bool Source(const std::string& linkElement, const std::string& linkRels, std::wstring& source)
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
			kRelationships + "\">" + linkElement + "</externalLink>";
		const std::wstring links = pkg + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"externalLinks";
		if (!WriteText(workbookPath, workbook) || !WriteText(relsPath, rels) || !WriteText(typesPath, types) ||
			!WriteText(links + FILE_SEPARATOR_STR L"externalLink1.xml", link) ||
			(!linkRels.empty() && !WriteText(links + FILE_SEPARATOR_STR L"_rels" FILE_SEPARATOR_STR
											 L"externalLink1.xml.rels",
											 linkRels)))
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

#if GTEST_HAS_DEATH_TEST && !defined(_WIN32)
	// One conversion in a death-test child with a time limit, so a conversion that stops abnormally fails only this
	// test, not the whole suite. The child also keeps this process clean: the converter keeps data of a conversion in
	// static members that are never cleared (e.g. GlobalWorkbookInfo::arXti_External_static), and a conversion that
	// followed another one in the same process lost the external link part.
	// Needs the default "fast" death-test style: under "threadsafe" the child re-runs the test from its start with new
	// work folders and skips the earlier legs, so the file of the previous leg is not there.
	void ConvertInChild(const std::wstring& from, const std::wstring& to, const std::wstring& workDir)
	{
		ASSERT_EXIT(
			{
				alarm(30);
				std::string childError;
				const bool converted = ConvertTo(from, to, workDir, childError);
				if (!converted)
					fprintf(stderr, "%s\n", childError.c_str());
				_exit(converted ? 0 : 1);
			},
			::testing::ExitedWithCode(0), "");
	}
#endif

	// xlsx -> xlsb -> xlsx, each leg in its own child; the text of the external link part read back.
	void ThroughXlsb(const std::string& linkElement, const std::string& linkRels, std::string& link)
	{
#if GTEST_HAS_DEATH_TEST && !defined(_WIN32)
		std::wstring source;
		ASSERT_TRUE(Source(linkElement, linkRels, source));
		const std::wstring toXlsbDir = GetWorkDir();
		const std::wstring xlsb = toXlsbDir + FILE_SEPARATOR_STR + L"source.xlsb";
		ASSERT_NO_FATAL_FAILURE(ConvertInChild(source, xlsb, toXlsbDir));
		const std::wstring toXlsxDir = GetWorkDir();
		const std::wstring xlsx = toXlsxDir + FILE_SEPARATOR_STR + L"result.xlsx";
		ASSERT_NO_FATAL_FAILURE(ConvertInChild(xlsb, xlsx, toXlsxDir));
		std::string error;
		const std::wstring dir = GetWorkDir() + FILE_SEPARATOR_STR + L"unpacked";
		ASSERT_TRUE(Unpack(xlsx, dir, error)) << error;
		link = ReadFileBytes(dir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"externalLinks" FILE_SEPARATOR_STR
							 L"externalLink1.xml");
		ASSERT_FALSE(link.empty()) << "no external link after the round trip";
#else
		GTEST_SKIP() << "needs death tests";
#endif
	}

	// `part` (the records of an xlsb part) with the data of every BrtBeginSupBook (record type 360) cut to its first
	// `keep` bytes; "" if a record header cannot be read.
	std::string ShortenBeginSupBook(const std::string& part, size_t keep)
	{
		std::string out;
		size_t at = 0;
		const auto number = [&](size_t bytes, uint32_t& value)
		{
			value = 0;
			for (size_t i = 0; i < bytes; ++i)
			{
				if (at >= part.size())
					return false;
				const unsigned char c = static_cast<unsigned char>(part[at++]);
				value |= static_cast<uint32_t>(c & 0x7F) << (7 * i);
				if (!(c & 0x80))
					return true;
			}
			return true;
		};
		while (at < part.size())
		{
			const size_t start = at;
			uint32_t type = 0, size = 0;
			if (!number(2, type))
				return "";
			const size_t typeEnd = at;
			if (!number(4, size) || size > part.size() - at)
				return "";
			if (type != 360 || size <= keep)
				out += part.substr(start, at - start + size);
			else
			{
				out += part.substr(start, typeEnd - start);
				out += static_cast<char>(keep); // keep < 128: a one-byte size
				out += part.substr(at, keep);
			}
			at += size;
		}
		return out;
	}

	// xlsx -> xlsb, the BrtBeginSupBook of the external link cut to `keep` bytes, -> xlsx; each conversion in its own
	// child. Fails when the conversion back to xlsx stops, loses the sheet or keeps the link (it has no type).
	void ThroughShortBeginSupBook(const std::string& linkElement, const std::string& linkRels, size_t keep)
	{
#if GTEST_HAS_DEATH_TEST && !defined(_WIN32)
		std::wstring source;
		ASSERT_TRUE(Source(linkElement, linkRels, source));
		const std::wstring toXlsbDir = GetWorkDir();
		const std::wstring xlsb = toXlsbDir + FILE_SEPARATOR_STR + L"source.xlsb";
		ASSERT_NO_FATAL_FAILURE(ConvertInChild(source, xlsb, toXlsbDir));
		std::wstring shortened; // xlsb content under an .xlsx name: the converter goes by the content
		ASSERT_TRUE(TransformXlsxPart(xlsb, L"xl/externalLinks/externalLink1.bin",
									  [keep](const std::string& part)
									  {
										  const std::string shortened = ShortenBeginSupBook(part, keep);
										  if (shortened.empty())
											  ADD_FAILURE() << "cannot read the records of the external link part";
										  return shortened;
									  },
									  shortened));
		const std::wstring toXlsxDir = GetWorkDir();
		const std::wstring xlsx = toXlsxDir + FILE_SEPARATOR_STR + L"result.xlsx";
		ASSERT_NO_FATAL_FAILURE(ConvertInChild(shortened, xlsx, toXlsxDir));
		std::string error;
		const std::wstring dir = GetWorkDir() + FILE_SEPARATOR_STR + L"unpacked";
		ASSERT_TRUE(Unpack(xlsx, dir, error)) << error;
		EXPECT_NE(std::string::npos,
				  ReadFileBytes(dir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"worksheets" FILE_SEPARATOR_STR
								L"sheet1.xml")
					  .find("<sheetData"))
			<< "sheet lost";
		// The link without a type comes back empty: the part is there, the workbook keeps its reference to it.
		const std::string link = ReadFileBytes(dir + FILE_SEPARATOR_STR L"xl" FILE_SEPARATOR_STR L"externalLinks"
											   FILE_SEPARATOR_STR L"externalLink1.xml");
		EXPECT_NE(std::string::npos, link.find("<externalLink")) << "external link part lost";
		EXPECT_EQ(std::string::npos, link.find("<ddeLink")) << link;
		EXPECT_EQ(std::string::npos, link.find("<externalBook")) << link;
#else
		GTEST_SKIP() << "needs death tests";
#endif
	}

	// The attributes of the first <element> named `name`; `found` tells whether there is one.
	std::string ItemAttributes(const std::string& link, const std::string& element, const std::string& name,
							   bool& found)
	{
		const std::regex re("<" + element + " ([^>]*\\bname=\"" + name + "\"[^>]*)>");
		std::smatch m;
		found = std::regex_search(link, m, re);
		return found ? m[1].str() : "";
	}

	// The attributes of the <values> element of the DDE item "R1C1"; `found` tells whether the item has one.
	std::string ValuesAttributes(const std::string& link, bool& found)
	{
		const std::regex re("<ddeItem [^>]*name=\"R1C1\"[^>]*>\\s*<values([^>]*)>");
		std::smatch m;
		found = std::regex_search(link, m, re);
		return found ? m[1].str() : "";
	}

	// The cached values of the DDE item "R1C1" as "type:value" joined by "|", e.g. "n:1.5|str:abc|nil:".
	std::string Values(const std::string& link)
	{
		std::smatch m;
		if (!std::regex_search(link, m, std::regex("<ddeItem [^>]*name=\"R1C1\"[^>]*>\\s*<values[^>]*>(.*?)</values>")))
			return "";
		const std::string inner = m[1].str();
		const std::regex value("<value(?: t=\"([^\"]*)\")?\\s*(?:/>|>\\s*(?:<val[^>]*>([^<]*)</val>)?\\s*</value>)");
		std::string result;
		for (std::sregex_iterator it(inner.begin(), inner.end(), value), end; it != end; ++it)
		{
			if (!result.empty())
				result += "|";
			result += (*it)[1].str() + ":" + (*it)[2].str();
		}
		return result;
	}

	std::string Attribute(const std::string& attributes, const std::string& name)
	{
		std::smatch m;
		if (std::regex_search(attributes, m, std::regex("\\b" + name + "=\"([^\"]*)\"")))
			return m[1].str();
		return "";
	}
}

TEST(XlsbDdeLinks, KeepsDdeItem)
{
	std::string link;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(kDdeLink + "<ddeItem name=\"R1C1\" advise=\"1\"/>" + kDdeLinkEnd, "", link));
	if (IsSkipped())
		return;
	bool found = false;
	const std::string attributes = ItemAttributes(link, "ddeItem", "R1C1", found);
	ASSERT_TRUE(found) << "DDE item missing:\n" << link;
	EXPECT_EQ("1", Attribute(attributes, "advise")) << link;
}

TEST(XlsbDdeLinks, KeepsOleItem)
{
	std::string link;
	ASSERT_NO_FATAL_FAILURE(
		ThroughXlsb(kOleLink + "<oleItem name=\"Sheet1!R1C1\" advise=\"1\"/>" + kOleLinkEnd, kOleRels, link));
	if (IsSkipped())
		return;
	bool found = false;
	const std::string attributes = ItemAttributes(link, "oleItem", "Sheet1!R1C1", found);
	ASSERT_TRUE(found) << "OLE item missing:\n" << link;
	EXPECT_EQ("1", Attribute(attributes, "advise")) << link;
}

TEST(XlsbDdeLinks, KeepsDdeItemWithoutFlags)
{
	std::string link;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(kDdeLink + "<ddeItem name=\"R1C1\"/>" + kDdeLinkEnd, "", link));
	if (IsSkipped())
		return;
	bool found = false;
	ItemAttributes(link, "ddeItem", "R1C1", found);
	EXPECT_TRUE(found) << "DDE item missing:\n" << link;
}

TEST(XlsbDdeLinks, KeepsOleItemWithoutFlags)
{
	std::string link;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(kOleLink + "<oleItem name=\"Sheet1!R1C1\"/>" + kOleLinkEnd, kOleRels, link));
	if (IsSkipped())
		return;
	bool found = false;
	ItemAttributes(link, "oleItem", "Sheet1!R1C1", found);
	EXPECT_TRUE(found) << "OLE item missing:\n" << link;
}

// A DDE item without a name (CT_DdeItem: name defaults to "0") before another item.
TEST(XlsbDdeLinks, KeepsDdeItemWithoutName)
{
	std::string link;
	ASSERT_NO_FATAL_FAILURE(
		ThroughXlsb(kDdeLink + "<ddeItem advise=\"1\"/><ddeItem name=\"R2C2\"/>" + kDdeLinkEnd, "", link));
	if (IsSkipped())
		return;
	bool found = false;
	const std::string attributes = ItemAttributes(link, "ddeItem", "0", found);
	ASSERT_TRUE(found) << "DDE item without a name missing:\n" << link;
	EXPECT_EQ("1", Attribute(attributes, "advise")) << link;
	ItemAttributes(link, "ddeItem", "R2C2", found);
	EXPECT_TRUE(found) << "DDE item after it missing:\n" << link;
}

TEST(XlsbDdeLinks, ConvertsSizedValues)
{
	std::string link;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(kDdeLink +
											"<ddeItem name=\"R1C1\" advise=\"1\"><values rows=\"2\" cols=\"1\">"
											"<value t=\"n\"><val>1.5</val></value><value t=\"n\"><val>2.5</val></value>"
											"</values></ddeItem>" +
											kDdeLinkEnd,
										"", link));
	if (IsSkipped())
		return;
	bool found = false;
	const std::string attributes = ValuesAttributes(link, found);
	ASSERT_TRUE(found) << "DDE item or its values missing:\n" << link;
	EXPECT_EQ("2", Attribute(attributes, "rows")) << link;
	EXPECT_EQ("1", Attribute(attributes, "cols")) << link;
	EXPECT_EQ("n:1.5|n:2.5", Values(link)) << link;
}

TEST(XlsbDdeLinks, KeepsValuesWithoutSize)
{
	std::string link;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(kDdeLink +
											"<ddeItem name=\"R1C1\" advise=\"1\"><values>"
											"<value t=\"n\"><val>1.5</val></value></values></ddeItem>" +
											kDdeLinkEnd,
										"", link));
	if (IsSkipped())
		return;
	bool found = false;
	const std::string attributes = ValuesAttributes(link, found);
	ASSERT_TRUE(found) << "DDE item or its values missing:\n" << link;
	EXPECT_EQ("1", Attribute(attributes, "rows")) << link;
	EXPECT_EQ("1", Attribute(attributes, "cols")) << link;
	EXPECT_EQ("n:1.5", Values(link)) << link;
}

TEST(XlsbDdeLinks, KeepsValuesOfEveryType)
{
	std::string link;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(kDdeLink +
											"<ddeItem name=\"R1C1\" advise=\"1\"><values rows=\"1\" cols=\"13\">"
											"<value t=\"n\"><val>3</val></value><value t=\"b\"><val>1</val></value>"
											"<value t=\"b\"><val>0</val></value>"
											"<value t=\"e\"><val>#NULL!</val></value><value t=\"e\"><val>#DIV/0!</val></value>"
											"<value t=\"e\"><val>#VALUE!</val></value><value t=\"e\"><val>#REF!</val></value>"
											"<value t=\"e\"><val>#NAME?</val></value><value t=\"e\"><val>#NUM!</val></value>"
											"<value t=\"e\"><val>#N/A</val></value><value t=\"e\"><val>#GETTING_DATA</val></value>"
											"<value t=\"str\"><val>abc</val></value><value t=\"nil\"/>"
											"</values></ddeItem>" +
											kDdeLinkEnd,
										"", link));
	if (IsSkipped())
		return;
	EXPECT_EQ("n:3|b:1|b:0|e:#NULL!|e:#DIV/0!|e:#VALUE!|e:#REF!|e:#NAME?|e:#NUM!|e:#N/A|e:#GETTING_DATA|str:abc|nil:",
			  Values(link))
		<< link;
}

TEST(XlsbDdeLinks, WritesValuesItCannotRead)
{
	// No t: a number. Text that is no number, a number out of range, "inf" and "nan" give 0, "true" a true boolean,
	// an unknown error text #N/A; rows and cols outside the range of xlsb are clamped.
	std::string link;
	ASSERT_NO_FATAL_FAILURE(ThroughXlsb(kDdeLink +
											"<ddeItem name=\"R1C1\" advise=\"1\"><values rows=\"0\" cols=\"99999\">"
											"<value><val>2.5</val></value><value t=\"n\"><val>x</val></value>"
											"<value t=\"n\"><val>1e999</val></value><value t=\"n\"><val>inf</val></value>"
											"<value t=\"n\"><val>nan</val></value><value t=\"b\"><val>true</val></value>"
											"<value t=\"e\"><val>#OOPS</val></value>"
											"</values></ddeItem>" +
											kDdeLinkEnd,
										"", link));
	if (IsSkipped())
		return;
	bool found = false;
	const std::string attributes = ValuesAttributes(link, found);
	ASSERT_TRUE(found) << "DDE item or its values missing:\n" << link;
	EXPECT_EQ("1", Attribute(attributes, "rows")) << link;
	EXPECT_EQ("16384", Attribute(attributes, "cols")) << link;
	EXPECT_EQ("n:2.5|n:0|n:0|n:0|n:0|b:1|e:#N/A", Values(link)) << link;
}

TEST(XlsbDdeLinks, ReadsDdeLinkWithShortBeginSupBook)
{
	// 0 bytes, then 1 byte of the 2-byte link type. The item's BrtSupNameBits is read without the type as well.
	for (size_t keep : {0, 1})
	{
		SCOPED_TRACE(keep);
		ASSERT_NO_FATAL_FAILURE(
			ThroughShortBeginSupBook(kDdeLink + "<ddeItem name=\"R1C1\" advise=\"1\"/>" + kDdeLinkEnd, "", keep));
		if (IsSkipped())
			return;
	}
}

TEST(XlsbDdeLinks, ReadsWorkbookLinkWithShortBeginSupBook)
{
	const std::string rels =
		"<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
		"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
		"<Relationship Id=\"rId1\" Type=\"" +
		kRelationships + "/externalLinkPath\" Target=\"file:///C:/b.xlsx\" TargetMode=\"External\"/></Relationships>";
	const std::string book =
		"<externalBook r:id=\"rId1\"><sheetNames><sheetName val=\"Data\"/></sheetNames></externalBook>";
	for (size_t keep : {0, 1})
	{
		SCOPED_TRACE(keep);
		ASSERT_NO_FATAL_FAILURE(ThroughShortBeginSupBook(book, rels, keep));
		if (IsSkipped())
			return;
	}
}
