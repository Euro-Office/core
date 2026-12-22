/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// CXmlLiteReader hands its bytes to libxml2 through a read callback (xmlReaderForIO), so libxml2 does not keep a second
// copy of each part. libxml2 then pulls the input in small pieces instead of seeing it whole. Each test reads input
// that crosses many of those pieces, or that takes one of the reader's other entry points, and checks that every
// element, attribute and text comes out as written.

#include "common.h"

#include "../../DesktopEditor/common/File.h"
#include "../../DesktopEditor/xml/include/xmlutils.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33))
#include <malloc.h>
#define XML_READER_TEST_HEAP_SIZE
#endif

namespace
{
	// One entry per element ("<name"), attribute ("@name=value") and text of a <t> element ("=text").
	std::vector<std::wstring> Walk(XmlUtils::CXmlLiteReader& oReader)
	{
		std::vector<std::wstring> arEvents;
		while (oReader.ReadNextNode())
		{
			const std::wstring sName = oReader.GetName();
			arEvents.push_back(L"<" + sName);
			if (oReader.MoveToFirstAttribute())
			{
				do
					arEvents.push_back(L"@" + oReader.GetName() + L"=" + oReader.GetText());
				while (oReader.MoveToNextAttribute());
				oReader.MoveToElement();
			}
			if (L"t" == sName)
				arEvents.push_back(L"=" + oReader.GetText2());
		}
		return arEvents;
	}

	struct CDocument
	{
		std::string sXml;                     // UTF-8
		std::vector<std::wstring> arExpected; // what Walk has to return for it
	};

	// About 1.5 MB: many rows with non-ASCII text and escaped characters, then one attribute and one text node that are
	// each far bigger than one read of the callback, so multi-byte characters and references are split between reads.
	CDocument MakeDocument()
	{
		CDocument oDoc;
		oDoc.sXml = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<root>\n";
		oDoc.arExpected.push_back(L"<root");
		for (int i = 1; i <= 20000; ++i)
		{
			const std::string sI = std::to_string(i);
			const std::wstring wsI = std::to_wstring(i);
			oDoc.sXml += "<r i=\"" + sI + "\" s=\"Строка\"><t>row " + sI + " Мир 😀 &amp; &lt;x&gt;</t></r>\n";
			oDoc.arExpected.push_back(L"<r");
			oDoc.arExpected.push_back(L"@i=" + wsI);
			oDoc.arExpected.push_back(L"@s=Строка");
			oDoc.arExpected.push_back(L"<t");
			oDoc.arExpected.push_back(L"=row " + wsI + L" Мир 😀 & <x>");
		}
		std::string sBig;
		std::wstring wsBig;
		for (int i = 0; i < 20000; ++i)
		{
			sBig += "Мир😀&amp;";
			wsBig += L"Мир😀&";
		}
		oDoc.sXml += "<r big=\"" + sBig + "\"><t>" + sBig + "</t></r>\n</root>\n";
		oDoc.arExpected.push_back(L"<r");
		oDoc.arExpected.push_back(L"@big=" + wsBig);
		oDoc.arExpected.push_back(L"<t");
		oDoc.arExpected.push_back(L"=" + wsBig);
		return oDoc;
	}

	const CDocument& Document()
	{
		static const CDocument oDoc = MakeDocument();
		return oDoc;
	}

	const std::wstring& ScratchDir()
	{
		static const std::wstring sDir = GetWorkDir();
		return sDir;
	}

	std::wstring WriteFile(const std::wstring& sName, const std::string& sBytes)
	{
		const std::wstring sFile = ScratchDir() + FILE_SEPARATOR_STR + sName;
		NSFile::CFileBinary oFile;
		EXPECT_TRUE(oFile.CreateFileW(sFile));
		oFile.WriteFile((BYTE*)sBytes.data(), (DWORD)sBytes.size());
		oFile.CloseFile();
		return sFile;
	}

	// Compares without printing a 1.5 MB diff when the walks differ.
	void ExpectSameEvents(const std::vector<std::wstring>& arActual, const std::vector<std::wstring>& arExpected)
	{
		ASSERT_EQ(arActual.size(), arExpected.size());
		for (size_t i = 0; i < arExpected.size(); ++i)
			ASSERT_TRUE(arActual[i] == arExpected[i]) << "first difference at event " << i;
	}
}

TEST(XmlLiteReaderInput, FromStringA)
{
	XmlUtils::CXmlLiteReader oReader;
	ASSERT_TRUE(oReader.FromStringA(Document().sXml));
	ExpectSameEvents(Walk(oReader), Document().arExpected);
}

TEST(XmlLiteReaderInput, FromStringAWithSize)
{
	XmlUtils::CXmlLiteReader oReader;
	ASSERT_TRUE(oReader.FromStringA(Document().sXml.data(), (int)Document().sXml.size()));
	ExpectSameEvents(Walk(oReader), Document().arExpected);
}

TEST(XmlLiteReaderInput, FromString)
{
	const std::string& sXml = Document().sXml;
	XmlUtils::CXmlLiteReader oReader;
	ASSERT_TRUE(oReader.FromString(NSFile::CUtf8Converter::GetUnicodeStringFromUTF8((BYTE*)sXml.data(), (LONG)sXml.size())));
	ExpectSameEvents(Walk(oReader), Document().arExpected);
}

