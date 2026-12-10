// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// NSFile::CUtf8Converter copies runs of plain ASCII in blocks (8 and 16 bytes when decoding UTF-8, 4 and 8 characters
// when writing UTF-16) and counts UTF-16 sizes in blocks too. Each test compares the library with a plain
// per-character reference written the way the code was before the blocks: the converters are used by every format,
// and the sheetData scanner tests cannot see a bug here because both of their paths call the same converter.
//
// The blocks exist only where wchar_t has 4 bytes, so the tests are skipped elsewhere.

#include "gtest/gtest.h"

#include "../File.h"

#include <cstring>
#include <random>
#include <string>
#include <vector>

using NSFile::CUtf8Converter;

namespace
{
	bool IsHex(BYTE c)
	{
		return ('0' <= c && c <= '9') || ('A' <= c && c <= 'F') || ('a' <= c && c <= 'f');
	}
	int HexValue(BYTE c)
	{
		if (c <= '9')
			return c - '0';
		if (c <= 'F')
			return c - 'A' + 10;
		return c - 'a' + 10;
	}

	// "_xHHHH_" stands for the character HHHH. It is looked for at every byte, also when it runs past the count.
	long RefEscape(const BYTE* p)
	{
		if (p[0] != '_' || p[1] != 'x' || p[6] != '_')
			return -1;
		long nCode = 0;
		for (int i = 2; i < 6; ++i)
		{
			if (!IsHex(p[i]))
				return -1;
			nCode = nCode * 16 + HexValue(p[i]);
		}
		return nCode;
	}

	// The decoder one byte at a time. Like the library it trusts the lead byte and reads the continuation bytes (and
	// the escape) past lCount; the 6-byte form advances by 5.
	std::vector<wchar_t> RefDecode(const BYTE* p, LONG lCount)
	{
		std::vector<wchar_t> arOut;
		LONG i = 0;
		while (i < lCount)
		{
			const BYTE b = p[i];
			if (b < 0x80)
			{
				const long nCode = RefEscape(p + i);
				if (nCode < 0)
				{
					arOut.push_back((wchar_t)b);
					++i;
				}
				else
				{
					arOut.push_back((wchar_t)nCode);
					i += 7;
				}
			}
			else if (0 == (b & 0x20))
			{
				arOut.push_back((wchar_t)(((b & 0x1F) << 6) | (p[i + 1] & 0x3F)));
				i += 2;
			}
			else if (0 == (b & 0x10))
			{
				arOut.push_back((wchar_t)(((b & 0x0F) << 12) | ((p[i + 1] & 0x3F) << 6) | (p[i + 2] & 0x3F)));
				i += 3;
			}
			else if (0 == (b & 0x0F) || 0 == (b & 0x08))
			{
				arOut.push_back((wchar_t)(((b & 0x07) << 18) | ((p[i + 1] & 0x3F) << 12) | ((p[i + 2] & 0x3F) << 6) | (p[i + 3] & 0x3F)));
				i += 4;
			}
			else if (0 == (b & 0x04))
			{
				arOut.push_back((wchar_t)(((b & 0x03) << 24) | ((p[i + 1] & 0x3F) << 18) | ((p[i + 2] & 0x3F) << 12) |
										  ((p[i + 3] & 0x3F) << 6) | (p[i + 4] & 0x3F)));
				i += 5;
			}
			else
			{
				arOut.push_back((wchar_t)(((b & 0x01) << 30) | ((p[i + 1] & 0x3F) << 24) | ((p[i + 2] & 0x3F) << 18) |
										  ((p[i + 3] & 0x3F) << 12) | ((p[i + 4] & 0x3F) << 6) | (p[i + 5] & 0x3F)));
				i += 5;
			}
		}
		return arOut;
	}

