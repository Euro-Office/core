/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// The sheetData scanner (OOXML/XlsxFormat/Worksheets/SheetDataScanner.h) has to write exactly what the libxml2 path
// writes. Each test reads a worksheet both ways through CWorksheet::read on the xlsx -> Editor.bin path and compares
// the XLSB records byte for byte. For any input the two must be equal: either the scanner declines and libxml2 reads
// the worksheet in both runs, or the scanner reads it and has to produce the same records.
//
// Hand-written cases cover each shape the scanner handles and each one it has to decline; a seeded generator and a
// mutator add volume; the xlsx files in ExampleFiles are converted to Editor.bin both ways (random GUIDs masked).

#include "common.h"

#include "../Binary/Presentation/BinaryFileReaderWriter.h"
#include "../XlsxFormat/Worksheets/SheetDataScanner.h"
#include "../XlsxFormat/Worksheets/Worksheet.h"
#include "../XlsxFormat/Xlsx.h"
#include "../../DesktopEditor/common/Directory.h"
#include "../../DesktopEditor/common/File.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <random>
#include <string>
#include <vector>

namespace
{
	using namespace OOX::Spreadsheet;

	const char* const c_sMain = "http://schemas.openxmlformats.org/spreadsheetml/2006/main";
	const std::string c_sDeclaration = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n";

	class CScannerSwitch
	{
	public:
		explicit CScannerSwitch(bool bOn)
		{
			SheetDataScan::SetEnabledOverride(bOn ? 1 : 0);
		}
		~CScannerSwitch()
		{
			SheetDataScan::SetEnabledOverride(-1);
		}
	};

	const std::wstring& ScratchDir()
	{
		static const std::wstring sDir = GetWorkDir();
		return sDir;
	}

	struct CSheetResult
	{
		std::string sRecords;     // what CSheetData wrote to the XLSB stream
		size_t nMergeCells = 0;   // read after sheetData: shows the rest of the worksheet was read too
		bool bSheetData = false;
	};

	CSheetResult ReadSheet(const std::string& sXml, bool bScanner)
	{
		CScannerSwitch oSwitch(bScanner);
		const std::wstring sSheet = ScratchDir() + FILE_SEPARATOR_STR + L"sheet1.xml";
		const std::wstring sRecords = ScratchDir() + FILE_SEPARATOR_STR + L"records.bin";
		{
			NSFile::CFileBinary oFile;
			EXPECT_TRUE(oFile.CreateFileW(sSheet));
			oFile.WriteFile((BYTE*)sXml.data(), (DWORD)sXml.size());
			oFile.CloseFile();
		}
		CSheetResult oResult;
		{
			NSBinPptxRW::CXlsbBinaryWriter oWriter;
			EXPECT_TRUE(oWriter.CreateFileW(sRecords));
			CXlsx oXlsx;
			oXlsx.m_pXlsbWriter = &oWriter;
			{
				CWorksheet oSheet(&oXlsx);
				oSheet.read(OOX::CPath(ScratchDir()), OOX::CPath(sSheet));
				oResult.bSheetData = oSheet.m_oSheetData.IsInit();
				if (oSheet.m_oMergeCells.IsInit())
					oResult.nMergeCells = oSheet.m_oMergeCells->m_arrItems.size();
			}
			oXlsx.m_pXlsbWriter = nullptr;
			oWriter.CloseFile();
		}
		oResult.sRecords = ReadFileBytes(sRecords);
		return oResult;
	}

	SheetDataScan::EResult CheckXml(const std::string& sXml)
	{
		SheetDataScan::CPlan oPlan;
		return SheetDataScan::Check(sXml.data(), sXml.size(), oPlan);
	}

	std::string Hex(const std::string& s, size_t nMax = 96)
	{
		static const char* c_sDigits = "0123456789abcdef";
		std::string sOut;
		for (size_t i = 0; i < s.size() && i < nMax; ++i)
		{
			sOut += c_sDigits[(unsigned char)s[i] >> 4];
			sOut += c_sDigits[(unsigned char)s[i] & 15];
		}
		return sOut;
	}

	// Both readers have to agree. Returns what the check says about the document.
	SheetDataScan::EResult ExpectSame(const std::string& sXml)
	{
		const CSheetResult oOld = ReadSheet(sXml, false);
		const CSheetResult oNew = ReadSheet(sXml, true);
		EXPECT_EQ(oOld.sRecords.size(), oNew.sRecords.size()) << sXml;
		EXPECT_TRUE(oOld.sRecords == oNew.sRecords) << "libxml2 " << Hex(oOld.sRecords) << "\nscanner " << Hex(oNew.sRecords) << "\n" << sXml;
		EXPECT_EQ(oOld.nMergeCells, oNew.nMergeCells) << sXml;
		EXPECT_EQ(oOld.bSheetData, oNew.bSheetData) << sXml;
		return CheckXml(sXml);
	}

	// A worksheet without the XML declaration.
	std::string Body(const std::string& sSheetData, const std::string& sBefore = "<dimension ref=\"A1:C3\"/>",
					 const std::string& sAfter = "<mergeCells count=\"1\"><mergeCell ref=\"A1:B1\"/></mergeCells><pageMargins left=\"0.7\" right=\"0.7\" top=\"0.75\" bottom=\"0.75\" header=\"0.3\" footer=\"0.3\"/>")
	{
		return std::string("<worksheet xmlns=\"") + c_sMain + "\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\""
			" xmlns:mc=\"http://schemas.openxmlformats.org/markup-compatibility/2006\" mc:Ignorable=\"x14ac\""
			" xmlns:x14ac=\"http://schemas.microsoft.com/office/spreadsheetml/2009/9/ac\">" +
			sBefore + "<sheetData>" + sSheetData + "</sheetData>" + sAfter + "</worksheet>";
	}
	std::string Sheet(const std::string& sSheetData, const std::string& sBefore = "<dimension ref=\"A1:C3\"/>",
					  const std::string& sAfter = "<mergeCells count=\"1\"><mergeCell ref=\"A1:B1\"/></mergeCells><pageMargins left=\"0.7\" right=\"0.7\" top=\"0.75\" bottom=\"0.75\" header=\"0.3\" footer=\"0.3\"/>")
	{
		return c_sDeclaration + Body(sSheetData, sBefore, sAfter);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Shapes the scanner reads. Each one also asserts that the scanner really took the document.

TEST(SheetDataScanner, TypicalExcelRows)
{
	const std::string sXml = Sheet(
		"<row r=\"1\" spans=\"1:3\" x14ac:dyDescent=\"0.25\">"
		"<c r=\"A1\" s=\"1\" t=\"s\"><v>0</v></c><c r=\"B1\"><v>3.5</v></c><c r=\"C1\" t=\"b\"><v>1</v></c></row>"
		"<row r=\"2\" spans=\"1:3\" ht=\"30\" customHeight=\"1\" x14ac:dyDescent=\"0.25\">"
		"<c r=\"A2\"><f>SUM(B1:B9)*2</f><v>7</v></c><c r=\"B2\" t=\"e\"><f>1/0</f><v>#DIV/0!</v></c>"
		"<c r=\"C2\" t=\"str\"><f>\"a\"&amp;\"b\"</f><v>ab</v></c></row>"
		"<row r=\"4\" s=\"2\" customFormat=\"1\" hidden=\"1\" outlineLevel=\"1\" collapsed=\"1\" thickBot=\"1\" thickTop=\"1\" ph=\"1\"/>");
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame(sXml));
}

TEST(SheetDataScanner, SharedAndArrayFormulas)
{
	const std::string sXml = Sheet(
		"<row r=\"1\"><c r=\"A1\"><f t=\"shared\" ref=\"A1:A3\" si=\"0\">B1+1</f><v>1</v></c>"
		"<c r=\"B1\"><f t=\"array\" ref=\"B1:B2\" aca=\"1\" ca=\"1\">{1;2}</f><v>1</v></c>"
		"<c r=\"C1\"><f t=\"dataTable\" ref=\"C1:C2\" dt2D=\"1\" dtr=\"1\" del1=\"1\" del2=\"1\" r1=\"D1\" r2=\"E1\" bx=\"1\"/><v>4</v></c></row>"
		"<row r=\"2\"><c r=\"A2\"><f t=\"shared\" si=\"0\"/><v>2</v></c><c r=\"B2\"><f t=\"shared\" si=\"0\"></f></c></row>");
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame(sXml));
}

