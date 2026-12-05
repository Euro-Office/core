/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// xlsx -> xlsb: style fields that the XLSX source does not set must still be written with a fixed value.
//
// Each test reads a font, a differential format (dxf) or a cell style from XML and lets the XLSB writer build the
// record (toBin). While the record is built, this file's operator new fills every new block with 0xA5, so a field
// that nothing sets reads 0xA5 instead of whatever the heap held before. The converter library only uses this
// operator new where the executable's definition replaces the library's (ELF platforms); where it does not, no block
// is filled while the record is built and the tests are skipped.

#include "../../OOXML/XlsxFormat/Styles/CellStyles.h"
#include "../../OOXML/XlsxFormat/Styles/Fonts.h"
#include "../../OOXML/XlsxFormat/Styles/dxf.h"
#include "../../OOXML/XlsbFormat/Biff12_records/Style.h"
#include "../../OOXML/XlsbFormat/Biff12_records/Color14.h"
#include "../../OOXML/XlsbFormat/Biff12_unions/FRTDXF.h"
#include "../../MsBinaryFile/XlsFile/Format/Logic/Biff_records/DXF.h"
#include "../../MsBinaryFile/XlsFile/Format/Logic/Biff_records/Font.h"
#include "../../MsBinaryFile/XlsFile/Format/Logic/Biff_structures/BIFF12/Color.h"
#include "../../MsBinaryFile/XlsFile/Format/Logic/Biff_structures/XFProp.h"
#include "../../MsBinaryFile/XlsFile/Format/Logic/Biff_structures/XFPropBorder.h"
#include "../../MsBinaryFile/XlsFile/Format/Logic/Biff_structures/XFPropColor.h"
#include "../../DesktopEditor/xml/include/xmlutils.h"

#include <gtest/gtest.h>

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>

namespace
{
	std::atomic<bool> g_fillNewBlocks{false};
	std::atomic<unsigned> g_filledBlocks{0};

	// Fills the blocks allocated during its lifetime.
	struct FilledHeap
	{
		FilledHeap() { g_fillNewBlocks = true; }
		~FilledHeap() { g_fillNewBlocks = false; }
	};
}

void* operator new(std::size_t size)
{
	void* block = std::malloc(size ? size : 1);
	if (!block)
		throw std::bad_alloc();
	if (g_fillNewBlocks)
	{
		std::memset(block, 0xA5, size);
		++g_filledBlocks;
	}
	return block;
}

void operator delete(void* block) noexcept
{
	std::free(block);
}

void operator delete(void* block, std::size_t) noexcept
{
	std::free(block);
}

namespace
{
	template <class T>
	XLS::BaseObjectPtr ToBin(const std::wstring& xml)
	{
		XmlUtils::CXmlLiteReader reader;
		if (!reader.FromString(xml) || !reader.ReadNextNode())
			return XLS::BaseObjectPtr();
		T item;
		item.fromXML(reader);
		g_filledBlocks = 0;
		FilledHeap filled;
		return item.toBin();
	}

	// The BrtColor14 that CColor::toBin14 builds for the colours of a data bar.
	XLS::BaseObjectPtr ColorToBin14(const std::wstring& xml)
	{
		XmlUtils::CXmlLiteReader reader;
		if (!reader.FromString(xml) || !reader.ReadNextNode())
			return XLS::BaseObjectPtr();
		OOX::Spreadsheet::CColor item;
		item.fromXML(reader);
		g_filledBlocks = 0;
		FilledHeap filled;
		return item.toBin14();
	}

	// True when the library allocated the last record through this file's operator new.
	bool RecordWasFilled()
	{
		return g_filledBlocks > 0;
	}

	// The colour of the dxf property of the given type: 0x0002 fill background, 0x0005 font, 0x0006 to 0x000C border
	// sides. CDxf::toBin returns the BrtDXF inside an FRTDXF; the properties read from XML are in xfprops.rgExt.
	const XLS::XFPropColor* ColorOf(const XLS::BaseObjectPtr& frtdxf, unsigned short xfPropType)
	{
		if (!frtdxf)
			return nullptr;
		auto dxf = static_cast<XLS::DXF*>(static_cast<XLSB::FRTDXF*>(frtdxf.get())->m_BrtDXF.get());
		if (!dxf)
			return nullptr;
		for (const auto& item : dxf->xfprops.rgExt)
		{
			auto prop = static_cast<XLS::XFProp*>(item.get());
			if (!prop || prop->xfPropType != xfPropType || !prop->xfPropDataBlob)
				continue;
			if (xfPropType >= 0x0006 && xfPropType <= 0x000C)
				return &static_cast<XLS::XFPropBorder*>(prop->xfPropDataBlob.get())->color;
			return static_cast<XLS::XFPropColor*>(prop->xfPropDataBlob.get());
		}
		return nullptr;
	}
}

