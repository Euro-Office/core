// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: the indexed colours 64 and 65 (system foreground and background).
// The XLSX writer stores opaque black and white as indexed="64" and indexed="65".
// Also indexed colours in a file without a styles part or with palette entries without a colour.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	size_t count(const std::wstring& text, const std::wstring& what)
	{
		size_t n = 0;
		for (size_t pos = text.find(what); pos != std::wstring::npos; pos = text.find(what, pos + what.size()))
			++n;
		return n;
	}

	// A1: white text, solid black fill, white borders (all indexed 64/65).
	// B1: lightGray pattern in the automatic pattern colour (fgColor indexed 64) on yellow.
	// C1: solid navy fill with the bgColor indexed="64" Excel writes next to every solid fill.
	// D1: solid fill with fgColor indexed="64" and an orange bgColor: a solid cell fill paints its fgColor.
	// F1-H1: conditional formats whose fill colour is the bgColor: orange next to fgColor indexed="64",
	// then bgColor indexed="64" and bgColor indexed="65" alone.
	// I1: conditional format with a solid fill, fgColor indexed="64" and bgColor indexed="65": white.
	// Fill 0 (default cells): no pattern, fgColor indexed="64" and bgColor indexed="65", as Excel writes it in XLSB.
	void check_system_colours(const std::wstring& file)
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(file);
		ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";

		const std::wstring content = read_part(dir, L"content.xml");
		ASSERT_FALSE(content.empty()) << "content.xml is missing";
		EXPECT_TRUE(is_well_formed(content));

		EXPECT_EQ(1u, count(content, L"fo:color=\"#FFFFFF\""));
		EXPECT_EQ(1u, count(content, L"fo:border=\"2.49pt solid #FFFFFF\""));
		EXPECT_EQ(2u, count(content, L"fo:background-color=\"#000000\""));
		EXPECT_EQ(1u, count(content, L"fo:background-color=\"#FFFF00\""));
		EXPECT_EQ(1u, count(content, L"fo:background-color=\"#1F3864\""));
		EXPECT_EQ(0u, count(content, L"fo:background-color=\"#FFC000\""));
		EXPECT_EQ(0u, count(content, L"fo:background-color=\"#FFFFFF\""));

		const std::wstring styles = read_part(dir, L"styles.xml");
		ASSERT_FALSE(styles.empty()) << "styles.xml is missing";
		EXPECT_EQ(1u, count(styles, L"fo:background-color=\"#FFC000\""));
		EXPECT_EQ(1u, count(styles, L"fo:background-color=\"#000000\""));
		EXPECT_EQ(2u, count(styles, L"fo:background-color=\"#FFFFFF\""));
	}
}

TEST(XlsxToOds, SystemColours)
{
	check_system_colours(L"ExampleFiles/sheet_system_colours.xlsx");
}

// The same cells with a custom palette of 64 entries, which does not hold 64 and 65.
TEST(XlsxToOds, SystemColoursWithCustomPalette)
{
	check_system_colours(L"ExampleFiles/sheet_system_colours_palette.xlsx");
}

// An indexed tab colour in a file without a styles part: the default palette applies (10 = red).
TEST(XlsxToOds, IndexedColourWithoutStyles)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/sheet_colour_without_styles.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";

	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_FALSE(content.empty()) << "content.xml is missing";
	EXPECT_TRUE(is_well_formed(content));
	EXPECT_EQ(1u, count(content, L"tableooo:tab-color=\"#FF0000\""));
}

// A custom palette whose first entries have no rgb; the font uses entry 1, which is white.
TEST(XlsxToOds, PaletteEntryWithoutColour)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/sheet_palette_entry_without_colour.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";

	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_FALSE(content.empty()) << "content.xml is missing";
	EXPECT_TRUE(is_well_formed(content));
	EXPECT_EQ(1u, count(content, L"fo:color=\"#FFFFFF\""));
}