TEST(SheetDataScanner, TextValuesAndWhitespace)
{
	// str values are trimmed unless xml:space="preserve"; formulas are always trimmed; _xHHHH_ escapes are decoded;
	// a value of blanks only is skipped for numbers; CR LF and lone CR become LF in text.
	const std::string sXml = Sheet(
		"<row r=\"1\">"
		"<c r=\"A1\" t=\"str\"><f> A1 &amp; \" x \" </f><v>  padded  </v></c>"
		"<c r=\"B1\" t=\"str\"><v xml:space=\"preserve\">  kept  </v></c>"
		"<c r=\"C1\" t=\"str\"><v>line_x000D_\r\nbreak\rlone\ttab</v></c>"
		"<c r=\"D1\" t=\"str\"><v></v></c><c r=\"E1\" t=\"str\"><v/></c><c r=\"F1\" t=\"str\"><v>   </v></c>"
		"<c r=\"G1\"><v> 12.5 </v></c><c r=\"H1\"><v> \t\r\n</v></c><c r=\"I1\"><v></v></c><c r=\"J1\"><v/></c>"
		"<c r=\"K1\" t=\"s\"><v>  7</v></c><c r=\"L1\" t=\"b\"><v>true</v></c><c r=\"M1\" t=\"e\"><v>#N/A</v></c>"
		"<c r=\"N1\" t=\"e\"><v>#BOGUS</v></c><c r=\"O1\" t=\"d\"><v>2026-12-09</v></c><c r=\"P1\" t=\"zzz\"><v>1</v></c>"
		"<c r=\"Q1\" t=\"inlineStr\"><v>inline without is</v></c>"
		"</row>");
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame(sXml));
}

TEST(SheetDataScanner, ReferencesAndUnicode)
{
	const std::string sXml = Sheet(
		"<row r=\"1\"><c r=\"A1\" t=\"str\"><f>IF(B1&lt;&gt;\"\",&quot;&apos;x&apos;&quot;,\"&#233;&#x20AC;&#x1F600;\")</f>"
		"<v>\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80 &#13;&#10;&#9;</v></c>"
		"<c r=\"B1\" t=\"str\"><v>\xE4\xB8\xAD\xE6\x96\x87 \xD0\xBA\xD0\xB8\xD1\x80</v></c></row>");
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame(sXml));
}

// CWorksheet::fromXML also reads a sheetData inside mc:AlternateContent/mc:Choice. The scanner takes only the one
// directly under the root, so a nested one that comes first must still be read by libxml2, and the root one by the
// scanner; handing the scan to the nested one would give it the root's rows and leave the root's sheetData empty.
TEST(SheetDataScanner, SheetDataInAlternateContentBeforeTheRootOne)
{
	const std::string sNested = "<dimension ref=\"A1:C5\"/><mc:AlternateContent><mc:Choice Requires=\"x14ac\"><sheetData>"
								"<row r=\"1\"><c r=\"A1\"><v>1</v></c><c r=\"B1\"><f>A1*2</f><v>2</v></c></row>"
								"</sheetData></mc:Choice></mc:AlternateContent>";
	const std::string sXml = Sheet("<row r=\"5\"><c r=\"A5\"><v>5</v></c><c r=\"C5\" t=\"str\"><v>root</v></c></row>", sNested);
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame(sXml));
	// The root's rows are what ends up written: the libxml2 path writes the nested rows, then the root rows.
	EXPECT_NE(std::string::npos, ReadSheet(sXml, true).sRecords.find(std::string("r\0o\0o\0t\0", 8)));
}

TEST(SheetDataScanner, AttributeNormalization)
{
	// Raw tab, LF and CR in attribute values become spaces (CR LF one space); character references stay as they are.
	const std::string sXml = Sheet(
		"<row r=\"1\"><c r=\"A1\"><f t=\"shared\" ref=\"A1:A2\tB1\" si=\"\r\n3\">B1</f><v>1</v></c>"
		"<c r=\"B1\" s=' 2'><v>2</v></c><c r=\"C1\"><f ref=\"C1&#10;D1\" si=\"&#x34;\" t='shared'>1</f></c></row>");
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame(sXml));
}

TEST(SheetDataScanner, MissingAndUnorderedReferences)
{
	// Without r, a row follows the previous row and a cell the previous cell.
	const std::string sXml = Sheet(
		"<row><c><v>1</v></c><c><v>2</v></c><c r=\"E1\"><v>3</v></c><c><v>4</v></c></row>"
		"<row r=\"10\"><c r=\"C10\"><v>5</v></c><c r=\"A10\"><v>6</v></c><c r=\"1A\"><v>7</v></c></row>"
		"<row/><row r=\"3\"/><row><c r=\"B12\"/><c/></row>");
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame(sXml));
}

TEST(SheetDataScanner, MetadataAndPhonetic)
{
	const std::string sXml = Sheet(
		"<row r=\"1\"><c r=\"A1\" cm=\"1\"><f t=\"array\" ref=\"A1\">SEQUENCE(3)</f><v>1</v></c>"
		"<c r=\"B1\" vm=\"2\" t=\"e\"><v>#VALUE!</v></c><c r=\"C1\" ph=\"1\" t=\"s\"><v>4</v></c></row>");
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame(sXml));
}

TEST(SheetDataScanner, UnknownElementsAreSkipped)
{
	const std::string sXml = Sheet(
		"\n  <extLst><ext uri=\"{X}\"><x14ac:foo a=\"1\"><bar/><row r=\"99\"><c r=\"A99\"><v>9</v></c></row></x14ac:foo></ext></extLst>\n"
		"  <row r=\"1\">\n    text at row level &amp; more\n    <extLst><ext uri=\"{Y}\"><c r=\"Z1\"><v>8</v></c></ext></extLst>\n"
		"    <c r=\"A1\">\n      <extLst><ext uri=\"{Z}\"><v>7</v></ext></extLst>\n      <v>1</v>\n    </c>\n  </row>\n");
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame(sXml));
}