// FromFile skips leading NUL, LF, tab and space, so libxml2 starts reading part way into the buffer. MoveToStart has
// to start at the same place: libxml2 reads nothing from a part whose XML declaration does not come first (an FB2
// file read twice lost its description that way).
TEST(XmlLiteReaderInput, FromFileAfterLeadingWhitespace)
{
	const std::string sPrefix(" \n\t\0\0 \n", 7);
	const std::wstring sFile = WriteFile(L"leading.xml", sPrefix + Document().sXml);
	XmlUtils::CXmlLiteReader oReader;
	ASSERT_TRUE(oReader.FromFile(sFile));
	ExpectSameEvents(Walk(oReader), Document().arExpected);

	ASSERT_TRUE(oReader.MoveToStart());
	ExpectSameEvents(Walk(oReader), Document().arExpected);

	// the next input of the same reader starts at its own first byte again
	ASSERT_TRUE(oReader.FromStringA("<root><t>x</t></root>"));
	ASSERT_TRUE(oReader.MoveToStart());
	ExpectSameEvents(Walk(oReader), {L"<root", L"<t", L"=x"});
}

// FromFile converts a windows-* part to UTF-8 itself and gives libxml2 a new buffer.
TEST(XmlLiteReaderInput, FromFileWindows1251)
{
#ifdef __APPLE__
	// CUnicodeConverter::toUnicode(..., int) asks ICU for the code page by number (ucnv_openCCSID with UCNV_UNKNOWN),
	// which ICU refuses for every windows-* code page. Linux falls back to iconv and Windows to MultiByteToWideChar;
	// macOS has no fallback and reads the bytes as Latin-1. That is older than this reader and is fixed separately.
	GTEST_SKIP() << "windows-* code pages are not converted on macOS";
#endif
	// "Мир" and "При" in windows-1251
	const std::string sXml = "<?xml version=\"1.0\" encoding=\"windows-1251\"?><root a=\"\xCF\xF0\xE8\"><t>\xCC\xE8\xF0</t></root>";
	const std::wstring sFile = WriteFile(L"cp1251.xml", sXml);
	XmlUtils::CXmlLiteReader oReader;
	ASSERT_TRUE(oReader.FromFile(sFile));
	ExpectSameEvents(Walk(oReader), {L"<root", L"@a=При", L"<t", L"=Мир"});
}

// A UTF-16 part with a byte order mark goes to libxml2 as it is; libxml2 detects the encoding from the first bytes.
TEST(XmlLiteReaderInput, FromFileUtf16)
{
	const std::u16string sXml = u"<?xml version=\"1.0\" encoding=\"UTF-16\"?><root a=\"При\"><t>Мир 😀</t></root>";
	std::string sBytes = "\xFF\xFE";
	for (char16_t c : sXml)
	{
		sBytes += (char)(c & 0xFF);
		sBytes += (char)(c >> 8);
	}
	const std::wstring sFile = WriteFile(L"utf16.xml", sBytes);
	XmlUtils::CXmlLiteReader oReader;
	ASSERT_TRUE(oReader.FromFile(sFile));
	ExpectSameEvents(Walk(oReader), {L"<root", L"@a=При", L"<t", L"=Мир 😀"});
}

// MoveToStart builds a new libxml2 reader over the same buffer.
TEST(XmlLiteReaderInput, MoveToStartReadsAgain)
{
	XmlUtils::CXmlLiteReader oReader;
	ASSERT_TRUE(oReader.FromStringA(Document().sXml));
	ExpectSameEvents(Walk(oReader), Document().arExpected);

	ASSERT_TRUE(oReader.MoveToStart());
	ExpectSameEvents(Walk(oReader), Document().arExpected);

	// again after reading only part of it
	ASSERT_TRUE(oReader.MoveToStart());
	for (int i = 0; i < 100; ++i)
		ASSERT_TRUE(oReader.ReadNextNode());
	ASSERT_TRUE(oReader.MoveToStart());
	ExpectSameEvents(Walk(oReader), Document().arExpected);
}

// Empty input is accepted but gives no nodes; only a file that cannot be opened is refused.
TEST(XmlLiteReaderInput, EmptyInput)
{
	XmlUtils::CXmlLiteReader oFresh;
	EXPECT_FALSE(oFresh.MoveToStart());
	EXPECT_FALSE(oFresh.ReadNextNode());

	XmlUtils::CXmlLiteReader oString;
	EXPECT_TRUE(oString.FromString(L""));
	EXPECT_FALSE(oString.ReadNextNode());

	XmlUtils::CXmlLiteReader oStringA;
	EXPECT_TRUE(oStringA.FromStringA(std::string()));
	EXPECT_FALSE(oStringA.ReadNextNode());

	XmlUtils::CXmlLiteReader oFile;
	EXPECT_TRUE(oFile.FromFile(WriteFile(L"empty.xml", std::string())));
	EXPECT_FALSE(oFile.ReadNextNode());

	XmlUtils::CXmlLiteReader oBlank;
	EXPECT_TRUE(oBlank.FromFile(WriteFile(L"blank.xml", " \n\t ")));
	EXPECT_FALSE(oBlank.ReadNextNode());

	XmlUtils::CXmlLiteReader oMissing;
	EXPECT_FALSE(oMissing.FromFile(ScratchDir() + FILE_SEPARATOR_STR + L"missing.xml"));
	EXPECT_FALSE(oMissing.ReadNextNode());
	EXPECT_FALSE(oMissing.MoveToStart());
}

