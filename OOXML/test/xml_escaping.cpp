/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// Free-text values read from XLSX parts (names, references, formulas, labels)
// may contain ", <, > or &. Writing them back must escape them, so the part is
// well-formed and the value reads back unchanged.

#include "../../OOXML/XlsxFormat/Chart/ChartSerializeEx.h"
#include "../../OOXML/XlsxFormat/Table/Connections.h"
#include "../../OOXML/XlsxFormat/Worksheets/WorksheetChildOther.h"

#include "../../DesktopEditor/common/StringBuilder.h"
#include "../../DesktopEditor/xml/include/xmlutils.h"

#include <gtest/gtest.h>

#include <string>

namespace
{
	const std::wstring sText = L"a\"b<c>d&e'f";
	const std::wstring sEscaped = L"a&quot;b&lt;c&gt;d&amp;e&apos;f";

	// Reads the first element of xml. The written parts use the r:, cx: and xr16:
	// prefixes without declaring them, so the root element declares them.
	template <class T>
	bool Read(std::wstring xml, T& element)
	{
		xml.insert(xml.find_first_of(L" />"), L" xmlns:r=\"r\" xmlns:cx=\"cx\" xmlns:xr16=\"xr16\"");
		XmlUtils::CXmlLiteReader oReader;
		if (!oReader.FromString(xml) || !oReader.ReadNextNode())
			return false;
		element.fromXML(oReader);
		return true;
	}

	template <class T>
	std::wstring Write(const T& element)
	{
		NSStringUtils::CStringBuilder writer;
		element.toXML(writer);
		return writer.GetData();
	}

	// Reads xml, writes it and reads the result into result
	template <class T>
	std::wstring RoundTrip(const std::wstring& xml, T& result)
	{
		T element;
		if (!Read(xml, element))
			return L"(source not read)";
		std::wstring written = Write(element);
		if (!Read(written, result))
			return written + L" (not read back)";
		return written;
	}

	std::wstring Attr(const wchar_t* name)
	{
		return std::wstring(L" ") + name + L"=\"" + sEscaped + L"\"";
	}
}

TEST(XmlEscaping, ProtectedRange)
{
	OOX::Spreadsheet::CProtectedRange oResult;
	std::wstring xml = RoundTrip(L"<protectedRange" + Attr(L"name") + Attr(L"sqref") + L"/>", oResult);
	ASSERT_TRUE(oResult.m_oName.IsInit() && oResult.m_oSqref.IsInit()) << xml;
	EXPECT_EQ(sText, *oResult.m_oName) << xml;
	EXPECT_EQ(sText, *oResult.m_oSqref) << xml;
}

TEST(XmlEscaping, Selection)
{
	OOX::Spreadsheet::CSelection oResult;
	std::wstring xml = RoundTrip(L"<selection" + Attr(L"activeCell") + Attr(L"sqref") + L"/>", oResult);
	ASSERT_TRUE(oResult.m_oActiveCell.IsInit() && oResult.m_oSqref.IsInit()) << xml;
	EXPECT_EQ(sText, *oResult.m_oActiveCell) << xml;
	EXPECT_EQ(sText, *oResult.m_oSqref) << xml;
}

TEST(XmlEscaping, SheetProtection)
{
	OOX::Spreadsheet::CSheetProtection oResult;
	std::wstring xml = RoundTrip(L"<sheetProtection" + Attr(L"password") + Attr(L"hashValue") + Attr(L"saltValue") + L"/>", oResult);
	ASSERT_TRUE(oResult.m_oPassword.IsInit() && oResult.m_oHashValue.IsInit() && oResult.m_oSaltValue.IsInit()) << xml;
	EXPECT_EQ(sText, *oResult.m_oPassword) << xml;
	EXPECT_EQ(sText, *oResult.m_oHashValue) << xml;
	EXPECT_EQ(sText, *oResult.m_oSaltValue) << xml;
}

TEST(XmlEscaping, UserProtectedRange)
{
	OOX::Spreadsheet::CUserProtectedRange oResult;
	std::wstring xml = RoundTrip(L"<userProtectedRange" + Attr(L"sqref") + L"><text>" + sEscaped + L"</text></userProtectedRange>", oResult);
	ASSERT_TRUE(oResult.m_oSqref.IsInit() && oResult.m_oText.IsInit()) << xml;
	EXPECT_EQ(sText, *oResult.m_oSqref) << xml;
	EXPECT_EQ(sText, *oResult.m_oText) << xml;
}

TEST(XmlEscaping, PageSetupRelationshipId)
{
	OOX::Spreadsheet::CPageSetup oResult;
	std::wstring xml = RoundTrip(L"<pageSetup paperSize=\"9\"" + Attr(L"r:id") + L"/>", oResult);
	ASSERT_TRUE(oResult.m_oRId.IsInit()) << xml;
	EXPECT_EQ(sText, oResult.m_oRId->GetValue()) << xml;
}