TEST(SheetDataScanner, RepeatedChildren)
{
	// Two <v> or two <f> in one cell: the later one wins, as with libxml2.
	const std::string sXml = Sheet(
		"<row r=\"1\"><c r=\"A1\"><v>1</v><v>2</v></c><c r=\"B1\" t=\"str\"><v>a</v><v/></c>"
		"<c r=\"C1\"><f>1+1</f><f t=\"shared\" si=\"1\"/><v>3</v></c><c r=\"D1\"><v>4</v><f>2+2</f></c></row>");
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame(sXml));
}

TEST(SheetDataScanner, PrefixedSpreadsheetNamespace)
{
	const std::string sXml = std::string("<x:worksheet xmlns:x=\"") + c_sMain + "\"><x:sheetData>"
		"<x:row r=\"2\" x:spans=\"1:1\"><x:c r=\"A2\" t=\"str\"><x:f>1&amp;2</x:f><x:v>12</x:v></x:c></x:row>"
		"</x:sheetData><x:mergeCells><x:mergeCell ref=\"A1:B1\"/></x:mergeCells></x:worksheet>";
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame(sXml));
}

TEST(SheetDataScanner, PrologVariants)
{
	const std::string sBody = std::string("<worksheet xmlns=\"") + c_sMain + "\"><sheetData><row r=\"1\"><c r=\"A1\"><v>1</v></c></row></sheetData></worksheet>";
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame(sBody));
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame("\xEF\xBB\xBF" + sBody));
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame("<?xml version='1.0'?>" + sBody));
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame("\xEF\xBB\xBF<?xml version=\"1.0\" encoding=\"utf-8\"?>\r\n" + sBody + "\r\n"));
	// CXmlLiteReader::FromFile skips leading NUL, LF, tab and space before libxml2 sees the bytes.
	ExpectSame(std::string("\n\t  ", 4) + "<?xml version=\"1.0\"?>" + sBody);
	// It does not skip CR, so after "\r\n" the declaration is no longer at the start of what libxml2 reads.
	// SheetDataScan::CDocument::Prepare copies that trim; these fail if the two drift apart.
	// The scanner has to leave the first two to libxml2 and may take the others; CDocument applies the trim.
	const std::pair<std::string, bool> arCases[] = {
		{"\r\n<?xml version=\"1.0\" encoding=\"UTF-8\"?>" + sBody, false},
		{"\n\r\n<?xml version=\"1.0\"?>" + sBody, false},
		{"\r\n" + sBody, true},
		{std::string("\0\r\n", 3) + sBody, true}};
	for (const auto& oCase : arCases)
	{
		ExpectSame(oCase.first);
		SheetDataScan::CDocument oDocument;
		EXPECT_EQ(oCase.second, oDocument.OpenData(oCase.first.data(), oCase.first.size())) << Hex(oCase.first, 8);
	}
}

TEST(SheetDataScanner, LargeSheet)
{
	std::string sRows;
	for (int r = 1; r <= 3000; ++r)
	{
		sRows += "<row r=\"" + std::to_string(r) + "\" spans=\"1:4\">";
		sRows += "<c r=\"A" + std::to_string(r) + "\" s=\"3\"><v>" + std::to_string(r * 7) + "</v></c>";
		sRows += "<c r=\"B" + std::to_string(r) + "\"><f>A" + std::to_string(r) + "*2</f><v>" + std::to_string(r * 14) + "</v></c>";
		sRows += "<c r=\"C" + std::to_string(r) + "\" t=\"s\"><v>" + std::to_string(r % 17) + "</v></c>";
		sRows += "<c r=\"D" + std::to_string(r) + "\" t=\"str\"><f>\"r\"&amp;A" + std::to_string(r) + "</f><v>r" + std::to_string(r * 7) + "</v></c></row>";
	}
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame(Sheet(sRows)));
}

// CDocument::Open reads the first MiB of a bigger file on its own and leaves the file to libxml2 when "inlineStr"
// occurs there. Each case is over that size, so the rest of the file is read in a second step or not at all.
TEST(SheetDataScanner, FilesOverTheProbeSize)
{
	auto rows = [](int nFirst, int nCount) {
		std::string sRows;
		for (int r = nFirst; r < nFirst + nCount; ++r)
		{
			const std::string sR = std::to_string(r);
			sRows += "<row r=\"" + sR + "\"><c r=\"A" + sR + "\"><v>" + std::to_string(r * 3) + ".25</v></c><c r=\"B" + sR +
					 "\" t=\"str\"><f>A" + sR + "&amp;\"text\"</f><v>" + std::to_string(r * 3) + ".25text</v></c></row>";
		}
		return sRows;
	};
	const std::wstring sFile = ScratchDir() + FILE_SEPARATOR_STR + L"probe.xml";
	auto opens = [&sFile](const std::string& sXml) {
		NSFile::CFileBinary oFile;
		EXPECT_TRUE(oFile.CreateFileW(sFile));
		oFile.WriteFile((BYTE*)sXml.data(), (DWORD)sXml.size());
		oFile.CloseFile();
		SheetDataScan::CDocument oDocument;
		return oDocument.Open(sFile);
	};
	const std::string sInlineRow = "<row r=\"1\"><c r=\"A1\" t=\"inlineStr\"><is><t>head</t></is></c></row>";
	struct
	{
		std::string sXml;
		bool bScanned;
	} arCases[] = {
		// no inline string: read in two steps and scanned
		{Sheet(rows(1, 20000)), true},
		// POI style: inline strings in the first rows
		{Sheet(sInlineRow + rows(2, 20000)), false},
		// the word as a value in the first MiB, no inline string at all: left to libxml2 too
		{Sheet("<row r=\"1\"><c r=\"A1\" t=\"str\"><v>inlineStr</v></c></row>" + rows(2, 20000)), false},
		// the inline string after the first MiB: Check() refuses it
		{Sheet(rows(1, 20000) + "<row r=\"30000\"><c r=\"A30000\" t=\"inlineStr\"><is><t>tail</t></is></c></row>"), false}};
	for (const auto& oCase : arCases)
	{
		ASSERT_GT(oCase.sXml.size(), (size_t)(1 << 20) + 1000);
		ExpectSame(oCase.sXml);
		EXPECT_EQ(oCase.bScanned, opens(oCase.sXml)) << oCase.sXml.substr(0, 400);
	}
}

// ---------------------------------------------------------------------------------------------------------------------
// Documents the scanner leaves to libxml2. The output still has to be the same (both runs use libxml2).

TEST(SheetDataScanner, DeclinesShapesThatDependOnReaderDetails)
{
	// inline rich strings
	EXPECT_EQ(SheetDataScan::resultUnsupported,
			  ExpectSame(Sheet("<row r=\"1\"><c r=\"A1\" t=\"inlineStr\"><is><t>x</t></is></c></row>")));
	// an element inside <v> or <f>
	EXPECT_EQ(SheetDataScan::resultUnsupported, ExpectSame(Sheet("<row r=\"1\"><c r=\"A1\"><v>1<x/>2</v></c></row>")));
	EXPECT_EQ(SheetDataScan::resultUnsupported, ExpectSame(Sheet("<row r=\"1\"><c r=\"A1\"><f>1<x></x></f><v>1</v></c></row>")));
	// an empty <v> with xml:space (libxml2 leaves the reader on the attribute and skips the next node)
	EXPECT_EQ(SheetDataScan::resultUnsupported,
			  ExpectSame(Sheet("<row r=\"1\"><c r=\"A1\" t=\"str\"><v xml:space=\"preserve\"/><f>1</f></c></row>")));
}