// The pointer and size overload drops what it read before, like the other entry points, and refuses a NULL pointer
// or a negative size instead of allocating with it.
TEST(XmlLiteReaderInput, FromStringAWithSizeReplacesAndChecksInput)
{
	XmlUtils::CXmlLiteReader oReader;
	ASSERT_TRUE(oReader.FromStringA(Document().sXml));
	ASSERT_TRUE(oReader.ReadNextNode());

	const std::string sSecond = "<other><t>x</t></other>";
	ASSERT_TRUE(oReader.FromStringA(sSecond.data(), (int)sSecond.size()));
	ExpectSameEvents(Walk(oReader), {L"<other", L"<t", L"=x"});

	EXPECT_FALSE(oReader.FromStringA(sSecond.data(), -1));
	EXPECT_FALSE(oReader.ReadNextNode());
	EXPECT_FALSE(oReader.MoveToStart());

	EXPECT_FALSE(oReader.FromStringA(NULL, 10));
	EXPECT_FALSE(oReader.ReadNextNode());
}

// A part cut off in the middle: the reader returns every row before the cut and then stops.
TEST(XmlLiteReaderInput, TruncatedInput)
{
	const std::string& sXml = Document().sXml;
	const std::string sCut = sXml.substr(0, sXml.size() / 2);

	// rows whose start tag is before the cut; the last of them may be cut inside
	size_t nStarted = 0;
	for (size_t nPos = sCut.find("<r "); std::string::npos != nPos; nPos = sCut.find("<r ", nPos + 1))
		++nStarted;
	ASSERT_GT(nStarted, 1000u);

	XmlUtils::CXmlLiteReader oReader;
	ASSERT_TRUE(oReader.FromStringA(sCut));
	const std::vector<std::wstring> arEvents = Walk(oReader);
	const std::vector<std::wstring>& arExpected = Document().arExpected;

	// <root, then 5 events per row: every complete row, and at most the whole of the cut one
	const size_t nComplete = 1 + 5 * (nStarted - 1);
	ASSERT_GE(arEvents.size(), nComplete);
	ASSERT_LE(arEvents.size(), nComplete + 5);
	for (size_t i = 0; i < nComplete; ++i)
		ASSERT_TRUE(arEvents[i] == arExpected[i]) << "first difference at event " << i;
	// what comes from the cut row is a start of it
	for (size_t i = nComplete; i < arEvents.size(); ++i)
		ASSERT_EQ(0u, arExpected[i].find(arEvents[i])) << "event " << i << " is not a start of the expected one";
}

// The reason for reading through a callback: libxml2 must not take its own copy of the whole part. Reading a part
// that is held once in the reader may add only libxml2's working memory, far less than the part itself.
TEST(XmlLiteReaderInput, DoesNotCopyTheWholePart)
{
#ifndef XML_READER_TEST_HEAP_SIZE
	GTEST_SKIP() << "needs glibc mallinfo2 to measure the heap";
#else
	// many small rows, so that libxml2's own buffers stay small next to the part
	std::string sXml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<root>\n";
	for (int i = 0; i < 200000; ++i)
		sXml += "<r i=\"" + std::to_string(i) + "\"><t>row text with some length " + std::to_string(i) + "</t></r>\n";
	sXml += "</root>\n";
	const size_t nPart = sXml.size();
	ASSERT_GT(nPart, 8u * 1024 * 1024);

	auto HeapInUse = []() {
		const struct mallinfo2 oInfo = mallinfo2();
		return oInfo.uordblks + oInfo.hblkhd;
	};

	XmlUtils::CXmlLiteReader oReader;
	const size_t nBefore = HeapInUse();
	ASSERT_TRUE(oReader.FromStringA(sXml.data(), (int)nPart));

	// the reader's own copy of the part is expected; a second one is not
	size_t nPeak = HeapInUse();
	size_t nNodes = 0;
	while (oReader.ReadNextNode())
	{
		if (0 == (++nNodes % 1000))
			nPeak = (std::max)(nPeak, HeapInUse());
	}
	nPeak = (std::max)(nPeak, HeapInUse());
	ASSERT_EQ(1u + 2 * 200000, nNodes);

	const size_t nGrowth = nPeak > nBefore ? nPeak - nBefore : 0;
	RecordProperty("part_bytes", std::to_string(nPart));
	RecordProperty("heap_growth_bytes", std::to_string(nGrowth));
	EXPECT_LT(nGrowth, nPart + nPart / 2) << "reading a part of " << nPart << " bytes grew the heap by " << nGrowth;
#endif
}
