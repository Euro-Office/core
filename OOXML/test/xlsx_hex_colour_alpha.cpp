/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// Spreadsheet colours given as text: rgb="00B050" (6 digits) and rgb="0B5" (3 digits) have no alpha part and mean an
// opaque colour, as rgb="FF00B050" does. The XLSB reader turns every conditional format colour into such a 6-digit
// value, so a missing alpha shows up in the saved styles.
// CHexColor::Get_A() always returns 255, so the tests check the text form, which carries the stored alpha.

#include "../../OOXML/Common/SimpleTypes_Spreadsheet.h"

#include <gtest/gtest.h>

#include <cstring>
#include <new>
#include <string>

namespace
{
	typedef SimpleTypes::Spreadsheet::CHexColor HexColor;

	// Builds the colour in memory that holds other bytes first, so that a channel the constructor leaves out shows up.
	struct DirtyColor
	{
		alignas(HexColor) unsigned char bytes[sizeof(HexColor)];
		HexColor* color;

		explicit DirtyColor(const std::wstring& value)
		{
			std::memset(bytes, 0xA5, sizeof(bytes));
			color = new (bytes) HexColor(value);
		}
		~DirtyColor()
		{
			color->~HexColor();
		}
	};
}

TEST(XlsxHexColourAlpha, SixDigitsAreOpaque)
{
	DirtyColor plain(L"00B050");
	EXPECT_EQ(L"FF00B050", plain.color->ToString());

	DirtyColor hash(L"#00B050");
	EXPECT_EQ(L"FF00B050", hash.color->ToString());
}

TEST(XlsxHexColourAlpha, ThreeDigitsAreOpaque)
{
	DirtyColor shortForm(L"0B5");
	EXPECT_EQ(L"FF00BB55", shortForm.color->ToString());
}

TEST(XlsxHexColourAlpha, EightDigitsKeepTheirAlpha)
{
	DirtyColor color(L"8000B050");
	EXPECT_EQ(L"8000B050", color.color->ToString());
}

TEST(XlsxHexColourAlpha, OtherLengthsGiveOpaqueBlack)
{
	DirtyColor color(L"12345");
	EXPECT_EQ(L"FF000000", color.color->ToString());
}

TEST(XlsxHexColourAlpha, AssigningSixDigitsDropsTheOldAlpha)
{
	HexColor color(std::wstring(L"8000B050"));
	color = std::wstring(L"FF0000");
	EXPECT_EQ(L"FFFF0000", color.ToString());
}