TEST(SheetDataScanner, DeclinesMarkupOutsideTheSubset)
{
	const std::string sRow = "<row r=\"1\"><c r=\"A1\"><v>1</v></c></row>";
	EXPECT_EQ(SheetDataScan::resultUnsupported, ExpectSame(Sheet("<!-- note -->" + sRow)));
	EXPECT_EQ(SheetDataScan::resultUnsupported, ExpectSame(Sheet("<row r=\"1\"><c r=\"A1\" t=\"str\"><v><![CDATA[a<b]]></v></c></row>")));
	EXPECT_EQ(SheetDataScan::resultUnsupported, ExpectSame(Sheet("<?pi data?>" + sRow)));
	EXPECT_EQ(SheetDataScan::resultUnsupported, ExpectSame(Sheet(sRow, "<!-- before -->")));
	EXPECT_EQ(SheetDataScan::resultUnsupported,
			  ExpectSame("<?xml version=\"1.0\"?><!DOCTYPE worksheet [<!ENTITY e \"x\">]>" + Body(sRow)));
	EXPECT_EQ(SheetDataScan::resultUnsupported, ExpectSame(Sheet("<row r=\"1\"><c r=\"A1\" t=\"str\"><v>&nbsp;</v></c></row>")));
	EXPECT_EQ(SheetDataScan::resultUnsupported, ExpectSame(Sheet("<row r=\"1\"><c r=\"A1\" t=\"str\"><v>&#0;</v></c></row>")));
	EXPECT_EQ(SheetDataScan::resultUnsupported, ExpectSame(Sheet("<row r=\"1\"><c r=\"A1\" t=\"str\"><v>&#xD800;</v></c></row>")));
	EXPECT_EQ(SheetDataScan::resultUnsupported, ExpectSame(Sheet("<row r=\"1\"><q:c r=\"A1\"><v>1</v></q:c></row>")));   // undeclared prefix
	EXPECT_EQ(SheetDataScan::resultUnsupported, ExpectSame(Sheet("<row r=\"1\"><c r=\"A1\" r=\"B1\"><v>1</v></c></row>")));   // duplicate
	EXPECT_EQ(SheetDataScan::resultUnsupported, ExpectSame(Sheet("<row r=\"1\"><c r=\"A1\" x14ac:r=\"B1\"><v>1</v></c></row>")));
	// libxml2 reports a namespace error for the reserved namespace names and drops the declaration, so the row would
	// have no attributes for the reader but one for the scanner.
	EXPECT_EQ(SheetDataScan::resultUnsupported,
			  ExpectSame(Sheet("<row xmlns:q=\"http://www.w3.org/XML/1998/namespace\"><c r=\"A1\"><v>1</v></c></row>")));
	EXPECT_EQ(SheetDataScan::resultUnsupported,
			  ExpectSame(Sheet("<row xmlns:q=\"http://www.w3.org/2000/xmlns/\"><c r=\"A1\"><v>1</v></c></row>")));
	EXPECT_EQ(SheetDataScan::resultUnsupported,
			  ExpectSame(Sheet("<row xmlns=\"http://www.w3.org/2000/xmlns/\"><c r=\"A1\"><v>1</v></c></row>")));
	EXPECT_EQ(SheetDataScan::resultUnsupported,
			  ExpectSame(Sheet("<row xmlns:q=\"http://www.w3.org/XML/1998/&#110;amespace\"><c r=\"A1\"><v>1</v></c></row>")));
}

TEST(SheetDataScanner, DeclinesOtherEncodings)
{
	const std::string sXml = "<?xml version=\"1.0\" encoding=\"ISO-8859-1\"?>" + Body("<row r=\"1\"><c r=\"A1\" t=\"str\"><v>caf\xE9</v></c></row>");
	EXPECT_EQ(SheetDataScan::resultUnsupported, CheckXml(sXml));
	ExpectSame(sXml);
	SheetDataScan::CDocument oDocument;
	EXPECT_FALSE(oDocument.OpenData(sXml.data(), sXml.size()));
}

TEST(SheetDataScanner, NoSheetData)
{
	EXPECT_EQ(SheetDataScan::resultNoSheetData, ExpectSame(std::string("<worksheet xmlns=\"") + c_sMain + "\"><sheetData/></worksheet>"));
	EXPECT_EQ(SheetDataScan::resultNoSheetData, ExpectSame(std::string("<worksheet xmlns=\"") + c_sMain + "\"><dimension ref=\"A1\"/></worksheet>"));
	EXPECT_EQ(SheetDataScan::resultNoSheetData,
			  ExpectSame(std::string("<chartsheet xmlns=\"") + c_sMain + "\"><sheetData><row r=\"1\"/></sheetData></chartsheet>"));
	// an explicitly empty sheetData still writes the begin and end records
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame(std::string("<worksheet xmlns=\"") + c_sMain + "\"><sheetData></sheetData></worksheet>"));
	// only the first sheetData under the root is the scanner's; a second one is read by libxml2 as before
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame(std::string("<worksheet xmlns=\"") + c_sMain +
		"\"><sheetData><row r=\"1\"><c r=\"A1\"><v>1</v></c></row></sheetData><sheetData><row r=\"5\"><c r=\"B5\"><v>2</v></c></row></sheetData></worksheet>"));
}

TEST(SheetDataScanner, MalformedDocuments)
{
	const std::string sRow = "<row r=\"1\"><c r=\"A1\"><v>1</v></c></row><row r=\"2\"><c r=\"A2\"><v>2</v></c></row>";
	const std::vector<std::string> arBad = {
		Sheet("<row r=\"1\"><c r=\"A1\"><v>1</v></row>"),          // mismatched end tag
		Sheet(sRow + "<row r=\"3\"><c r=\"A3\"><v>3</v></c>"),         // unclosed row
		Sheet("<row r=\"1\"><c r=\"A1\"><v>1</v></c></row>", "", "<mergeCells><mergeCell ref=\"A1\"></mergeCells>"),   // bad suffix
		Sheet("<row r=\"1\"><c r=\"A1\" t=\"str\"><v>\xC3</v></c></row>"),   // truncated UTF-8
		Sheet("<row r=\"1\"><c r=\"A1\" t=\"str\"><v>\xED\xA0\x80</v></c></row>"),   // encoded surrogate
		Sheet("<row r=\"1\"><c r=\"A1\" t=\"str\"><v>\x01</v></c></row>"),   // control character
		Sheet("<row r=\"1\"><c r=\"A1\" t=\"str\"><v>a]]>b</v></c></row>"),
		Sheet("<row r=\"1\"><c r=\"A1\" t=\"str\"><v>a & b</v></c></row>"),
		Sheet("<row r=\"1\"><c r=\"A1\" s=\"1<\"><v>1</v></c></row>"),
		Sheet("<row r=\"1\"><c r=\"A1\"s=\"1\"><v>1</v></c></row>"),        // no space between attributes
		Sheet("<row r=\"1\"><c r=A1><v>1</v></c></row>"),                     // unquoted value
		Sheet(sRow) + "trailing",
		Sheet(sRow).substr(0, Sheet(sRow).size() / 2),
	};
	for (const std::string& sXml : arBad)
		EXPECT_EQ(SheetDataScan::resultUnsupported, ExpectSame(sXml)) << sXml;
}