TEST(XmlEscaping, LegacyDrawingHFRelationshipId)
{
	OOX::Spreadsheet::CLegacyDrawingHFWorksheet oResult;
	std::wstring xml = RoundTrip(L"<legacyDrawingHF" + Attr(L"r:id") + L"/>", oResult);
	ASSERT_TRUE(oResult.m_oId.IsInit()) << xml;
	EXPECT_EQ(sText, oResult.m_oId->GetValue()) << xml;
}

TEST(XmlEscaping, PictureRelationshipId)
{
	OOX::Spreadsheet::CPictureWorksheet oResult;
	std::wstring xml = RoundTrip(L"<picture" + Attr(L"r:id") + L"/>", oResult);
	ASSERT_TRUE(oResult.m_oId.IsInit()) << xml;
	EXPECT_EQ(sText, oResult.m_oId->GetValue()) << xml;
}

TEST(XmlEscaping, ConnectionParameter)
{
	OOX::Spreadsheet::CParameter oResult;
	std::wstring xml = RoundTrip(L"<parameter" + Attr(L"name") + Attr(L"string") + Attr(L"cell") + L"/>", oResult);
	ASSERT_TRUE(oResult.m_oName.IsInit() && oResult.m_oString.IsInit() && oResult.m_oCell.IsInit()) << xml;
	EXPECT_EQ(sText, *oResult.m_oName) << xml;
	EXPECT_EQ(sText, *oResult.m_oString) << xml;
	EXPECT_EQ(sText, *oResult.m_oCell) << xml;
}

TEST(XmlEscaping, Connection)
{
	OOX::Spreadsheet::CConnection oResult;
	std::wstring xml = RoundTrip(L"<connection id=\"1\"" + Attr(L"name") + Attr(L"xr16:uid") + Attr(L"singleSignOnId") + Attr(L"sourceFile") + L"/>", oResult);
	ASSERT_TRUE(oResult.m_oUId.IsInit() && oResult.m_oSingleSignOnId.IsInit() && oResult.m_oSourceFile.IsInit()) << xml;
	EXPECT_EQ(sText, *oResult.m_oUId) << xml;
	EXPECT_EQ(sText, *oResult.m_oSingleSignOnId) << xml;
	EXPECT_EQ(sText, *oResult.m_oSourceFile) << xml;
}

TEST(XmlEscaping, ChartExStringLevel)
{
	OOX::Spreadsheet::ChartEx::CStringLevel oResult;
	std::wstring xml = RoundTrip(L"<cx:lvl ptCount=\"1\"" + Attr(L"name") + L"><cx:pt idx=\"0\">" + sEscaped + L"</cx:pt></cx:lvl>", oResult);
	ASSERT_TRUE(oResult.m_name.IsInit()) << xml;
	ASSERT_EQ(1u, oResult.m_arPt.size()) << xml;
	EXPECT_EQ(sText, *oResult.m_name) << xml;
	EXPECT_EQ(sText, oResult.m_arPt[0]->m_content) << xml;
}

TEST(XmlEscaping, ChartExFormula)
{
	OOX::Spreadsheet::ChartEx::CFormula oResult;
	std::wstring xml = RoundTrip(L"<cx:f>" + sEscaped + L"</cx:f>", oResult);
	EXPECT_EQ(sText, oResult.m_content) << xml;
}

TEST(XmlEscaping, ChartExTextDataValue)
{
	OOX::Spreadsheet::ChartEx::CTextData oResult;
	std::wstring xml = RoundTrip(L"<cx:txData><cx:v>" + sEscaped + L"</cx:v></cx:txData>", oResult);
	ASSERT_TRUE(oResult.m_oV.IsInit()) << xml;
	EXPECT_EQ(sText, *oResult.m_oV) << xml;
}

TEST(XmlEscaping, ChartExNumberFormat)
{
	OOX::Spreadsheet::ChartEx::CNumberFormat oResult;
	std::wstring xml = RoundTrip(L"<cx:numFmt" + Attr(L"formatCode") + L"/>", oResult);
	ASSERT_TRUE(oResult.m_formatCode.IsInit()) << xml;
	EXPECT_EQ(sText, *oResult.m_formatCode) << xml;
}

TEST(XmlEscaping, ChartExDataLabelSeparator)
{
	OOX::Spreadsheet::ChartEx::CDataLabel oResult;
	std::wstring xml = RoundTrip(L"<cx:dataLabel><cx:separator>" + sEscaped + L"</cx:separator></cx:dataLabel>", oResult);
	ASSERT_TRUE(oResult.m_separator.IsInit()) << xml;
	EXPECT_EQ(sText, *oResult.m_separator) << xml;
}

TEST(XmlEscaping, ChartExDataLabelsSeparator)
{
	OOX::Spreadsheet::ChartEx::CDataLabels oResult;
	std::wstring xml = RoundTrip(L"<cx:dataLabels><cx:separator>" + sEscaped + L"</cx:separator></cx:dataLabels>", oResult);
	ASSERT_TRUE(oResult.m_separator.IsInit()) << xml;
	EXPECT_EQ(sText, *oResult.m_separator) << xml;
}