	// Compares the library decoder with the reference on the first lCount bytes of sInput. The buffer is padded with
	// NULs, as a NUL-terminated buffer would be, because both read past lCount.
	::testing::AssertionResult DecodesLikeReference(const std::string& sInput, LONG lCount)
	{
		std::vector<BYTE> arIn(sInput.begin(), sInput.end());
		arIn.resize(sInput.size() + 16, 0);
		const std::vector<wchar_t> arRef = RefDecode(arIn.data(), lCount);

		std::vector<wchar_t> arOut(lCount + 16, (wchar_t)0x7777);
		wchar_t* pOut = arOut.data();
		LONG lOut = -1;
		CUtf8Converter::GetUnicodeStringFromUTF8WithHHHH(arIn.data(), lCount, pOut, lOut);

		if (lOut != (LONG)arRef.size())
			return ::testing::AssertionFailure() << "length " << lOut << ", expected " << arRef.size();
		for (size_t i = 0; i < arRef.size(); ++i)
		{
			if (arOut[i] != arRef[i])
				return ::testing::AssertionFailure() << "character " << i << " is " << (long)arOut[i] << ", expected " << (long)arRef[i];
		}
		if (arOut[arRef.size()] != 0)
			return ::testing::AssertionFailure() << "no terminating NUL";
		return ::testing::AssertionSuccess();
	}

	std::string Describe(const std::string& s)
	{
		static const char* c_sDigits = "0123456789abcdef";
		std::string sOut;
		for (unsigned char c : s)
		{
			if (c >= 0x20 && c < 0x7F)
			{
				sOut += (char)c;
			}
			else
			{
				sOut += "\\x";
				sOut += c_sDigits[c >> 4];
				sOut += c_sDigits[c & 15];
			}
		}
		return sOut;
	}

	// UTF-16LE as the library writes it: characters above U+FFFF as a surrogate pair, the rest as one unit (also
	// lone surrogates); only the low 20 bits of the excess are kept.
	std::vector<BYTE> RefUtf16(const wchar_t* p, LONG lCount, bool bBom)
	{
		std::vector<BYTE> arOut;
		if (bBom)
			arOut.insert(arOut.end(), {0xEF, 0xBB, 0xBF});
		auto add = [&arOut](unsigned int nUnit) {
			arOut.push_back((BYTE)(nUnit & 0xFF));
			arOut.push_back((BYTE)((nUnit >> 8) & 0xFF));
		};
		for (LONG i = 0; i < lCount; ++i)
		{
			unsigned int nCode = (unsigned int)p[i];
			if (nCode <= 0xFFFF)
			{
				add(nCode);
			}
			else
			{
				nCode = (nCode - 0x10000) & 0xFFFFF;
				add(0xD800 | ((nCode >> 10) & 0x3FF));
				add(0xDC00 | (nCode & 0x3FF));
			}
		}
		return arOut;
	}
	long RefUtf16Size(const wchar_t* p, LONG lCount, bool bBom)
	{
		long nSize = bBom ? 3 : 0;
		for (LONG i = 0; i < lCount; ++i)
			nSize += ((unsigned int)p[i] <= 0xFFFF) ? 2 : 4;
		return nSize;
	}

	::testing::AssertionResult Utf16LikeReference(const std::vector<wchar_t>& arInput, bool bBom)
	{
		const LONG lCount = (LONG)arInput.size();
		const long nRefSize = RefUtf16Size(arInput.data(), lCount, bBom);
		const long nSize = CUtf8Converter::GetUtf16SizeFromUnicode(arInput.data(), lCount, bBom);
		if (nSize != nRefSize)
			return ::testing::AssertionFailure() << "size " << nSize << ", expected " << nRefSize;

		const std::vector<BYTE> arRef = RefUtf16(arInput.data(), lCount, bBom);
		// Room for the reference plus the terminating NUL pair; the rest must stay untouched.
		std::vector<BYTE> arOut(arRef.size() + 2 + 16, 0xAB);
		BYTE* pOut = arOut.data();
		int nOut = -1;
		CUtf8Converter::GetUtf16StringFromUnicode_4bytes(arInput.data(), lCount, pOut, nOut, bBom);
		if (nOut != (int)arRef.size())
			return ::testing::AssertionFailure() << "length " << nOut << ", expected " << arRef.size();
		if (!arRef.empty() && 0 != memcmp(arOut.data(), arRef.data(), arRef.size()))
			return ::testing::AssertionFailure() << "different bytes";
		if (arOut[arRef.size()] != 0 || arOut[arRef.size() + 1] != 0)
			return ::testing::AssertionFailure() << "no terminating NUL pair";
		for (size_t i = arRef.size() + 2; i < arOut.size(); ++i)
		{
			if (arOut[i] != 0xAB)
				return ::testing::AssertionFailure() << "wrote past the end at " << i;
		}
		return ::testing::AssertionSuccess();
	}