TEST(SheetDataScanner, Limits)
{
	std::string sDeep;
	for (int i = 0; i < 230; ++i)
		sDeep += "<x>";
	for (int i = 0; i < 230; ++i)
		sDeep += "</x>";
	EXPECT_EQ(SheetDataScan::resultUnsupported, ExpectSame(Sheet("<row r=\"1\"><c r=\"A1\"><v>1</v></c>" + sDeep + "</row>")));

	const std::string sLong(1500000, 'a');
	EXPECT_EQ(SheetDataScan::resultUnsupported, ExpectSame(Sheet("<row r=\"1\"><c r=\"A1\" t=\"str\"><v>" + sLong + "</v></c></row>")));
	const std::string sFits(200000, 'b');
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame(Sheet("<row r=\"1\"><c r=\"A1\" t=\"str\"><v>" + sFits + "</v></c></row>")));
}

// ---------------------------------------------------------------------------------------------------------------------
// Volume: generated worksheets, and mutations of them.

namespace
{
	class CGenerator
	{
	public:
		explicit CGenerator(unsigned int nSeed) : m_oRandom(nSeed)
		{
		}

		std::string Worksheet()
		{
			m_bPrefixed = Chance(10);
			std::string sXml;
			const int nProlog = Pick(4);
			if (nProlog == 1)
				sXml += "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\r\n";
			else if (nProlog == 2)
				sXml += "\xEF\xBB\xBF<?xml version=\"1.0\" encoding=\"utf-8\"?>\n";
			else if (nProlog == 3)
				sXml += "<?xml version='1.0'?>";
			sXml += "<" + P("worksheet") + (m_bPrefixed ? " xmlns:x=\"" : " xmlns=\"") + c_sMain + "\" xmlns:x14ac=\"http://schemas.microsoft.com/office/spreadsheetml/2009/9/ac\">";
			if (Chance(50))
				sXml += "<" + P("dimension") + " ref=\"A1:Z99\"/>";
			sXml += Space() + "<" + P("sheetData") + ">";
			const int nRows = Pick(12);
			for (int r = 0; r < nRows; ++r)
				sXml += Row(r);
			sXml += Space() + "</" + P("sheetData") + ">";
			if (Chance(50))
				sXml += "<" + P("mergeCells") + "><" + P("mergeCell") + " ref=\"A1:B2\"/></" + P("mergeCells") + ">";
			sXml += "</" + P("worksheet") + ">" + (Chance(20) ? "\r\n" : "");
			return sXml;
		}

		std::string Mutate(std::string sXml)
		{
			static const char c_arBytes[] = { '<', '>', '&', '"', '\'', '/', '=', ';', ' ', '\r', '\n', '\t', '\0', '\x01', 'a', '#', ':' };
			const int nEdits = 1 + Pick(3);
			for (int i = 0; i < nEdits && !sXml.empty(); ++i)
			{
				const size_t nAt = Pick((int)sXml.size());
				switch (Pick(6))
				{
				case 0: sXml.erase(nAt, 1); break;
				case 1: sXml.insert(nAt, 1, c_arBytes[Pick(sizeof(c_arBytes))]); break;
				case 2: sXml[nAt] = (char)(0x80 + Pick(0x80)); break;
				case 3: sXml[nAt] = c_arBytes[Pick(sizeof(c_arBytes))]; break;
				case 4: sXml.resize(nAt); break;
				default: sXml.insert(nAt, sXml.substr(Pick((int)sXml.size()), Pick(12))); break;
				}
			}
			return sXml;
		}

