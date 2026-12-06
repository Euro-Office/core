// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

#include "gtest/gtest.h"

#include "../UnicodeConverter.h"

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