	// Pieces that end an ASCII run or start one: escapes, '_' alone, every UTF-8 length, broken sequences.
	const char* const c_arPieces[] = {
		"_x0041_", "_x005F_", "_x00e9_", "_xFFFF_", "_x12g4_", "_x004_", "_", "__", "_x",
		"\xC3\xA9", "\xE2\x82\xAC", "\xF0\x9F\x98\x80", "\xF8\x88\x80\x80\x80", "\xFC\x84\x80\x80\x80\x80",
		"\x80", "\xC3", "\x7F", "\t"};
}

TEST(Utf8Converter, EveryLengthUpTo40)
{
	if (sizeof(wchar_t) != 4)
		GTEST_SKIP() << "the block paths exist only for a 4-byte wchar_t";
	std::string sAscii;
	for (int i = 0; i < 40; ++i)
		sAscii += (char)('A' + i % 26);
	for (LONG lCount = 0; lCount <= 40; ++lCount)
		EXPECT_TRUE(DecodesLikeReference(sAscii, lCount)) << lCount;
}

// Each piece at every position of an ASCII run of up to 40 bytes, so it lands on, before and across every edge of
// the 8- and 16-byte blocks; every count up to the end, so the input also stops inside the piece.
TEST(Utf8Converter, PiecesAtEveryBlockPosition)
{
	if (sizeof(wchar_t) != 4)
		GTEST_SKIP() << "the block paths exist only for a 4-byte wchar_t";
	for (const char* sPiece : c_arPieces)
	{
		for (int nBefore = 0; nBefore <= 40; ++nBefore)
		{
			const std::string sInput = std::string(nBefore, 'a') + sPiece + std::string(40 - nBefore, 'b');
			for (LONG lCount = 0; lCount <= (LONG)sInput.size(); ++lCount)
			{
				ASSERT_TRUE(DecodesLikeReference(sInput, lCount)) << Describe(sInput) << " count " << lCount;
			}
		}
	}
}

// Non-ASCII text with single ASCII bytes between words, and ASCII runs that end right before a non-ASCII byte.
TEST(Utf8Converter, NonAsciiAfterAsciiRuns)
{
	if (sizeof(wchar_t) != 4)
		GTEST_SKIP() << "the block paths exist only for a 4-byte wchar_t";
	const char* const arWords[] = {"\xD0\x9F\xD1\x80\xD0\xB8", "\xE4\xB8\xAD\xE6\x96\x87", "\xF0\x9F\x98\x80"};
	for (const char* sWord : arWords)
	{
		for (int nRun = 0; nRun <= 33; ++nRun)
		{
			std::string sInput;
			for (int i = 0; i < 4; ++i)
				sInput += std::string(nRun, 'x') + sWord + " ";
			EXPECT_TRUE(DecodesLikeReference(sInput, (LONG)sInput.size())) << Describe(sInput);
		}
	}
}