	private:
		int Pick(int n)
		{
			return n <= 1 ? 0 : (int)(m_oRandom() % (unsigned int)n);
		}
		bool Chance(int nPercent)
		{
			return Pick(100) < nPercent;
		}
		std::string P(const std::string& sLocal)
		{
			return m_bPrefixed ? "x:" + sLocal : sLocal;
		}
		std::string Space()
		{
			static const char* c_arSpace[] = { "", "", "", " ", "\n", "\r\n  ", "\t" };
			return c_arSpace[Pick(7)];
		}
		std::string Quote(const std::string& sValue)
		{
			return Chance(15) ? "'" + sValue + "'" : "\"" + sValue + "\"";
		}
		std::string Attr(const std::string& sName, const std::string& sValue)
		{
			return std::string(" ") + (Chance(5) ? "\n " : "") + sName + (Chance(5) ? " = " : "=") + Quote(sValue);
		}
		std::string Column(int nCol)
		{
			std::string s;
			for (++nCol; nCol > 0; nCol = (nCol - 1) / 26)
				s.insert(s.begin(), (char)('A' + (nCol - 1) % 26));
			return s;
		}
		std::string Bool()
		{
			static const char* c_ar[] = { "1", "0", "true", "false", "on", "x" };
			return c_ar[Pick(6)];
		}
		std::string Text(bool bAttribute)
		{
			static const char* c_arPieces[] = {
				"a", "Z", "42", " ", "  ", "-3.25E+2", "&amp;", "&lt;", "&gt;", "&quot;", "&apos;", "&#233;", "&#x20AC;", "&#x1F600;",
				"&#10;", "&#13;", "&#9;", "\xC3\xA9", "\xE2\x82\xAC", "\xF0\x9F\x98\x80", "_x000D_", "_x0041_", "_x00", "\"", "'", ">",
				"]", "SUM(A1:B2)", "#N/A", "\n", "\r\n", "\r", "\t", ",", "=" };
			std::string s;
			const int n = Pick(6);
			for (int i = 0; i < n; ++i)
			{
				std::string sPiece = c_arPieces[Pick(sizeof(c_arPieces) / sizeof(c_arPieces[0]))];
				if (bAttribute && (sPiece == "\"" || sPiece == "'"))
					continue;
				if (sPiece == ">" && s.size() >= 2 && s.compare(s.size() - 2, 2, "]]") == 0)
					continue;
				s += sPiece;
			}
			return s;
		}
		std::string Number()
		{
			static const char* c_ar[] = { "0", "1", "3.5", "-2", "1E+300", "4.9406564584124654E-324", " 7 ", "abc", "", " ", "0x10", "1e", "12abc" };
			return c_ar[Pick(13)];
		}
		std::string Unknown()
		{
			return "<extLst><ext uri=\"{" + std::to_string(Pick(9)) + "}\"><x14ac:a b=\"1\"><c r=\"Q1\"><v>9</v></c><row/></x14ac:a></ext></extLst>";
		}
		std::string Value(const std::string& sType)
		{
			std::string sAttributes;
			if (Chance(10))
				sAttributes += Attr("xml:space", Chance(70) ? "preserve" : "default");
			if (Chance(8))
				return "<" + P("v") + (sAttributes.find("xml:space") == std::string::npos ? sAttributes : "") + "/>";
			std::string sText;
			if (sType == "s")
				sText = Chance(80) ? std::to_string(Pick(50)) : Number();
			else if (sType == "b")
				sText = Bool();
			else if (sType == "e")
			{
				static const char* c_ar[] = { "#NULL!", "#DIV/0!", "#VALUE!", "#REF!", "#NAME?", "#NUM!", "#N/A", "#GETTING_DATA", "#X" };
				sText = c_ar[Pick(9)];
			}
			else if (sType == "str" || sType == "inlineStr")
				sText = Text(false);
			else
				sText = Chance(80) ? Number() : Text(false);
			return "<" + P("v") + sAttributes + ">" + sText + "</" + P("v") + ">";
		}
		std::string Formula()
		{
			std::string sAttributes;
			static const char* c_arTypes[] = { "normal", "shared", "array", "dataTable", "bogus" };
			if (Chance(40))
				sAttributes += Attr("t", c_arTypes[Pick(5)]);
			if (Chance(30))
				sAttributes += Attr("ref", Column(Pick(5)) + std::to_string(1 + Pick(9)) + (Chance(50) ? ":C9" : ""));
			if (Chance(30))
				sAttributes += Attr("si", std::to_string(Pick(5) - 1));
			static const char* c_arFlags[] = { "ca", "aca", "bx", "del1", "del2", "dt2D", "dtr" };
			for (const char* sFlag : c_arFlags)
			{
				if (Chance(5))
					sAttributes += Attr(sFlag, Bool());
			}
			if (Chance(5))
				sAttributes += Attr("r1", "A" + std::to_string(Pick(9)));
			if (Chance(5))
				sAttributes += Attr("r2", "B" + std::to_string(Pick(9)));
			if (Chance(15))
				return "<" + P("f") + sAttributes + "/>";
			return "<" + P("f") + sAttributes + ">" + Text(false) + "</" + P("f") + ">";
		}
		std::string Cell(int nRow, int nCol)
		{
			static const char* c_arTypes[] = { "n", "s", "str", "b", "e", "inlineStr", "d", "zz" };
			std::string sType = Chance(40) ? c_arTypes[Pick(8)] : "";
			std::string sAttributes;
			if (Chance(85))
				sAttributes += Attr("r", Chance(97) ? Column(nCol) + std::to_string(nRow + 1) : Text(true));
			if (Chance(50))
				sAttributes += Attr("s", std::to_string(Pick(40)));
			if (!sType.empty())
				sAttributes += Attr("t", sType);
			if (Chance(5))
				sAttributes += Attr("ph", Bool());
			if (Chance(4))
				sAttributes += Attr("cm", std::to_string(Pick(4)));
			if (Chance(4))
				sAttributes += Attr("vm", std::to_string(Pick(4)));
			if (Chance(10))
				return "<" + P("c") + sAttributes + "/>";
			std::string sChildren;
			const int nChildren = Pick(4);
			for (int i = 0; i < nChildren; ++i)
			{
				const int nKind = Pick(10);
				sChildren += Space();
				if (nKind < 5)
					sChildren += Value(sType);
				else if (nKind < 9)
					sChildren += Formula();
				else
					sChildren += Unknown();
			}
			return "<" + P("c") + sAttributes + ">" + sChildren + Space() + "</" + P("c") + ">";
		}
		std::string Row(int nIndex)
		{
			std::string sAttributes;
			if (Chance(85))
				sAttributes += Attr("r", std::to_string(nIndex + 1 + (Chance(10) ? Pick(5) : 0)));
			if (Chance(30))
				sAttributes += Attr("spans", "1:" + std::to_string(1 + Pick(9)));
			if (Chance(15))
				sAttributes += Attr("s", std::to_string(Pick(9)));
			if (Chance(15))
				sAttributes += Attr("customFormat", Bool());
			if (Chance(20))
				sAttributes += Attr("ht", Chance(90) ? std::to_string(10 + Pick(40)) + ".25" : Text(true));
			if (Chance(20))
				sAttributes += Attr("customHeight", Bool());
			if (Chance(10))
				sAttributes += Attr("hidden", Bool());
			if (Chance(10))
				sAttributes += Attr("outlineLevel", std::to_string(Pick(9)));
			static const char* c_arFlags[] = { "collapsed", "thickBot", "thickTop", "ph" };
			for (const char* sFlag : c_arFlags)
			{
				if (Chance(5))
					sAttributes += Attr(sFlag, Bool());
			}
			if (Chance(30))
				sAttributes += Attr("x14ac:dyDescent", "0.25");
			if (Chance(8))
				return Space() + "<" + P("row") + sAttributes + "/>";
			std::string sCells;
			const int nCells = Pick(8);
			for (int c = 0; c < nCells; ++c)
			{
				sCells += Space();
				if (Chance(5))
					sCells += Unknown();
				sCells += Cell(nIndex, c + (Chance(10) ? Pick(4) : 0));
			}
			return Space() + "<" + P("row") + sAttributes + ">" + sCells + Space() + "</" + P("row") + ">";
		}

		std::mt19937 m_oRandom;
		bool m_bPrefixed = false;
	};
}

TEST(SheetDataScanner, GeneratedWorksheets)
{
	CGenerator oGenerator(20261209);
	int nScanned = 0;
	const int nCount = 600;
	for (int i = 0; i < nCount; ++i)
	{
		const std::string sXml = oGenerator.Worksheet();
		if (SheetDataScan::resultScan == ExpectSame(sXml))
			++nScanned;
		if (HasFailure())
			break;
	}
	// The generator writes only the subset, so the scanner has to take every worksheet.
	EXPECT_EQ(nCount, nScanned);
}

TEST(SheetDataScanner, MutatedWorksheets)
{
	CGenerator oGenerator(4242);
	int nScanned = 0;
	int nDeclined = 0;
	for (int i = 0; i < 1500; ++i)
	{
		const std::string sXml = oGenerator.Mutate(oGenerator.Worksheet());
		if (SheetDataScan::resultScan == ExpectSame(sXml))
			++nScanned;
		else
			++nDeclined;
		if (HasFailure())
			break;
	}
	// Both outcomes have to occur, or the test proves nothing about one of them.
	EXPECT_GT(nScanned, 50);
	EXPECT_GT(nDeclined, 50);
}

// ---------------------------------------------------------------------------------------------------------------------
// The xlsx files of the test corpus, converted to Editor.bin with and without the scanner.

namespace
{
	void CollectXlsx(const std::wstring& sDir, std::vector<std::wstring>& arFiles)
	{
		for (const std::wstring& sFile : NSDirectory::GetFiles(sDir, true))
		{
			const size_t n = sFile.size();
			if (n > 5 && sFile.compare(n - 5, 5, L".xlsx") == 0)
				arFiles.push_back(sFile);
		}
	}