// BrtFont.bFontScheme: 0 = none, 1 = major, 2 = minor. A font without <scheme> is not a theme font; with 1 or 2 the
// font name is replaced by the theme's heading or body font when the file is opened.
TEST(XlsbStyleInit, FontWithoutSchemeIsNotAThemeFont)
{
	auto record = ToBin<OOX::Spreadsheet::CFont>(L"<font><sz val=\"11\"/><name val=\"Courier New\"/></font>");
	if (!RecordWasFilled())
		GTEST_SKIP() << "operator new is not replaced inside the converter library";
	ASSERT_TRUE(record);
	EXPECT_EQ(0, static_cast<XLS::Font*>(record.get())->bFontScheme);
}

TEST(XlsbStyleInit, FontSchemeIsKept)
{
	auto record = ToBin<OOX::Spreadsheet::CFont>(
		L"<font><sz val=\"11\"/><name val=\"Calibri\"/><scheme val=\"minor\"/></font>");
	if (!RecordWasFilled())
		GTEST_SKIP() << "operator new is not replaced inside the converter library";
	ASSERT_TRUE(record);
	EXPECT_EQ(2, static_cast<XLS::Font*>(record.get())->bFontScheme);
}

// XFPropColor: xclrType 0 = automatic, 1 = indexed, 2 = rgb, 3 = theme; icv is the index for 1 and 3. Both are saved
// for every colour.
TEST(XlsbStyleInit, RgbColorHasNoIndex)
{
	auto record = ToBin<OOX::Spreadsheet::CDxf>(
		L"<dxf><fill><patternFill><bgColor rgb=\"FF123456\"/></patternFill></fill></dxf>");
	if (!RecordWasFilled())
		GTEST_SKIP() << "operator new is not replaced inside the converter library";
	const auto* color = ColorOf(record, 0x0002);
	ASSERT_NE(nullptr, color);
	EXPECT_EQ(2, color->xclrType);
	EXPECT_EQ(0, color->icv);
	EXPECT_EQ(0x56, color->dwRgba.blue);
}

TEST(XlsbStyleInit, ColorWithOnlyATintIsAutomatic)
{
	auto record = ToBin<OOX::Spreadsheet::CDxf>(L"<dxf><font><color tint=\"0.5\"/></font></dxf>");
	if (!RecordWasFilled())
		GTEST_SKIP() << "operator new is not replaced inside the converter library";
	const auto* color = ColorOf(record, 0x0005);
	ASSERT_NE(nullptr, color);
	EXPECT_EQ(0, color->xclrType);
	EXPECT_EQ(0, color->icv);
}

TEST(XlsbStyleInit, ThemeColorKeepsItsIndex)
{
	auto record = ToBin<OOX::Spreadsheet::CDxf>(L"<dxf><font><color theme=\"4\" tint=\"0.5\"/></font></dxf>");
	if (!RecordWasFilled())
		GTEST_SKIP() << "operator new is not replaced inside the converter library";
	const auto* color = ColorOf(record, 0x0005);
	ASSERT_NE(nullptr, color);
	EXPECT_EQ(3, color->xclrType);
	EXPECT_EQ(4, color->icv);
	EXPECT_EQ(16383, color->nTintShade);
}

// A border side without a <color> child.
TEST(XlsbStyleInit, BorderWithoutColorIsAutomatic)
{
	auto record = ToBin<OOX::Spreadsheet::CDxf>(L"<dxf><border><left style=\"thin\"/></border></dxf>");
	if (!RecordWasFilled())
		GTEST_SKIP() << "operator new is not replaced inside the converter library";
	const auto* color = ColorOf(record, 0x0008);
	ASSERT_NE(nullptr, color);
	EXPECT_EQ(0, color->xclrType);
	EXPECT_EQ(0, color->icv);
}