TEST(Utf8Converter, RandomMixes)
{
	if (sizeof(wchar_t) != 4)
		GTEST_SKIP() << "the block paths exist only for a 4-byte wchar_t";
	const char* const arLong[] = {"IFERROR(__xludf.DUMMYFUNCTION(\"", "abcdefgh", "ABCDEFGHIJKLMNOP", " "};
	std::mt19937 oRandom(20261210);
	for (int n = 0; n < 50000; ++n)
	{
		std::string sInput;
		const int nParts = (int)(oRandom() % 24);
		for (int k = 0; k < nParts; ++k)
		{
			const unsigned nKind = oRandom() % 3;
			if (0 == nKind)
				sInput += (char)(oRandom() % 256);
			else if (1 == nKind)
				sInput += c_arPieces[oRandom() % (sizeof(c_arPieces) / sizeof(c_arPieces[0]))];
			else
				sInput += arLong[oRandom() % (sizeof(arLong) / sizeof(arLong[0]))];
		}
		const LONG lCount = (LONG)(oRandom() % (sInput.size() + 1));
		ASSERT_TRUE(DecodesLikeReference(sInput, lCount)) << Describe(sInput) << " count " << lCount;
	}
}

// Characters above U+FFFF (and other values the blocks must not take) at every position of up to 40 characters.
TEST(Utf8Converter, Utf16AtEveryBlockPosition)
{
	if (sizeof(wchar_t) != 4)
		GTEST_SKIP() << "the block paths exist only for a 4-byte wchar_t";
	const wchar_t arSpecial[] = {(wchar_t)0x10000, (wchar_t)0x1F600, (wchar_t)0x10FFFF, (wchar_t)0xFFFF, (wchar_t)0xD800,
								 (wchar_t)0xE9, (wchar_t)0x8000, (wchar_t)0x110000, (wchar_t)-1};
	for (bool bBom : {false, true})
	{
		for (LONG lCount = 0; lCount <= 40; ++lCount)
		{
			std::vector<wchar_t> arPlain(lCount);
			for (LONG i = 0; i < lCount; ++i)
				arPlain[i] = (wchar_t)('a' + i % 26);
			EXPECT_TRUE(Utf16LikeReference(arPlain, bBom)) << lCount;
			for (wchar_t cSpecial : arSpecial)
			{
				for (LONG nPos = 0; nPos < lCount; ++nPos)
				{
					std::vector<wchar_t> arInput = arPlain;
					arInput[nPos] = cSpecial;
					ASSERT_TRUE(Utf16LikeReference(arInput, bBom)) << "count " << lCount << " position " << nPos << " character " << (long)cSpecial;
				}
			}
		}
	}
}

TEST(Utf8Converter, Utf16RandomMixes)
{
	if (sizeof(wchar_t) != 4)
		GTEST_SKIP() << "the block paths exist only for a 4-byte wchar_t";
	std::mt19937 oRandom(20261211);
	for (int n = 0; n < 50000; ++n)
	{
		std::vector<wchar_t> arInput(oRandom() % 41);
		for (wchar_t& c : arInput)
		{
			switch (oRandom() % 6)
			{
			case 0: case 1: c = (wchar_t)(oRandom() % 0x80); break;
			case 2: c = (wchar_t)(oRandom() % 0x10000); break;
			case 3: c = (wchar_t)(0x10000 + oRandom() % 0x100000); break;
			case 4: c = (wchar_t)(0xD800 + oRandom() % 0x800); break;
			default: c = (wchar_t)(int)oRandom(); break;
			}
		}
		ASSERT_TRUE(Utf16LikeReference(arInput, 0 == oRandom() % 4)) << n;
	}
}

TEST(Utf8Converter, Utf16SizeOfNoCharacters)
{
	// The 2-byte path returns 2 * lCount for any count, also a negative one.
	if (sizeof(wchar_t) != 4)
		GTEST_SKIP() << "the block paths exist only for a 4-byte wchar_t";
	const wchar_t arInput[] = {L'a', L'b', 0};
	for (LONG lCount : {-5L, -1L, 0L})
	{
		EXPECT_EQ(0, CUtf8Converter::GetUtf16SizeFromUnicode(arInput, lCount, false)) << lCount;
		EXPECT_EQ(3, CUtf8Converter::GetUtf16SizeFromUnicode(arInput, lCount, true)) << lCount;
	}
}