	// How many worksheets of the xlsx the scanner takes.
	int ScannedSheets(const std::wstring& sXlsx)
	{
		const std::wstring sDir = GetWorkDir();
		std::string sError;
		if (!Unpack(sXlsx, sDir, sError))
			return 0;
		int nScanned = 0;
		for (const std::wstring& sFile : NSDirectory::GetFiles(sDir + FILE_SEPARATOR_STR + L"xl" + FILE_SEPARATOR_STR + L"worksheets", false))
		{
			if (sFile.size() < 4 || sFile.compare(sFile.size() - 4, 4, L".xml") != 0)
				continue;
			SheetDataScan::CDocument oDocument;
			if (oDocument.Open(sFile))
				++nScanned;
		}
		return nScanned;
	}

	// x2t writes some ids into Editor.bin as new random GUIDs, in UTF-16LE with braces: "{XXXXXXXX-XXXX-XXXX-XXXX-
	// XXXXXXXXXXXX}". Two conversions of such a file differ there, whatever the sheetData path. Sets the hex digits of
	// every such span to '0', so the comparison only sees the rest.
	void MaskGuids(std::string& sData)
	{
		static const char c_sPattern[] = "{hhhhhhhh-hhhh-hhhh-hhhh-hhhhhhhhhhhh}";
		const size_t nUnits = sizeof(c_sPattern) - 1;
		for (size_t nPos = 0; nPos + 2 * nUnits <= sData.size(); ++nPos)
		{
			size_t i = 0;
			for (; i < nUnits; ++i)
			{
				const char c = sData[nPos + 2 * i];
				const bool bMatch = 'h' == c_sPattern[i] ? 0 != isxdigit((unsigned char)c) : c == c_sPattern[i];
				if (!bMatch || 0 != sData[nPos + 2 * i + 1])
					break;
			}
			if (i < nUnits)
				continue;
			for (i = 0; i < nUnits; ++i)
			{
				if ('h' == c_sPattern[i])
					sData[nPos + 2 * i] = '0';
			}
			nPos += 2 * nUnits - 1;
		}
	}
	std::string Utf16Le(const std::string& sAscii)
	{
		std::string sResult;
		for (char c : sAscii)
		{
			sResult += c;
			sResult += '\0';
		}
		return sResult;
	}
}

TEST(SheetDataScanner, MaskGuidsBlanksOnlyGuids)
{
	const std::string sBefore = Utf16Le("id ");
	const std::string sAfter = Utf16Le(" end");
	std::string sOne = sBefore + Utf16Le("{0F1E2D3C-4B5A-6978-8796-A5B4C3D2E1F0}") + sAfter;
	std::string sTwo = sBefore + Utf16Le("{abcdef01-2345-6789-ABCD-EF0123456789}") + sAfter;
	MaskGuids(sOne);
	MaskGuids(sTwo);
	EXPECT_EQ(sOne, sTwo);
	EXPECT_EQ(sBefore + Utf16Le("{00000000-0000-0000-0000-000000000000}") + sAfter, sOne);

	// Not GUIDs: a byte outside the span, a wrong shape, and 8-bit text.
	std::string sOutside = Utf16Le("ix {0F1E2D3C-4B5A-6978-8796-A5B4C3D2E1F0} end");
	MaskGuids(sOutside);
	EXPECT_NE(sOne, sOutside);
	std::string sShape = Utf16Le("{0F1E2D3C-4B5A-6978-8796-A5B4C3D2E1F}");
	const std::string sShapeCopy = sShape;
	MaskGuids(sShape);
	EXPECT_EQ(sShapeCopy, sShape);
	std::string sNarrow = "{0F1E2D3C-4B5A-6978-8796-A5B4C3D2E1F0}";
	const std::string sNarrowCopy = sNarrow;
	MaskGuids(sNarrow);
	EXPECT_EQ(sNarrowCopy, sNarrow);
}

TEST(SheetDataScanner, CorpusEditorBinIsIdentical)
{
	std::vector<std::wstring> arFiles;
	CollectXlsx(L"ExampleFiles", arFiles);
	ASSERT_FALSE(arFiles.empty());

	int nScanned = 0;
	for (const std::wstring& sXlsx : arFiles)
	{
		std::string arBins[2];
		for (int nScanner = 0; nScanner < 2; ++nScanner)
		{
			CScannerSwitch oSwitch(nScanner == 1);
			const std::wstring sBin = GetWorkDir() + FILE_SEPARATOR_STR + L"Editor.bin";
			std::string sError;
			if (!ConvertTo(sXlsx, sBin, GetWorkDir(), sError))
			{
				ADD_FAILURE() << sError;
				break;
			}
			arBins[nScanner] = ReadFileBytes(sBin);
			MaskGuids(arBins[nScanner]);
		}
		EXPECT_FALSE(arBins[0].empty()) << U_TO_UTF8(sXlsx);
		EXPECT_TRUE(arBins[0] == arBins[1]) << U_TO_UTF8(sXlsx) << ": Editor.bin differs (" << arBins[0].size() << " vs " << arBins[1].size() << " bytes)";
		nScanned += ScannedSheets(sXlsx);
	}
	EXPECT_GT(nScanned, 0);
}

// ---------------------------------------------------------------------------------------------------------------------
// Developer tool, not run by default. Reads each worksheet of the listed xlsx files through CWorksheet::read on the
// Editor.bin path with the scanner off and on (alternating, best of EO_SHEETDATA_ROUNDS, default 3), checks that the
// records are identical and prints per file: worksheets, worksheets the scanner took, sheet XML bytes, and the read
// times. Files are printed as their index in the list.
//
//	EO_SHEETDATA_FILES=list.txt ooxml_test --gtest_also_run_disabled_tests --gtest_filter=SheetDataScanner.DISABLED_Measure

namespace
{
	double ReadSheetFile(const std::wstring& sSheet, bool bScanner, std::string& sRecords)
	{
		CScannerSwitch oSwitch(bScanner);
		const std::wstring sOut = ScratchDir() + FILE_SEPARATOR_STR + L"measure.bin";
		const auto tStart = std::chrono::steady_clock::now();
		{
			NSBinPptxRW::CXlsbBinaryWriter oWriter;
			oWriter.CreateFileW(sOut);
			CXlsx oXlsx;
			oXlsx.m_pXlsbWriter = &oWriter;
			{
				CWorksheet oSheet(&oXlsx);
				oSheet.read(OOX::CPath(NSFile::GetDirectoryName(sSheet)), OOX::CPath(sSheet));
			}
			oXlsx.m_pXlsbWriter = nullptr;
			oWriter.CloseFile();
		}
		const double dSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - tStart).count();
		sRecords = ReadFileBytes(sOut);
		return dSeconds;
	}
}

