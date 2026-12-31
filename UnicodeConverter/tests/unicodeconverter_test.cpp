// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

#include "gtest/gtest.h"

#include "../UnicodeConverter.h"

// SASLprepToUtf8 prepares PDF passwords (PDF 2.0, RFC 4013) and link URIs

TEST(SASLprep, MapsAndNormalizes)
{
	NSUnicodeConverter::CUnicodeConverter converter;
	EXPECT_EQ("IX", converter.SASLprepToUtf8(L"I\u00ADX"));
	EXPECT_EQ("a b", converter.SASLprepToUtf8(L"a\u00A0b"));
	EXPECT_EQ("IV", converter.SASLprepToUtf8(L"\u2163"));
}

// U+FDFA normalizes to 18 UTF-16 units
TEST(SASLprep, NormalizesToLongerText)
{
	NSUnicodeConverter::CUnicodeConverter converter;
	EXPECT_EQ("\xD8\xB5\xD9\x84\xD9\x89 \xD8\xA7\xD9\x84\xD9\x84\xD9\x87 \xD8\xB9\xD9\x84\xD9\x8A\xD9\x87 \xD9\x88\xD8\xB3\xD9\x84\xD9\x85",
			  converter.SASLprepToUtf8(L"\uFDFA"));
}

// Code points unassigned in Unicode 3.2, such as emoji, are kept, the rest is prepared
TEST(SASLprep, KeepsUnassignedCodePoints)
{
	NSUnicodeConverter::CUnicodeConverter converter;
	EXPECT_EQ("a\xF0\x9F\x98\x80", converter.SASLprepToUtf8(L"a\U0001F600"));
	EXPECT_EQ("\xF0\x9F\x98\x80", converter.SASLprepToUtf8(L"\U0001F600"));
	EXPECT_EQ("IV\xF0\x9F\x98\x80", converter.SASLprepToUtf8(L"\u2163\U0001F600"));
}

TEST(SASLprep, KeepsTextItRejectsAsUtf8)
{
	NSUnicodeConverter::CUnicodeConverter converter;
	EXPECT_EQ("a\x07" "b", converter.SASLprepToUtf8(L"a\x07" L"b"));
}

TEST(SASLprep, KeepsTextItMapsToNothingAsUtf8)
{
	NSUnicodeConverter::CUnicodeConverter converter;
	EXPECT_EQ("\xC2\xAD", converter.SASLprepToUtf8(L"\u00AD"));
}

// RFC 3454 bidi rules reject right-to-left text that ends with a digit
TEST(SASLprep, KeepsRightToLeftTextItRejects)
{
	NSUnicodeConverter::CUnicodeConverter converter;
	EXPECT_EQ("\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D" "1", converter.SASLprepToUtf8(L"\u05E9\u05DC\u05D5\u05DD" L"1"));
}

// Where wchar_t has 4 bytes it can hold values that are no code point
TEST(SASLprep, ReplacesInvalidCodePoints)
{
	if (sizeof(wchar_t) != 4)
		return;
	NSUnicodeConverter::CUnicodeConverter converter;
	EXPECT_EQ("a\xEF\xBF\xBD", converter.SASLprepToUtf8(std::wstring(L"a") + (wchar_t)0xD800));
	EXPECT_EQ("\xEF\xBF\xBD", converter.SASLprepToUtf8(std::wstring(1, (wchar_t)0x110000)));
}

TEST(SASLprep, EmptyStaysEmpty)
{
	NSUnicodeConverter::CUnicodeConverter converter;
	EXPECT_EQ("", converter.SASLprepToUtf8(L""));
}

// A character outside the BMP is one wchar_t where wchar_t has 4 bytes, but two UTF-16 units

TEST(UnicodeConverter, FromUnicodeKeepsCharactersOutsideTheBmp)
{
	NSUnicodeConverter::CUnicodeConverter converter;
	EXPECT_EQ("a\xF0\x9F\x98\x80" "b", converter.fromUnicode(std::wstring(L"a\U0001F600b"), "UTF-8"));
}

TEST(UnicodeConverter, SASLprepKeepsCharactersOutsideTheBmp)
{
	NSUnicodeConverter::CUnicodeConverter converter;
	EXPECT_EQ("a\xF0\x90\x90\x80", converter.SASLprepToUtf8(L"a\U00010400"));
}