// BrtStyle.iStyBuiltIn names the built-in style; a style of the user's own (no builtinId) is written with 0.
TEST(XlsbStyleInit, CustomCellStyleHasNoBuiltInId)
{
	auto record = ToBin<OOX::Spreadsheet::CCellStyle>(L"<cellStyle name=\"Mine\" xfId=\"0\"/>");
	if (!RecordWasFilled())
		GTEST_SKIP() << "operator new is not replaced inside the converter library";
	ASSERT_TRUE(record);
	auto style = static_cast<XLSB::Style*>(record.get());
	EXPECT_FALSE(style->fBuiltIn);
	EXPECT_EQ(0, style->iStyBuiltIn);
}

TEST(XlsbStyleInit, BuiltInCellStyleKeepsItsId)
{
	auto record = ToBin<OOX::Spreadsheet::CCellStyle>(L"<cellStyle name=\"Comma\" xfId=\"0\" builtinId=\"3\"/>");
	if (!RecordWasFilled())
		GTEST_SKIP() << "operator new is not replaced inside the converter library";
	ASSERT_TRUE(record);
	auto style = static_cast<XLSB::Style*>(record.get());
	EXPECT_TRUE(style->fBuiltIn);
	EXPECT_EQ(3, style->iStyBuiltIn);
}

// A colour element with auto="0" is not automatic: its rgb, theme or indexed colour applies (Excel and LibreOffice
// read it that way). CColor::toColor writes the colours of fonts, borders, fills and sparklines.
TEST(XlsbStyleInit, FontColorWithAutoFalseKeepsItsRgb)
{
	auto record = ToBin<OOX::Spreadsheet::CFont>(
		L"<font><sz val=\"11\"/><color auto=\"0\" rgb=\"FFFF0000\"/><name val=\"Calibri\"/></font>");
	if (!RecordWasFilled())
		GTEST_SKIP() << "operator new is not replaced inside the converter library";
	ASSERT_TRUE(record);
	const auto& color = static_cast<XLS::Font*>(record.get())->brtColor;
	EXPECT_EQ(2, color.xColorType);
	EXPECT_TRUE(color.fValidRGB);
	EXPECT_EQ(0xFF, color.bRed);
	EXPECT_EQ(0, color.bGreen);
}

// CColor::toBin and CColor::toBin14 write the colours of data bars (BrtColor, BrtColor14).
TEST(XlsbStyleInit, DataBarColorWithOnlyATintIsAutomatic)
{
	auto record = ToBin<OOX::Spreadsheet::CColor>(L"<color tint=\"0.3\"/>");
	if (!RecordWasFilled())
		GTEST_SKIP() << "operator new is not replaced inside the converter library";
	ASSERT_TRUE(record);
	auto color = static_cast<XLSB::Color*>(record.get());
	EXPECT_EQ(0, color->xColorType);
	EXPECT_EQ(0, color->index);
	EXPECT_FALSE(color->fValidRGB);
}

TEST(XlsbStyleInit, DataBarColorWithAutoFalseKeepsItsRgb)
{
	auto record = ToBin<OOX::Spreadsheet::CColor>(L"<color auto=\"0\" rgb=\"FFFF0000\"/>");
	if (!RecordWasFilled())
		GTEST_SKIP() << "operator new is not replaced inside the converter library";
	ASSERT_TRUE(record);
	auto color = static_cast<XLSB::Color*>(record.get());
	EXPECT_EQ(2, color->xColorType);
	EXPECT_TRUE(color->fValidRGB);
	EXPECT_EQ(0xFF, color->bRed);
}

TEST(XlsbStyleInit, DataBarColor14WithOnlyATintIsAutomatic)
{
	auto record = ColorToBin14(L"<color tint=\"0.3\"/>");
	if (!RecordWasFilled())
		GTEST_SKIP() << "operator new is not replaced inside the converter library";
	ASSERT_TRUE(record);
	const auto& color = static_cast<XLSB::Color14*>(record.get())->color;
	EXPECT_EQ(0, color.xColorType);
	EXPECT_EQ(0, color.index);
	EXPECT_FALSE(color.fValidRGB);
}

TEST(XlsbStyleInit, DataBarColor14WithAutoFalseKeepsItsTheme)
{
	auto record = ColorToBin14(L"<color auto=\"0\" theme=\"5\"/>");
	if (!RecordWasFilled())
		GTEST_SKIP() << "operator new is not replaced inside the converter library";
	ASSERT_TRUE(record);
	const auto& color = static_cast<XLSB::Color14*>(record.get())->color;
	EXPECT_EQ(3, color.xColorType);
	EXPECT_EQ(5, color.index);
}