TEST(SheetDataScanner, DISABLED_Measure)
{
	const char* sList = std::getenv("EO_SHEETDATA_FILES");
	ASSERT_NE(nullptr, sList);
	const char* sRounds = std::getenv("EO_SHEETDATA_ROUNDS");
	const int nRounds = sRounds ? std::max(1, atoi(sRounds)) : 3;
	std::ifstream oList(sList);
	std::string sLine;
	int nIndex = -1;
	double dTotalOff = 0, dTotalOn = 0;
	printf("file\tsheets\tscanned\tbytes\toff_s\ton_s\tspeedup\n");
	while (std::getline(oList, sLine))
	{
		++nIndex;
		if (sLine.empty())
			continue;
		const std::wstring sXlsx = NSFile::CUtf8Converter::GetUnicodeStringFromUTF8((BYTE*)sLine.data(), (LONG)sLine.size());
		const std::wstring sDir = GetWorkDir();
		std::string sError;
		ASSERT_TRUE(Unpack(sXlsx, sDir, sError)) << sError;
		int nSheets = 0, nScanned = 0;
		long long nBytes = 0;
		double dOff = 0, dOn = 0;
		for (const std::wstring& sSheet : NSDirectory::GetFiles(sDir + FILE_SEPARATOR_STR + L"xl" + FILE_SEPARATOR_STR + L"worksheets", false))
		{
			if (sSheet.size() < 4 || sSheet.compare(sSheet.size() - 4, 4, L".xml") != 0)
				continue;
			++nSheets;
			{
				SheetDataScan::CDocument oDocument;
				if (oDocument.Open(sSheet))
					++nScanned;
			}
			NSFile::CFileBinary oFile;
			if (oFile.OpenFile(sSheet))
			{
				nBytes += oFile.GetFileSize();
				oFile.CloseFile();
			}
			double dBestOff = 1e30, dBestOn = 1e30;
			std::string sOff, sOn;
			for (int r = 0; r < nRounds; ++r)
			{
				const bool bOnFirst = (r % 2) == 1;
				for (int k = 0; k < 2; ++k)
				{
					const bool bOn = (k == 0) == bOnFirst;
					const double d = ReadSheetFile(sSheet, bOn, bOn ? sOn : sOff);
					(bOn ? dBestOn : dBestOff) = std::min(bOn ? dBestOn : dBestOff, d);
				}
				EXPECT_TRUE(sOff == sOn) << "file " << nIndex << ": records differ";
			}
			dOff += dBestOff;
			dOn += dBestOn;
		}
		dTotalOff += dOff;
		dTotalOn += dOn;
		printf("%d\t%d\t%d\t%lld\t%.3f\t%.3f\t%.2f\n", nIndex, nSheets, nScanned, nBytes, dOff, dOn, dOn > 0 ? dOff / dOn : 0.0);
		fflush(stdout);
	}
	printf("total\t\t\t\t%.3f\t%.3f\t%.2f\n", dTotalOff, dTotalOn, dTotalOn > 0 ? dTotalOff / dTotalOn : 0.0);
}

// Runs of shifted formulas become shared formulas (core#467) on both readers: the run edges have to match too.
TEST(SheetDataScanner, SharedFormulaRunsMatch)
{
	std::string sRows;
	for (int r = 1; r <= 300; ++r)
	{
		if (r == 70 || r == 150)
			continue;   // gaps end the runs
		const std::string sR = std::to_string(r);
		const bool bNoRef = (r > 200 && r < 210);   // rows and cells without r attributes
		sRows += bNoRef ? "<row>" : "<row r=\"" + sR + "\">";
		sRows += bNoRef ? "<c>" : "<c r=\"A" + sR + "\">";
		sRows += "<v>" + std::to_string(r) + "</v></c>";
		// B: one run, broken by a different formula at row 100
		sRows += bNoRef ? "<c>" : "<c r=\"B" + sR + "\">";
		sRows += (r == 100 ? std::string("<f>A1*3</f>") : "<f>A" + sR + "*2</f>") + "<v>0</v></c>";
		// C: a formula that has to stay plain (array formula)
		sRows += bNoRef ? "<c>" : "<c r=\"C" + sR + "\">";
		sRows += "<f t=\"array\" ref=\"C" + sR + "\">A" + sR + "+1</f><v>0</v></c>";
		// E before D on some rows: unordered cells end the runs of that row
		if (r % 50 == 7 && !bNoRef)
			sRows += "<c r=\"E" + sR + "\"><f>A" + sR + "&amp;\"x\"</f></c><c r=\"D" + sR + "\"><f>SUM(A$1:A" + sR + ")</f></c>";
		else
			sRows += (bNoRef ? "<c>" : "<c r=\"D" + sR + "\">") + std::string("<f>SUM(A$1:A") + sR + ")</f></c>";
		sRows += "</row>";
	}
	EXPECT_EQ(SheetDataScan::resultScan, ExpectSame(Sheet(sRows)));
}

// The number fast paths of the cell consumers (shared by both readers) have to return what atof/atoi/atol return.
TEST(SheetDataScanner, NumberFastPathsMatchLibc)
{
	std::mt19937 oRandom(20261209);
	const char* arFixed[] = { "0", "-0", "-0.0", "1.", ".5", "-.5", "0.1", "0.30000000000000004", "123456789012345",
							  "1234567890123456", "0.000000000000000000001", "0.0000000000000000000001", "9007199254740993",
							  "1e5", "1E-3", " 1", "+1", "12abc", "", "-", ".", "00012.50", "999999999", "1000000000",
							  "4294967296", "-12", "1.7976931348623157e308", "2.2250738585072014e-308", "0x10", "inf", "nan" };
	std::vector<std::string> arValues(arFixed, arFixed + sizeof(arFixed) / sizeof(arFixed[0]));
	const char c_sChars[] = "0123456789.-+eE x";
	for (int i = 0; i < 200000; ++i)
	{
		std::string s;
		const int nKind = oRandom() % 4;
		if (nKind == 0)
		{
			// plain decimals with 1..17 digits and a point anywhere
			const int nDigits = 1 + oRandom() % 17;
			if (oRandom() % 3 == 0)
				s += '-';
			for (int k = 0; k < nDigits; ++k)
				s += (char)('0' + oRandom() % 10);
			if (oRandom() % 2)
				s.insert(s.size() - oRandom() % (nDigits + 1), 1, '.');
		}
		else if (nKind == 1)
		{
			// small integers, as in s="..." and shared string indexes
			s = std::to_string(oRandom() % 2000000000);
		}
		else
		{
			const int nLen = oRandom() % 12;
			for (int k = 0; k < nLen; ++k)
				s += c_sChars[oRandom() % (sizeof(c_sChars) - 1)];
		}
		arValues.push_back(s);
	}

	size_t nChecked = 0;
	for (const std::string& s : arValues)
	{
		OOX::Spreadsheet::CTextXLSB oNumber(64);
		oNumber.m_dValue = -12345.5;
		oNumber.fromText(s.c_str(), SimpleTypes::Spreadsheet::celltypeNumber);
		if (oNumber.m_bIsInit)
		{
			const double dExpected = atof(s.c_str());
			EXPECT_EQ(0, memcmp(&dExpected, &oNumber.m_dValue, sizeof(double))) << "atof \"" << s << "\"";
			++nChecked;
		}

		OOX::Spreadsheet::CTextXLSB oIndex(64);
		oIndex.fromText(s.c_str(), SimpleTypes::Spreadsheet::celltypeSharedString);
		if (oIndex.m_bIsInit)
		{
			EXPECT_EQ((_UINT32)atoi(s.c_str()), oIndex.m_nValue) << "atoi \"" << s << "\"";
		}

		long nSmall = 0;
		if (OOX::Spreadsheet::ParseSmallDecimal(s.c_str(), nSmall))
		{
			EXPECT_EQ(atol(s.c_str()), nSmall) << "atol \"" << s << "\"";
		}
	}
	EXPECT_GT(nChecked, (size_t)150000);
}
