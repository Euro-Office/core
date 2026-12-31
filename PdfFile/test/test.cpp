/*
 * Copyright (C) Ascensio System SIA, 2009-2026
 *
 * This program is a free software product. You can redistribute it and/or
 * modify it under the terms of the GNU Affero General Public License (AGPL)
 * version 3 as published by the Free Software Foundation, together with the
 * additional terms provided in the LICENSE file.
 *
 * This program is distributed WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. For
 * details, see the GNU AGPL at: https://www.gnu.org/licenses/agpl-3.0.html
 *
 * You can contact Ascensio System SIA by email at info@onlyoffice.com
 * or by postal mail at 20A-6 Ernesta Birznieka-Upisha Street, Riga,
 * LV-1050, Latvia, European Union.
 *
 * The interactive user interfaces in modified versions of the Program
 * are required to display Appropriate Legal Notices in accordance with
 * Section 5 of the GNU AGPL version 3.
 *
 * No trademark rights are granted under this License.
 *
 * All non-code elements of the Product, including illustrations,
 * icon sets, and technical writing content, are licensed under the
 * Creative Commons Attribution-ShareAlike 4.0 International License:
 * https://creativecommons.org/licenses/by-sa/4.0/legalcode
 *
 * This license applies only to such non-code elements and does not
 * modify or replace the licensing terms applicable to the Program's
 * source code, which remains licensed under the GNU Affero General
 * Public License v3.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 */

/*
 * SPDX-FileCopyrightText: Euro-Office contributors
 * Modified by Euro-Office contributors, see MODIFICATIONS.txt
 */
// CPdfFile: writing, reading, editing, splitting, merging, passwords,
// metadata and signatures. Every test builds the PDFs it needs with CPdfFile's
// own writer, so there are no fixtures. A page is recognised by its size and
// by the colour of a rectangle covering it, read back by rendering the page.

#include "gtest/gtest.h"
#include "../../DesktopEditor/common/File.h"
#include "../../DesktopEditor/common/Directory.h"
#include "../../DesktopEditor/graphics/pro/Fonts.h"
#include "../../DesktopEditor/xmlsec/src/include/CertificateCommon.h"
#include "../PdfFile.h"
#include "../PdfWriter.h"
#include "pdf_reader.h"
#include "../../DesktopEditor/graphics/MetafileToRenderer.h"
#include "../../DesktopEditor/graphics/MetafileToRendererReader.h"
#include "../../DesktopEditor/graphics/commands/DocInfo.h"
#include "../../DesktopEditor/graphics/commands/FormField.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace
{
	struct PageSpec
	{
		double dWidthMM;
		double dHeightMM;
		LONG lColor; // renderer colour, 0xBBGGRR
	};

	// Distinct colours, far apart in every channel combination
	const LONG c_lRed   = 0x0000FF;
	const LONG c_lGreen = 0x00FF00;
	const LONG c_lBlue  = 0xFF0000;
	const LONG c_lBlack = 0x000000;

	const PageSpec c_oA4       = { 210.0, 297.0, c_lRed };
	const PageSpec c_oLandscape = { 297.0, 210.0, c_lGreen };
	const PageSpec c_oLetter   = { 215.9, 279.4, c_lBlue };

	// VerifySign() result bits (ICertificate::VerifyPKCS7)
	const int c_nSignIntact   = 1 << 0; // the signed bytes are unchanged
	const int c_nSignVerified = 1 << 1; // and the certificate verifies

	// Reads 4-byte little-endian ints from the length-prefixed buffers
	// CPdfFile returns.
	int ReadInt(const BYTE* p)
	{
		return p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24);
	}
}

// A one-page PDF with one signature field, built in memory for the VerifySign
// tests. /ByteRange holds four 10-digit numbers and /Contents a zero-filled
// hex string, both filled in later
struct CTestSignedPdf
{
	std::string sData;
	size_t nByteRangePos; // first digit of /ByteRange
	size_t nGapStart;     // "<" of /Contents
	size_t nGapEnd;       // just after ">" of /Contents
};

static const size_t c_nTestSignSize = 8192; // room for the signature, in bytes

static CTestSignedPdf MakeSignaturePdf(const std::string& sSubFilter)
{
	const std::string sRange = "0000000000 0000000000 0000000000 0000000000";
	const std::string sContents(2 * c_nTestSignSize, '0');

	std::vector<std::string> arrObjects;
	arrObjects.push_back("<< /Type /Catalog /Pages 2 0 R /AcroForm << /Fields [4 0 R] /SigFlags 3 >> >>");
	arrObjects.push_back("<< /Type /Pages /Kids [3 0 R] /Count 1 >>");
	arrObjects.push_back("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Annots [4 0 R] >>");
	arrObjects.push_back("<< /Type /Annot /Subtype /Widget /FT /Sig /T (Signature1) /F 132 /Rect [0 0 0 0] /P 3 0 R /V 5 0 R >>");
	arrObjects.push_back("<< /Type /Sig /Filter /Adobe.PPKLite /SubFilter /" + sSubFilter +
						 " /ByteRange [" + sRange + "] /Contents <" + sContents + "> >>");

	CTestSignedPdf oPdf;
	std::string& s = oPdf.sData;
	s = "%PDF-1.7\n";

	std::vector<size_t> arrOffsets;
	for (size_t i = 0; i < arrObjects.size(); ++i)
	{
		arrOffsets.push_back(s.length());
		s += std::to_string(i + 1) + " 0 obj\n" + arrObjects[i] + "\nendobj\n";
	}

	size_t nXref = s.length();
	s += "xref\n0 " + std::to_string(arrObjects.size() + 1) + "\n0000000000 65535 f \n";
	for (size_t i = 0; i < arrOffsets.size(); ++i)
	{
		char sEntry[32];
		snprintf(sEntry, sizeof(sEntry), "%010u 00000 n \n", (unsigned int)arrOffsets[i]);
		s += sEntry;
	}
	s += "trailer\n<< /Size " + std::to_string(arrObjects.size() + 1) + " /Root 1 0 R >>\n";
	s += "startxref\n" + std::to_string(nXref) + "\n%%EOF\n";

	oPdf.nByteRangePos = s.find("/ByteRange [") + 12;
	oPdf.nGapStart     = s.find("/Contents <") + 10;
	oPdf.nGapEnd       = oPdf.nGapStart + sContents.length() + 2;
	return oPdf;
}

// Writes the four /ByteRange values over the placeholders, each 10 characters wide
static bool SetByteRange(CTestSignedPdf& oPdf, long long nStart1, long long nLen1, long long nStart2, long long nLen2)
{
	char sRange[64];
	snprintf(sRange, sizeof(sRange), "%010lld %010lld %010lld %010lld", nStart1, nLen1, nStart2, nLen2);
	if (strlen(sRange) != 43)
		return false;
	oPdf.sData.replace(oPdf.nByteRangePos, 43, sRange);
	return true;
}

// Sets /ByteRange, signs the bytes it names as a detached PKCS#7 signature and
// writes the signature into /Contents
static bool SignByteRange(CTestSignedPdf& oPdf, ICertificate* pCertificate, size_t nStart1, size_t nLen1, size_t nStart2, size_t nLen2)
{
	if (!SetByteRange(oPdf, (long long)nStart1, (long long)nLen1, (long long)nStart2, (long long)nLen2))
		return false;

	std::string sSigned = oPdf.sData.substr(nStart1, nLen1) + oPdf.sData.substr(nStart2, nLen2);

	unsigned char* pSign = nullptr;
	unsigned int nSignLen = 0;
	if (!pCertificate->SignPKCS7((unsigned char*)sSigned.data(), (unsigned int)sSigned.length(), pSign, nSignLen) || !pSign)
		return false;

	bool bRes = nSignLen <= c_nTestSignSize;
	const char* sHex = "0123456789ABCDEF";
	for (unsigned int i = 0; bRes && i < nSignLen; ++i)
	{
		oPdf.sData[oPdf.nGapStart + 1 + 2 * i] = sHex[pSign[i] >> 4];
		oPdf.sData[oPdf.nGapStart + 2 + 2 * i] = sHex[pSign[i] & 0x0F];
	}
	RELEASEARRAYOBJECTS(pSign);
	return bRes;
}

class CPdfFileTest : public testing::Test
{
protected:
	static NSFonts::IApplicationFonts* m_pFonts;
	std::wstring m_wsDir;

	static void SetUpTestSuite()
	{
		// The pages hold only paths: no system fonts needed
		m_pFonts = NSFonts::NSApplication::Create();
		std::vector<std::wstring> arFiles;
		m_pFonts->InitializeFromArrayFiles(arFiles);
	}
	static void TearDownTestSuite()
	{
		RELEASEINTERFACE(m_pFonts);
	}

	void SetUp() override
	{
		const testing::TestInfo* pInfo = testing::UnitTest::GetInstance()->current_test_info();
		m_wsDir = NSFile::GetProcessDirectory() + L"/pdffile_test_out/" + UTF8_TO_U(std::string(pInfo->name()));
		if (NSDirectory::Exists(m_wsDir))
			NSDirectory::DeleteDirectory(m_wsDir);
		NSDirectory::CreateDirectories(m_wsDir);
	}
	void TearDown() override
	{
		if (!HasFailure())
			NSDirectory::DeleteDirectory(m_wsDir);
	}

	std::wstring Path(const std::wstring& wsName) { return m_wsDir + L"/" + wsName; }

	std::unique_ptr<CPdfFile> NewPdf()
	{
		std::unique_ptr<CPdfFile> pPdf(new CPdfFile(m_pFonts));
		std::wstring wsTemp = Path(L"temp");
		NSDirectory::CreateDirectory(wsTemp);
		pPdf->SetTempDirectory(wsTemp);
		return pPdf;
	}

	void AddPage(CPdfFile& oPdf, const PageSpec& oPage)
	{
		oPdf.NewPage();
		oPdf.put_Width(oPage.dWidthMM);
		oPdf.put_Height(oPage.dHeightMM);

		oPdf.put_BrushType(c_BrushTypeSolid);
		oPdf.put_BrushColor1(oPage.lColor);
		oPdf.put_BrushAlpha1(255);
		oPdf.PathCommandStart();
		oPdf.PathCommandMoveTo(0, 0);
		oPdf.PathCommandLineTo(oPage.dWidthMM, 0);
		oPdf.PathCommandLineTo(oPage.dWidthMM, oPage.dHeightMM);
		oPdf.PathCommandLineTo(0, oPage.dHeightMM);
		oPdf.PathCommandClose();
		oPdf.DrawPath(c_nWindingFillMode);
		oPdf.PathCommandEnd();
	}

	// Writes a PDF with these pages. Set up the writer further with prepare.
	template<typename F>
	void WritePdf(const std::wstring& wsPath, const std::vector<PageSpec>& arrPages, F prepare)
	{
		std::unique_ptr<CPdfFile> pPdf = NewPdf();
		pPdf->CreatePdf();
		prepare(*pPdf);
		for (const PageSpec& oPage : arrPages)
			AddPage(*pPdf, oPage);
		ASSERT_EQ(0, pPdf->SaveToFile(wsPath));
	}
	void WritePdf(const std::wstring& wsPath, const std::vector<PageSpec>& arrPages)
	{
		WritePdf(wsPath, arrPages, [](CPdfFile&) {});
	}

	std::unique_ptr<CPdfFile> Load(const std::wstring& wsPath, const wchar_t* wsPassword = nullptr)
	{
		std::unique_ptr<CPdfFile> pPdf = NewPdf();
		EXPECT_TRUE(pPdf->LoadFromFile(wsPath, L"", wsPassword, wsPassword)) << U_TO_UTF8(wsPath);
		return pPdf;
	}

	// Page size in mm
	void PageSize(CPdfFile& oPdf, int nPage, double& dW, double& dH)
	{
		double dDpiX = 0, dDpiY = 0;
		oPdf.GetPageInfo(nPage, &dW, &dH, &dDpiX, &dDpiY);
		dW = dW / dDpiX * 25.4;
		dH = dH / dDpiY * 25.4;
	}

	// Colour in the middle of the rendered page, as 0xBBGGRR
	LONG PageColor(CPdfFile& oPdf, int nPage)
	{
		const int w = 40, h = 40;
		BYTE* pPixels = oPdf.ConvertToPixels(nPage, w, h, true);
		if (!pPixels)
			return -1;
		const BYTE* p = pPixels + ((h / 2) * w + w / 2) * 4;
		LONG lColor = (LONG)p[0] | ((LONG)p[1] << 8) | ((LONG)p[2] << 16);
		delete[] pPixels;
		return lColor;
	}

	// Checks the pages by size and colour, in this order
	void ExpectPages(CPdfFile& oPdf, const std::vector<PageSpec>& arrPages)
	{
		ASSERT_EQ((int)arrPages.size(), oPdf.GetPagesCount());
		for (size_t i = 0; i < arrPages.size(); ++i)
		{
			double dW = 0, dH = 0;
			PageSize(oPdf, (int)i, dW, dH);
			EXPECT_NEAR(arrPages[i].dWidthMM, dW, 0.5) << "page " << i;
			EXPECT_NEAR(arrPages[i].dHeightMM, dH, 0.5) << "page " << i;
			EXPECT_EQ(arrPages[i].lColor, PageColor(oPdf, (int)i)) << "page " << i;
		}
	}

	std::vector<BYTE> ReadAll(const std::wstring& wsPath)
	{
		BYTE* pData = nullptr;
		DWORD dwSize = 0;
		std::vector<BYTE> arrRes;
		if (NSFile::CFileBinary::ReadAllBytes(wsPath, &pData, dwSize))
			arrRes.assign(pData, pData + dwSize);
		RELEASEARRAYOBJECTS(pData);
		return arrRes;
	}
};

NSFonts::IApplicationFonts* CPdfFileTest::m_pFonts = nullptr;

TEST_F(CPdfFileTest, WriteAndRead)
{
	std::wstring wsFile = Path(L"three.pdf");
	WritePdf(wsFile, { c_oA4, c_oLandscape, c_oLetter });

	std::vector<BYTE> arrData = ReadAll(wsFile);
	ASSERT_GE(arrData.size(), 5u);
	EXPECT_EQ(0, memcmp(arrData.data(), "%PDF-", 5));

	std::unique_ptr<CPdfFile> pPdf = Load(wsFile);
	EXPECT_EQ(PdfFile::errorNone, pPdf->GetError());
	ExpectPages(*pPdf, { c_oA4, c_oLandscape, c_oLetter });
}

TEST_F(CPdfFileTest, LoadFromMemory)
{
	std::wstring wsFile = Path(L"one.pdf");
	WritePdf(wsFile, { c_oLetter });

	std::vector<BYTE> arrData = ReadAll(wsFile);
	std::unique_ptr<CPdfFile> pPdf = NewPdf();
	ASSERT_TRUE(pPdf->LoadFromMemory(arrData.data(), (DWORD)arrData.size()));
	ExpectPages(*pPdf, { c_oLetter });
}

TEST_F(CPdfFileTest, NotAPdf)
{
	std::wstring wsFile = Path(L"text.pdf");
	NSFile::CFileBinary::SaveToFile(wsFile, L"this is not a PDF");

	std::unique_ptr<CPdfFile> pPdf = NewPdf();
	EXPECT_FALSE(pPdf->LoadFromFile(wsFile));
	EXPECT_NE(PdfFile::errorNone, pPdf->GetError());
}

TEST_F(CPdfFileTest, DocumentInfo)
{
	std::wstring wsFile = Path(L"info.pdf");
	WritePdf(wsFile, { c_oA4 }, [](CPdfFile& oPdf)
	{
		oPdf.SetDocumentInfo(L"Quarterly report", L"Euro-Office test", L"Subject line", L"alpha, beta");
	});

	std::unique_ptr<CPdfFile> pPdf = Load(wsFile);
	std::string sInfo = U_TO_UTF8(pPdf->GetInfo());
	EXPECT_NE(std::string::npos, sInfo.find("Quarterly report")) << sInfo;
	EXPECT_NE(std::string::npos, sInfo.find("Subject line")) << sInfo;
	EXPECT_NE(std::string::npos, sInfo.find("alpha, beta")) << sInfo;
}

TEST_F(CPdfFileTest, MetaData)
{
	// Docxf forms keep their source document in the PDF this way
	std::string sMeta = "PK\x03\x04 form source with a \0 byte";
	sMeta.push_back('\0');
	sMeta += "and more";

	std::wstring wsFile = Path(L"meta.pdf");
	WritePdf(wsFile, { c_oA4 }, [&](CPdfFile& oPdf)
	{
		oPdf.AddMetaData(L"ONLYOFFICEFORM", (BYTE*)sMeta.data(), (DWORD)sMeta.size());
	});

	BYTE* pData = nullptr;
	DWORD dwLength = 0;
	ASSERT_TRUE(CPdfFile::GetMetaData(wsFile, L"ONLYOFFICEFORM", &pData, dwLength));
	EXPECT_EQ(std::string((char*)pData, dwLength), sMeta);
	RELEASEARRAYOBJECTS(pData);

	EXPECT_FALSE(CPdfFile::GetMetaData(wsFile, L"OTHERNAME", &pData, dwLength));
	RELEASEARRAYOBJECTS(pData);

	std::wstring wsPlain = Path(L"plain.pdf");
	WritePdf(wsPlain, { c_oA4 });
	EXPECT_FALSE(CPdfFile::GetMetaData(wsPlain, L"ONLYOFFICEFORM", &pData, dwLength));
	RELEASEARRAYOBJECTS(pData);
}

TEST_F(CPdfFileTest, Password)
{
	std::wstring wsFile = Path(L"locked.pdf");
	WritePdf(wsFile, { c_oA4, c_oLetter }, [](CPdfFile& oPdf)
	{
		oPdf.SetPassword(L"s3cret");
	});

	std::unique_ptr<CPdfFile> pLocked = NewPdf();
	EXPECT_FALSE(pLocked->LoadFromFile(wsFile));
	EXPECT_EQ(PdfFile::errorEncrypted, pLocked->GetError());

	std::unique_ptr<CPdfFile> pWrong = NewPdf();
	EXPECT_FALSE(pWrong->LoadFromFile(wsFile, L"", L"wrong", L"wrong"));

	std::unique_ptr<CPdfFile> pPdf = Load(wsFile, L"s3cret");
	ExpectPages(*pPdf, { c_oA4, c_oLetter });
}

// SASLprep maps a soft hyphen to nothing, the password must not become empty
TEST_F(CPdfFileTest, PasswordSaslprepMapsToNothing)
{
	std::wstring wsFile = Path(L"locked.pdf");
	WritePdf(wsFile, { c_oA4 }, [](CPdfFile& oPdf)
	{
		oPdf.SetPassword(L"\u00AD");
	});

	std::unique_ptr<CPdfFile> pLocked = NewPdf();
	EXPECT_FALSE(pLocked->LoadFromFile(wsFile));
	EXPECT_EQ(PdfFile::errorEncrypted, pLocked->GetError());

	std::unique_ptr<CPdfFile> pPdf = Load(wsFile, L"\u00AD");
	ExpectPages(*pPdf, { c_oA4 });
}

TEST_F(CPdfFileTest, ChangePassword)
{
	std::wstring wsFile = Path(L"open.pdf");
	WritePdf(wsFile, { c_oLandscape });

	std::wstring wsLocked = Path(L"locked.pdf");
	{
		std::unique_ptr<CPdfFile> pPdf = Load(wsFile);
		EXPECT_GE(pPdf->ChangePassword(wsLocked, L"new-pass"), 0);
	}
	{
		std::unique_ptr<CPdfFile> pPdf = NewPdf();
		EXPECT_FALSE(pPdf->LoadFromFile(wsLocked));
	}

	std::wstring wsUnlocked = Path(L"unlocked.pdf");
	{
		std::unique_ptr<CPdfFile> pPdf = Load(wsLocked, L"new-pass");
		ExpectPages(*pPdf, { c_oLandscape });
		EXPECT_GE(pPdf->ChangePassword(wsUnlocked), 0);
	}
	std::unique_ptr<CPdfFile> pPdf = Load(wsUnlocked);
	ExpectPages(*pPdf, { c_oLandscape });
}

TEST_F(CPdfFileTest, EditDeleteAddMoveRotate)
{
	std::wstring wsFile = Path(L"source.pdf");
	WritePdf(wsFile, { c_oA4, c_oLandscape, c_oLetter });

	std::wstring wsEdited = Path(L"edited.pdf");
	{
		std::unique_ptr<CPdfFile> pPdf = Load(wsFile);
		ASSERT_TRUE(pPdf->EditPdf(wsEdited));
		// EditPage() takes the page's index in the source document,
		// MovePage() its current position: rotate before reordering.
		ASSERT_TRUE(pPdf->EditPage(2));
		pPdf->RotatePage(90);                              // Letter rotated
		ASSERT_TRUE(pPdf->DeletePage(1));                  // A4, Letter
		ASSERT_TRUE(pPdf->MovePage(1, 0));                 // Letter, A4
		ASSERT_TRUE(pPdf->AddPage(2));                     // Letter, A4, new
		pPdf->put_Width(c_oLandscape.dWidthMM);
		pPdf->put_Height(c_oLandscape.dHeightMM);
		pPdf->Close();
	}

	std::unique_ptr<CPdfFile> pPdf = Load(wsEdited);
	ASSERT_EQ(3, pPdf->GetPagesCount());
	EXPECT_EQ(c_lBlue, PageColor(*pPdf, 0));
	EXPECT_EQ(c_lRed, PageColor(*pPdf, 1));
	EXPECT_EQ(90, pPdf->GetRotate(0));
	EXPECT_EQ(0, pPdf->GetRotate(1));

	// The source is unchanged
	std::unique_ptr<CPdfFile> pSource = Load(wsFile);
	ExpectPages(*pSource, { c_oA4, c_oLandscape, c_oLetter });
}

TEST_F(CPdfFileTest, DrawOnPage)
{
	std::wstring wsFile = Path(L"source.pdf");
	WritePdf(wsFile, { c_oA4, c_oLetter });

	std::wstring wsEdited = Path(L"edited.pdf");
	{
		std::unique_ptr<CPdfFile> pPdf = Load(wsFile);
		ASSERT_TRUE(pPdf->EditPdf(wsEdited));
		ASSERT_TRUE(pPdf->EditPage(0));
		// A black square over the middle of the page
		pPdf->put_BrushType(c_BrushTypeSolid);
		pPdf->put_BrushColor1(c_lBlack);
		pPdf->put_BrushAlpha1(255);
		pPdf->PathCommandStart();
		pPdf->PathCommandMoveTo(80, 120);
		pPdf->PathCommandLineTo(130, 120);
		pPdf->PathCommandLineTo(130, 180);
		pPdf->PathCommandLineTo(80, 180);
		pPdf->PathCommandClose();
		pPdf->DrawPath(c_nWindingFillMode);
		pPdf->PathCommandEnd();
		pPdf->Close();
	}

	std::unique_ptr<CPdfFile> pPdf = Load(wsEdited);
	ASSERT_EQ(2, pPdf->GetPagesCount());
	EXPECT_EQ(c_lBlack, PageColor(*pPdf, 0));
	EXPECT_EQ(c_lBlue, PageColor(*pPdf, 1));
}

TEST_F(CPdfFileTest, SplitPages)
{
	std::wstring wsFile = Path(L"source.pdf");
	WritePdf(wsFile, { c_oA4, c_oLandscape, c_oLetter });

	std::unique_ptr<CPdfFile> pPdf = Load(wsFile);
	std::vector<int> arrPages = { 0, 2 };
	BYTE* pSplit = pPdf->SplitPages(arrPages.data(), (unsigned int)arrPages.size());
	ASSERT_NE(nullptr, pSplit);

	// [length including these 4 bytes][PDF]
	int nLength = ReadInt(pSplit);
	ASSERT_GT(nLength, 4);
	std::vector<BYTE> arrPdf(pSplit + 4, pSplit + nLength);
	RELEASEARRAYOBJECTS(pSplit);

	std::unique_ptr<CPdfFile> pPart = NewPdf();
	ASSERT_TRUE(pPart->LoadFromMemory(arrPdf.data(), (DWORD)arrPdf.size()));
	ExpectPages(*pPart, { c_oA4, c_oLetter });
}

TEST_F(CPdfFileTest, MergePages)
{
	std::wstring wsFirst = Path(L"first.pdf");
	std::wstring wsSecond = Path(L"second.pdf");
	WritePdf(wsFirst, { c_oA4 });
	WritePdf(wsSecond, { c_oLandscape, c_oLetter });

	std::wstring wsMerged = Path(L"merged.pdf");
	{
		std::unique_ptr<CPdfFile> pPdf = Load(wsFirst);
		ASSERT_TRUE(pPdf->EditPdf(wsMerged));
		ASSERT_TRUE(pPdf->MergePages(wsSecond));
		pPdf->Close();
	}

	std::unique_ptr<CPdfFile> pPdf = Load(wsMerged);
	ExpectPages(*pPdf, { c_oA4, c_oLandscape, c_oLetter });
}

TEST_F(CPdfFileTest, CopyPagesThroughRenderer)
{
	std::wstring wsFile = Path(L"source.pdf");
	WritePdf(wsFile, { c_oLandscape, c_oA4 });

	std::wstring wsCopy = Path(L"copy.pdf");
	{
		std::unique_ptr<CPdfFile> pSource = Load(wsFile);
		std::unique_ptr<CPdfFile> pCopy = NewPdf();
		pCopy->CreatePdf();
		for (int i = 0; i < pSource->GetPagesCount(); ++i)
		{
			double dW = 0, dH = 0;
			PageSize(*pSource, i, dW, dH);
			pCopy->NewPage();
			pCopy->put_Width(dW);
			pCopy->put_Height(dH);
			pSource->DrawPageOnRenderer(pCopy.get(), i, nullptr);
		}
		ASSERT_EQ(0, pCopy->SaveToFile(wsCopy));
	}

	std::unique_ptr<CPdfFile> pPdf = Load(wsCopy);
	ExpectPages(*pPdf, { c_oLandscape, c_oA4 });
}

class CPdfSignTest : public CPdfFileTest
{
protected:
	// Signs page 0 of wsFile into wsSigned with a new certificate; returns it
	ICertificate* SignInto(const std::wstring& wsFile, const std::wstring& wsSigned)
	{
		std::map<std::wstring, std::wstring> mapProps;
		mapProps.insert(std::make_pair(L"email", L"test@euro-office.example"));
		ICertificate* pCertificate = NSCertificate::GenerateByAlg("rsa2048", mapProps);
		EXPECT_NE(nullptr, pCertificate);
		if (!pCertificate)
			return nullptr;

		std::unique_ptr<CPdfFile> pPdf = Load(wsFile);
		EXPECT_TRUE(pPdf->EditPdf(wsSigned));
		EXPECT_TRUE(pPdf->EditPage(0));
		pPdf->Sign(10, 10, 60, 20);
		// Signing needs EditClose() first, then the byte range is prepared
		pPdf->EditClose();
		EXPECT_TRUE(pPdf->PrepareSignature(wsSigned));

		std::vector<BYTE> arrFile = ReadAll(wsSigned);
		std::vector<BYTE> arrToSign = SignedBytes(arrFile);
		EXPECT_FALSE(arrToSign.empty());

		BYTE* pSignature = nullptr;
		unsigned int nSignature = 0;
		EXPECT_TRUE(pCertificate->SignPKCS7(arrToSign.data(), (unsigned int)arrToSign.size(), pSignature, nSignature));
		EXPECT_TRUE(pPdf->FinalizeSignature(pSignature, nSignature));
		RELEASEARRAYOBJECTS(pSignature);
		pPdf->Close();
		return pCertificate;
	}

	// The bytes /ByteRange [a b c d] covers
	std::vector<BYTE> SignedBytes(const std::vector<BYTE>& arrFile)
	{
		const std::string sKey = "/ByteRange";
		size_t nPos = std::string((const char*)arrFile.data(), arrFile.size()).rfind(sKey);
		if (std::string::npos == nPos)
			return std::vector<BYTE>();
		nPos += sKey.size();
		long arrRange[4] = { 0 };
		if (4 != sscanf((const char*)arrFile.data() + nPos, " [ %ld %ld %ld %ld", &arrRange[0], &arrRange[1], &arrRange[2], &arrRange[3]))
			return std::vector<BYTE>();
		if (arrRange[0] + arrRange[1] > (long)arrFile.size() || arrRange[2] + arrRange[3] > (long)arrFile.size())
			return std::vector<BYTE>();
		std::vector<BYTE> arrRes(arrFile.begin() + arrRange[0], arrFile.begin() + arrRange[0] + arrRange[1]);
		arrRes.insert(arrRes.end(), arrFile.begin() + arrRange[2], arrFile.begin() + arrRange[2] + arrRange[3]);
		return arrRes;
	}

	// A new RSA certificate for signing; the caller releases it
	ICertificate* NewCertificate()
	{
		std::map<std::wstring, std::wstring> mapProps;
		mapProps.insert(std::make_pair(L"email", L"test@euro-office.example"));
		return NSCertificate::GenerateByAlg("rsa2048", mapProps);
	}

	// Writes sPdf to a file and returns what VerifySign reports for its one
	// signature field, or -1 if that fails
	int VerifySignedPdf(const std::string& sPdf, ICertificate* pCertificate)
	{
		std::wstring wsFile = Path(L"signed-bytes.pdf");
		NSFile::CFileBinary oFile;
		if (!oFile.CreateFileW(wsFile))
			return -1;
		oFile.WriteFile((const BYTE*)sPdf.data(), (DWORD)sPdf.length());
		oFile.CloseFile();

		std::vector<std::pair<int, int>> arrResults = Verify(wsFile, pCertificate);
		return arrResults.size() == 1 ? arrResults[0].second : -1;
	}

	// (widget, result) pairs from VerifySign
	std::vector<std::pair<int, int>> Verify(const std::wstring& wsFile, ICertificate* pCertificate)
	{
		std::vector<std::pair<int, int>> arrRes;
		std::unique_ptr<CPdfFile> pPdf = Load(wsFile);
		BYTE* pResult = pPdf->VerifySign(wsFile, pCertificate);
		if (!pResult)
			return arrRes;
		int nLength = ReadInt(pResult);
		for (int i = 4; i + 8 <= nLength; i += 8)
			arrRes.push_back(std::make_pair(ReadInt(pResult + i), ReadInt(pResult + i + 4)));
		RELEASEARRAYOBJECTS(pResult);
		return arrRes;
	}
};

TEST_F(CPdfSignTest, SignAndVerify)
{
	std::wstring wsFile = Path(L"source.pdf");
	WritePdf(wsFile, { c_oA4, c_oLetter });

	std::wstring wsSigned = Path(L"signed.pdf");
	std::unique_ptr<ICertificate> pCertificate(SignInto(wsFile, wsSigned));
	ASSERT_TRUE(pCertificate);

	std::vector<std::pair<int, int>> arrResults = Verify(wsSigned, pCertificate.get());
	ASSERT_EQ(1u, arrResults.size());
	EXPECT_EQ(c_nSignIntact | c_nSignVerified, arrResults[0].second);

	// Signing keeps the pages
	std::unique_ptr<CPdfFile> pPdf = Load(wsSigned);
	ExpectPages(*pPdf, { c_oA4, c_oLetter });
}

TEST_F(CPdfSignTest, VerifySignByteRange)
{
	const int nUnchanged  = PdfFile::signUnchanged;
	const int nVerified   = PdfFile::signVerified;
	const int nNotChecked = PdfFile::signNotChecked;
	const int nAppended   = PdfFile::signAppended;

	ICertificate* pSigner = NewCertificate();
	ICertificate* pOther  = NewCertificate();
	if (!pSigner || !pOther)
	{
		RELEASEOBJECT(pSigner);
		RELEASEOBJECT(pOther);
		FAIL() << "could not generate certificates";
	}

	const CTestSignedPdf oBase = MakeSignaturePdf("adbe.pkcs7.detached");
	const size_t nGapStart = oBase.nGapStart;
	const size_t nGapEnd   = oBase.nGapEnd;
	const size_t nSize     = oBase.sData.length();

	// signed as usual: the whole file except the /Contents string
	CTestSignedPdf oWhole = oBase;
	EXPECT_TRUE(SignByteRange(oWhole, pSigner, 0, nGapStart, nGapEnd, nSize - nGapEnd));
	EXPECT_EQ(VerifySignedPdf(oWhole.sData, pSigner), nUnchanged | nVerified);
	EXPECT_EQ(VerifySignedPdf(oWhole.sData, pOther), nUnchanged);

	// a signed byte changed
	std::string sChanged = oWhole.sData;
	sChanged[sChanged.find("595 842")] = '4';
	EXPECT_EQ(VerifySignedPdf(sChanged, pSigner), 0);

	// data added after signing: the signed bytes still match, the file does not
	EXPECT_EQ(VerifySignedPdf(oWhole.sData + "% added after signing\n", pSigner), nVerified | nAppended);
	EXPECT_EQ(VerifySignedPdf(oWhole.sData + "% added after signing\n", pOther), nAppended);

	// a correct signature over a range that leaves out more than /Contents
	CTestSignedPdf oNotFromStart = oBase;
	EXPECT_TRUE(SignByteRange(oNotFromStart, pSigner, 1, nGapStart - 1, nGapEnd, nSize - nGapEnd));
	EXPECT_EQ(VerifySignedPdf(oNotFromStart.sData, pSigner), 0);

	CTestSignedPdf oWideGap = oBase;
	EXPECT_TRUE(SignByteRange(oWideGap, pSigner, 0, nGapStart, nGapEnd + 1, nSize - nGapEnd - 1));
	EXPECT_EQ(VerifySignedPdf(oWideGap.sData, pSigner), 0);

	// malformed /ByteRange values are refused before any data is read
	const long long nGS = (long long)nGapStart;
	const long long nGE = (long long)nGapEnd;
	const long long nS  = (long long)nSize;
	const long long arrBad[][4] = {
		{0, nGS, nGE, nS - nGE + 1000},   // runs past the end of the file
		{0, -1, nGE, nS - nGE},           // negative length
		{-1, nGS, nGE, nS - nGE},         // negative offset
		{0, nGS, 2147483647, 2147483647}, // sum does not fit in 32 bits
		{0, nS, nGE, nS - nGE},           // first part runs into the second
		{0, nGS, nGS + 1, nS - nGS - 1}   // no room for the /Contents string
	};
	for (size_t i = 0; i < sizeof(arrBad) / sizeof(arrBad[0]); ++i)
	{
		CTestSignedPdf oBad = oWhole;
		EXPECT_TRUE(SetByteRange(oBad, arrBad[i][0], arrBad[i][1], arrBad[i][2], arrBad[i][3]));
		EXPECT_EQ(VerifySignedPdf(oBad.sData, pSigner), 0) << "malformed ByteRange " << i;
	}

	// three numbers instead of four
	CTestSignedPdf oThree = oWhole;
	oThree.sData.replace(oThree.nByteRangePos + 33, 10, 10, ' ');
	EXPECT_EQ(VerifySignedPdf(oThree.sData, pSigner), 0);

	// a signature type that signs something else than the bytes is not checked
	CTestSignedPdf oSha1 = MakeSignaturePdf("adbe.pkcs7.sha1");
	EXPECT_TRUE(SignByteRange(oSha1, pSigner, 0, oSha1.nGapStart, oSha1.nGapEnd, oSha1.sData.length() - oSha1.nGapEnd));
	EXPECT_EQ(VerifySignedPdf(oSha1.sData, pSigner), nNotChecked);

	RELEASEOBJECT(pSigner);
	RELEASEOBJECT(pOther);
}

// Covers the redaction early-return in CPdfWriter::DrawText (#224). Text that
// lands inside a redaction area returns before CRendererTextCommand takes
// ownership of the buffer, so DrawText has to free it. This case drives that
// path and checks it succeeds; it does not measure the heap.
TEST_F(CPdfFileTest, DrawTextInsideRedaction)
{
	ASSERT_NE(m_pFonts, nullptr);

	std::wstring wsTemp = Path(L"temp");
	NSDirectory::CreateDirectory(wsTemp);
	CPdfWriter writer(m_pFonts, false, nullptr, true, wsTemp);
	ASSERT_EQ(S_OK, writer.NewPage());

	// Bundled Base14 font: no dependency on system fonts.
	writer.put_FontName(L"Embedded: Helvetica");
	writer.put_FontSize(12);

	// Quad (page coords in points, y from top) big enough that the text
	// origin (10,10) always falls inside it, so SkipRedact() returns true.
	ASSERT_EQ(S_OK, writer.AddRedact({
		-10000.0, -10000.0,
		 10000.0, -10000.0,
		 10000.0,  10000.0,
		-10000.0,  10000.0
	}));

	const std::wstring wsText(256, L'A');
	for (int i = 0; i < 100; ++i)
		ASSERT_EQ(S_OK, writer.CommandDrawText(wsText, 10, 10, 100, 20));
}

// A text command can name a glyph id the font doesn't have, for example when the
// text was laid out with another font. Saving the PDF wrote a "used" mark for that
// glyph past the end of the font's glyph array, which corrupted the heap and
// crashed the conversion now and then. This case draws such a glyph and checks the
// PDF is written and readable; it does not measure the heap (run it under valgrind
// to see the out-of-bounds write without the fix).
TEST_F(CPdfFileTest, GlyphIdOutsideTheFont)
{
	const std::wstring wsFont = UTF8_TO_U(std::string(PDFFILE_TEST_TRUETYPE_FONT));
	ASSERT_TRUE(NSFile::CFileBinary::Exists(wsFont)) << PDFFILE_TEST_TRUETYPE_FONT;

	const std::wstring wsPdf = Path(L"glyphs.pdf");
	std::unique_ptr<CPdfFile> pPdf = NewPdf();
	pPdf->CreatePdf();
	pPdf->NewPage();
	pPdf->put_Width(c_oA4.dWidthMM);
	pPdf->put_Height(c_oA4.dHeightMM);
	pPdf->put_FontPath(wsFont);
	pPdf->put_FontSize(12);
	// The test font has 5 glyphs: 1 is in it, 4000 is not.
	EXPECT_EQ(S_OK, pPdf->CommandDrawTextExCHAR(L'A', 1, 10, 10, 10, 10));
	EXPECT_EQ(S_OK, pPdf->CommandDrawTextExCHAR(L'B', 4000, 20, 10, 10, 10));
	ASSERT_EQ(0, pPdf->SaveToFile(wsPdf));

	std::unique_ptr<CPdfFile> pRead = Load(wsPdf);
	EXPECT_EQ(1, pRead->GetPagesCount());
}

// Color (COLRv1) glyphs are drawn as images over invisible text: each glyph,
// size and color is rasterized once and reused, and stored losslessly
TEST_F(CPdfFileTest, ColorGlyphsAsCachedLosslessImages)
{
	const std::wstring wsFont = UTF8_TO_U(std::string(PDFFILE_TEST_COLR_FONT));
	ASSERT_TRUE(NSFile::CFileBinary::Exists(wsFont)) << PDFFILE_TEST_COLR_FONT;

	const std::wstring wsPdf = Path(L"color.pdf");
	std::unique_ptr<CPdfFile> pPdf = NewPdf();
	pPdf->CreatePdf();
	pPdf->NewPage();
	pPdf->put_Width(c_oA4.dWidthMM);
	pPdf->put_Height(c_oA4.dHeightMM);
	pPdf->put_FontPath(wsFont);
	pPdf->put_FontSize(12);
	// glyph 3 is U+E000 (solid), glyph 4 is U+E001 (gradient)
	for (int i = 0; i < 3; ++i)
		EXPECT_EQ(S_OK, pPdf->CommandDrawTextExCHAR(0xE000, 3, 10 + 10 * i, 10, 10, 10));
	EXPECT_EQ(S_OK, pPdf->CommandDrawTextExCHAR(0xE001, 4, 50, 10, 10, 10));
	// a standard 14 font after the color font must not reuse it, glyph 5 is a color glyph there
	pPdf->put_FontPath(L"");
	pPdf->put_FontName(L"Embedded: Helvetica");
	EXPECT_EQ(S_OK, pPdf->CommandDrawTextExCHAR(L'A', 5, 70, 10, 10, 10));
	ASSERT_EQ(0, pPdf->SaveToFile(wsPdf));

	BYTE* pData = nullptr;
	DWORD dwSize = 0;
	ASSERT_TRUE(NSFile::CFileBinary::ReadAllBytes(wsPdf, &pData, dwSize));
	std::string sPdf((const char*)pData, dwSize);
	RELEASEARRAYOBJECTS(pData);
	auto count = [&](const std::string& sNeedle) {
		size_t n = 0;
		for (size_t pos = sPdf.find(sNeedle); pos != std::string::npos; pos = sPdf.find(sNeedle, pos + 1))
			++n;
		return n;
	};
	EXPECT_EQ(2u, count("/SMask")) << "one image per distinct color glyph, none for the standard font";
	EXPECT_EQ(0u, count("DCTDecode")) << "no JPEG";

	std::unique_ptr<CPdfFile> pRead = Load(wsPdf);
	EXPECT_EQ(1, pRead->GetPagesCount());
}

// CDocument::CreateShading builds the shading for a gradient fill:
//  - when every stop is opaque it returns a plain axial or radial shading;
//  - otherwise it returns the colour shading plus an ExtGState whose /SMask is a
//    luminosity mask: a form XObject the size of the page that paints a second
//    shading with the same geometry, whose grey levels are the stop alphas. The
//    page becomes a transparency group;
//  - in PDF/A, which does not allow transparency, it leaves the mask out.
// CDocument is internal to the PdfFile library, so these tests reach
// CreateShading through the renderer (SetLinearGradient / SetRadialGradient and
// DrawPath) and read back what it wrote with the small reader in pdf_reader.h,
// not the library's own, so they see the objects as written.
using PdfTest::CPdfObjects;
using PdfTest::CPdfOperation;
using PdfTest::CPdfValue;
using PdfTest::ParseContent;

namespace
{
	// ISO 32000-1, 8.5.3: once a path is started (and maybe marked as a clip with
	// W), only more path construction, W or a path-painting operator may follow;
	// the path ends with the painting operator, n if nothing is to be painted.
	// Returns what breaks that rule first, empty if nothing does.
	std::string UnfinishedPath(const std::vector<CPdfOperation>& arrOperations)
	{
		static const std::vector<std::string> arrConstruct = { "m", "l", "c", "v", "y", "h", "re" };
		static const std::vector<std::string> arrClip      = { "W", "W*" };
		static const std::vector<std::string> arrPaint     = { "n", "S", "s", "f", "F", "f*", "B", "B*", "b", "b*" };
		auto isIn = [](const std::vector<std::string>& arr, const std::string& s) {
			return std::find(arr.begin(), arr.end(), s) != arr.end();
		};
		bool bInPath = false;
		for (size_t i = 0; i < arrOperations.size(); ++i)
		{
			const std::string& sOperator = arrOperations[i].sOperator;
			if (isIn(arrConstruct, sOperator) || isIn(arrClip, sOperator))
				bInPath = true;
			else if (isIn(arrPaint, sOperator))
				bInPath = false;
			else if (bInPath)
				return "'" + sOperator + "' (operation " + std::to_string(i) + ") inside an unfinished path";
		}
		return bInPath ? "the content ends inside an unfinished path" : "";
	}

	LONG Rgba(BYTE r, BYTE g, BYTE b, BYTE a)
	{
		return (LONG)(((unsigned)a << 24) | ((unsigned)b << 16) | ((unsigned)g << 8) | r);
	}

	double MMToPt(double dMM) { return dMM * 72.0 / 25.4; }
}

class CPdfShadingTest : public CPdfFileTest
{
protected:
	struct CGradient
	{
		bool bAxial;
		std::vector<LONG> arrColors; // 0xAABBGGRR
		std::vector<double> arrPositions;
	};

	// Gradient i fills the box [c_dBoxX, BoxY(i)] of c_dBoxW x c_dBoxH mm, on A4.
	// An axial gradient runs left to right, a radial one from the box centre.
	static constexpr double c_dBoxX = 20;
	static constexpr double c_dBoxW = 100;
	static constexpr double c_dBoxH = 50;
	static double BoxY(size_t i) { return 20 + 70 * i; }

	// The shading geometry CreateShading gets for gradient i, in points
	static std::vector<double> Coords(const CGradient& oGradient, size_t i)
	{
		const double dPageH = c_oA4.dHeightMM;
		if (oGradient.bAxial)
			return { MMToPt(c_dBoxX), MMToPt(dPageH - BoxY(i)), MMToPt(c_dBoxX + c_dBoxW), MMToPt(dPageH - BoxY(i)) };
		const double dX = MMToPt(c_dBoxX + c_dBoxW / 2), dY = MMToPt(dPageH - BoxY(i) - c_dBoxH / 2);
		return { dX, dY, 0, dX, dY, MMToPt(c_dBoxH / 2) };
	}
	// The colour of each stop, 0..1
	static std::vector<std::vector<double>> StopColors(const CGradient& oGradient)
	{
		std::vector<std::vector<double>> arrRes;
		for (LONG lColor : oGradient.arrColors)
			arrRes.push_back({ (lColor & 0xFF) / 255.0, ((lColor >> 8) & 0xFF) / 255.0, ((lColor >> 16) & 0xFF) / 255.0 });
		return arrRes;
	}
	// The alpha of each stop as the grey of a luminosity mask, 0..1
	static std::vector<std::vector<double>> StopAlphas(const CGradient& oGradient)
	{
		std::vector<std::vector<double>> arrRes;
		for (LONG lColor : oGradient.arrColors)
		{
			const double dAlpha = ((lColor >> 24) & 0xFF) / 255.0;
			arrRes.push_back({ dAlpha, dAlpha, dAlpha });
		}
		return arrRes;
	}

	std::string WriteGradients(const std::vector<CGradient>& arrGradients, bool bPdfA = false)
	{
		const std::wstring wsPdf = Path(L"gradients.pdf");
		std::unique_ptr<CPdfFile> pPdf = NewPdf();
		pPdf->CreatePdf(bPdfA);
		pPdf->NewPage();
		pPdf->put_Width(c_oA4.dWidthMM);
		pPdf->put_Height(c_oA4.dHeightMM);
		for (size_t i = 0; i < arrGradients.size(); ++i)
		{
			const CGradient& oGradient = arrGradients[i];
			const double dY = BoxY(i);
			std::vector<LONG> arrColors = oGradient.arrColors;
			std::vector<double> arrPositions = oGradient.arrPositions;
			pPdf->put_BrushGradientColors(arrColors.data(), arrPositions.data(), (LONG)arrColors.size());
			if (oGradient.bAxial)
				pPdf->SetLinearGradient(c_dBoxX, dY, c_dBoxX + c_dBoxW, dY);
			else
				pPdf->SetRadialGradient(c_dBoxX + c_dBoxW / 2, dY + c_dBoxH / 2, 0, c_dBoxX + c_dBoxW / 2, dY + c_dBoxH / 2, c_dBoxH / 2);
			pPdf->PathCommandStart();
			pPdf->PathCommandMoveTo(c_dBoxX, dY);
			pPdf->PathCommandLineTo(c_dBoxX + c_dBoxW, dY);
			pPdf->PathCommandLineTo(c_dBoxX + c_dBoxW, dY + c_dBoxH);
			pPdf->PathCommandLineTo(c_dBoxX, dY + c_dBoxH);
			pPdf->PathCommandClose();
			pPdf->DrawPath(c_nWindingFillMode);
			pPdf->PathCommandEnd();
		}
		EXPECT_EQ(0, pPdf->SaveToFile(wsPdf));
		const std::vector<BYTE> arrData = ReadAll(wsPdf);
		return std::string(arrData.begin(), arrData.end());
	}

	// Each "sh" in a content stream, with the ExtGState in force when it runs
	struct CPainted
	{
		const CPdfValue* pShading;
		const CPdfValue* pExtGState; // nullptr when none was set
	};
	static std::vector<CPainted> PaintedShadings(const CPdfObjects& oPdf, const std::vector<CPdfOperation>& arrOperations, const CPdfValue& oResources)
	{
		const CPdfValue& oShadings = oPdf.Resolve(oResources["/Shading"]);
		const CPdfValue& oExtGStates = oPdf.Resolve(oResources["/ExtGState"]);
		std::vector<CPainted> arrRes;
		std::vector<const CPdfValue*> arrStack = { nullptr };
		for (const CPdfOperation& oOperation : arrOperations)
		{
			if ("q" == oOperation.sOperator)
				arrStack.push_back(arrStack.back());
			else if ("Q" == oOperation.sOperator && arrStack.size() > 1)
				arrStack.pop_back();
			else if ("gs" == oOperation.sOperator && !oOperation.arrOperands.empty())
				arrStack.back() = &oPdf.Resolve(oExtGStates[oOperation.arrOperands.back()]);
			else if ("sh" == oOperation.sOperator && !oOperation.arrOperands.empty())
				arrRes.push_back({ &oPdf.Resolve(oShadings[oOperation.arrOperands.back()]), arrStack.back() });
		}
		return arrRes;
	}

	// The value of each stop in a shading function: a type 2 function for two
	// stops, a type 3 stitching of type 2 functions for more
	static std::vector<std::vector<double>> StopValues(const CPdfObjects& oPdf, const CPdfValue& oShading)
	{
		const CPdfValue& oFunction = oPdf.Resolve(oShading["/Function"]);
		if (2 == (int)oFunction["/FunctionType"].dNumber)
			return { oFunction["/C0"].Numbers(), oFunction["/C1"].Numbers() };
		std::vector<std::vector<double>> arrRes;
		const std::vector<CPdfValue>& arrParts = oFunction["/Functions"].arrItems;
		for (const CPdfValue& oPart : arrParts)
			arrRes.push_back(oPdf.Resolve(oPart)["/C0"].Numbers());
		if (!arrParts.empty())
			arrRes.push_back(oPdf.Resolve(arrParts.back())["/C1"].Numbers());
		return arrRes;
	}

	static void ExpectNear(const std::vector<double>& arrExpected, const std::vector<double>& arrActual, const std::string& sWhat)
	{
		ASSERT_EQ(arrExpected.size(), arrActual.size()) << sWhat;
		for (size_t i = 0; i < arrExpected.size(); ++i)
			EXPECT_NEAR(arrExpected[i], arrActual[i], 1e-3) << sWhat << " [" << i << "]";
	}
	static void ExpectNear(const std::vector<std::vector<double>>& arrExpected, const std::vector<std::vector<double>>& arrActual, const std::string& sWhat)
	{
		ASSERT_EQ(arrExpected.size(), arrActual.size()) << sWhat;
		for (size_t i = 0; i < arrExpected.size(); ++i)
			ExpectNear(arrExpected[i], arrActual[i], sWhat + ", stop " + std::to_string(i));
	}

	// Geometry and stop colours of a shading drawn for a gradient
	static void ExpectShading(const CPdfObjects& oPdf, const CPdfValue& oShading, const CGradient& oGradient, size_t i,
							  const std::vector<std::vector<double>>& arrStops, const std::string& sWhat)
	{
		EXPECT_EQ(oGradient.bAxial ? 2 : 3, (int)oShading["/ShadingType"].dNumber) << sWhat;
		ExpectNear(Coords(oGradient, i), oShading["/Coords"].Numbers(), sWhat + ", coords");
		ExpectNear(arrStops, StopValues(oPdf, oShading), sWhat);
	}
};

// Opaque stops: the shading alone, no soft mask and no transparency group
TEST_F(CPdfShadingTest, OpaqueGradientIsAPlainShading)
{
	const std::vector<CGradient> arrGradients = {
		{ true,  { Rgba(220, 30, 30, 255), Rgba(30, 60, 220, 255) }, { 0.0, 1.0 } },
		{ false, { Rgba(250, 140, 0, 255), Rgba(140, 40, 180, 255), Rgba(20, 160, 60, 255) }, { 0.0, 0.5, 1.0 } },
	};
	const CPdfObjects oPdf(WriteGradients(arrGradients));
	const std::vector<CPdfOperation> arrPage = ParseContent(oPdf.PageContent());
	const std::vector<CPainted> arrPainted = PaintedShadings(oPdf, arrPage, oPdf.Resolve(oPdf.Page()["/Resources"]));

	ASSERT_EQ(arrGradients.size(), arrPainted.size());
	for (size_t i = 0; i < arrPainted.size(); ++i)
	{
		const std::string sWhat = "gradient " + std::to_string(i);
		ExpectShading(oPdf, *arrPainted[i].pShading, arrGradients[i], i, StopColors(arrGradients[i]), sWhat);
		EXPECT_TRUE(!arrPainted[i].pExtGState || CPdfValue::Null == (*arrPainted[i].pExtGState)["/SMask"].eType) << sWhat << " has a soft mask";
	}
	EXPECT_EQ(0u, oPdf.Count("/Type", "/Mask"));
	EXPECT_EQ(0u, oPdf.Count("/Subtype", "/Form"));
	EXPECT_EQ(CPdfValue::Null, oPdf.Page()["/Group"].eType) << "the page needs no transparency group";
	EXPECT_EQ("", UnfinishedPath(arrPage));
}

// See-through stops: the colour shading, painted under a luminosity soft mask
// whose form paints the stop alphas with the same geometry, on a page that is a
// transparency group. The paths in the page and in the masks are all finished:
// MuPDF carries an unfinished one into the next path on the page (#147).
TEST_F(CPdfShadingTest, SeeThroughGradientGetsALuminositySoftMask)
{
	const std::vector<CGradient> arrGradients = {
		{ true,  { Rgba(220, 30, 30, 255), Rgba(220, 30, 30, 64) }, { 0.0, 1.0 } },
		{ false, { Rgba(30, 60, 220, 255), Rgba(30, 160, 220, 128), Rgba(30, 60, 220, 32) }, { 0.0, 0.5, 1.0 } },
	};
	const CPdfObjects oPdf(WriteGradients(arrGradients));
	const std::vector<CPdfOperation> arrPage = ParseContent(oPdf.PageContent());
	const std::vector<CPainted> arrPainted = PaintedShadings(oPdf, arrPage, oPdf.Resolve(oPdf.Page()["/Resources"]));

	ASSERT_EQ(arrGradients.size(), arrPainted.size());
	for (size_t i = 0; i < arrPainted.size(); ++i)
	{
		const std::string sWhat = "gradient " + std::to_string(i);
		ExpectShading(oPdf, *arrPainted[i].pShading, arrGradients[i], i, StopColors(arrGradients[i]), sWhat);

		ASSERT_NE(nullptr, arrPainted[i].pExtGState) << sWhat << " is painted without an ExtGState";
		const CPdfValue& oMask = oPdf.Resolve((*arrPainted[i].pExtGState)["/SMask"]);
		ASSERT_EQ(CPdfValue::Dict, oMask.eType) << sWhat << " has no soft mask";
		EXPECT_EQ("/Luminosity", oMask["/S"].sText) << sWhat;

		const CPdfValue& oForm = oPdf.Resolve(oMask["/G"]);
		EXPECT_EQ("/Form", oForm["/Subtype"].sText) << sWhat;
		ExpectNear({ 0, 0, MMToPt(c_oA4.dWidthMM), MMToPt(c_oA4.dHeightMM) }, oForm["/BBox"].Numbers(), sWhat + ", mask bbox");

		const std::vector<CPdfOperation> arrForm = ParseContent(oPdf.Stream(oMask["/G"]));
		const std::vector<CPainted> arrAlpha = PaintedShadings(oPdf, arrForm, oPdf.Resolve(oForm["/Resources"]));
		ASSERT_EQ(1u, arrAlpha.size()) << sWhat << ": the mask paints one shading";
		ASSERT_EQ(CPdfValue::Dict, arrAlpha[0].pShading->eType) << sWhat << ": the mask's shading is missing";
		ExpectShading(oPdf, *arrAlpha[0].pShading, arrGradients[i], i, StopAlphas(arrGradients[i]), sWhat + ", mask");
		EXPECT_EQ("", UnfinishedPath(arrForm)) << sWhat << ", mask content";
	}
	EXPECT_EQ("/Transparency", oPdf.Page()["/Group"]["/S"].sText) << "the page is a transparency group";
	EXPECT_EQ("", UnfinishedPath(arrPage)) << "page content";
}

// PDF/A does not allow transparency: the colour shading only, without a soft
// mask or a transparency group
TEST_F(CPdfShadingTest, SeeThroughGradientInPdfAHasNoSoftMask)
{
	const std::vector<CGradient> arrGradients = {
		{ true, { Rgba(220, 30, 30, 255), Rgba(220, 30, 30, 64) }, { 0.0, 1.0 } },
	};
	const CPdfObjects oPdf(WriteGradients(arrGradients, true));
	const std::vector<CPdfOperation> arrPage = ParseContent(oPdf.PageContent());
	const std::vector<CPainted> arrPainted = PaintedShadings(oPdf, arrPage, oPdf.Resolve(oPdf.Page()["/Resources"]));

	ASSERT_EQ(1u, arrPainted.size());
	ExpectShading(oPdf, *arrPainted[0].pShading, arrGradients[0], 0, StopColors(arrGradients[0]), "gradient");
	EXPECT_TRUE(!arrPainted[0].pExtGState || CPdfValue::Null == (*arrPainted[0].pExtGState)["/SMask"].eType) << "PDF/A with a soft mask";
	EXPECT_EQ(CPdfValue::Null, oPdf.Page()["/Group"].eType) << "PDF/A with a transparency group";
	EXPECT_EQ("", UnfinishedPath(arrPage));
}

// Rendered, a gradient with see-through stops stays inside the path it fills:
// the page around the boxes stays white, and each box starts with its opaque
// stop colour
TEST_F(CPdfShadingTest, SeeThroughGradientStaysInsideItsPath)
{
	const std::vector<CGradient> arrGradients = {
		{ true, { Rgba(220, 30, 30, 255), Rgba(220, 30, 30, 64) }, { 0.0, 1.0 } },
		{ true, { Rgba(30, 60, 220, 255), Rgba(30, 60, 220, 64) }, { 0.0, 1.0 } },
	};
	WriteGradients(arrGradients);
	std::unique_ptr<CPdfFile> pRead = Load(Path(L"gradients.pdf"));
	ASSERT_EQ(1, pRead->GetPagesCount());

	// One pixel per mm
	const int nW = (int)c_oA4.dWidthMM, nH = (int)c_oA4.dHeightMM;
	BYTE* pPixels = pRead->ConvertToPixels(0, nW, nH, true);
	ASSERT_NE(nullptr, pPixels);
	auto pixel = [&](double dX, double dY) {
		const BYTE* p = pPixels + ((int)dY * nW + (int)dX) * 4;
		return std::vector<int>{ p[0], p[1], p[2] };
	};
	auto expectColor = [&](const std::vector<int>& arrExpected, double dX, double dY, int nTolerance, const std::string& sWhat) {
		const std::vector<int> arrPixel = pixel(dX, dY);
		for (int c = 0; c < 3; ++c)
			EXPECT_NEAR(arrExpected[c], arrPixel[c], nTolerance) << sWhat << " at (" << dX << ", " << dY << ") mm, channel " << c;
	};

	const std::vector<int> arrWhite = { 255, 255, 255 };
	for (size_t i = 0; i < arrGradients.size(); ++i)
	{
		const std::string sWhat = "gradient " + std::to_string(i);
		const double dTop = BoxY(i), dMiddle = dTop + c_dBoxH / 2;
		const std::vector<std::vector<double>> arrStops = StopColors(arrGradients[i]);
		expectColor({ (int)(arrStops[0][0] * 255), (int)(arrStops[0][1] * 255), (int)(arrStops[0][2] * 255) }, c_dBoxX + 2, dMiddle, 40, sWhat + " start");
		expectColor(arrWhite, c_dBoxX / 2, dMiddle, 2, sWhat + ", left of the box");
		expectColor(arrWhite, (c_dBoxX + c_dBoxW + nW) / 2, dMiddle, 2, sWhat + ", right of the box");
		expectColor(arrWhite, c_dBoxX + c_dBoxW / 2, dTop + c_dBoxH + 10, 2, sWhat + ", below the box");
	}
	expectColor(arrWhite, nW / 2.0, nH - 10, 2, "page bottom");
	delete[] pPixels;
}

namespace
{
	// Counts the occurrences of sToken in the file
	int CountInFile(const std::wstring& wsPath, const std::string& sToken)
	{
		BYTE* pData = nullptr;
		DWORD dwSize = 0;
		if (!NSFile::CFileBinary::ReadAllBytes(wsPath, &pData, dwSize))
			return -1;
		std::string sData((const char*)pData, dwSize);
		RELEASEARRAYOBJECTS(pData);
		int nCount = 0;
		for (size_t nPos = sData.find(sToken); std::string::npos != nPos; nPos = sData.find(sToken, nPos + 1))
			++nCount;
		return nCount;
	}
}

// A sheet with a pattern fill in every cell: the editor draws each cell with the same tiled
// texture, passed as the same data: URL every time. One image and one pattern per tile offset
// must be enough; one of each per cell ran x2t out of memory on large sheets.
TEST_F(CPdfFileTest, RepeatedTextureFillsShareImageAndPatterns)
{
	// An 8x8 px grey and white checker PNG: a 6x6 pt tile
	const std::wstring wsUrl = L"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAgAAAAICAIAAABLbSncAAAAGUlEQVR42mNwcHD4//8/JsmAVRRIMgxKHQC9+nehnMfQiwAAAABJRU5ErkJggg==";
	const double dPtToMM = 25.4 / 72;
	const int nCols = 10, nRows = 20;

	std::wstring wsPdf = Path(L"cells.pdf");
	{
		std::unique_ptr<CPdfFile> pPdf = NewPdf();
		pPdf->CreatePdf();
		IMetafileToRenderter oCorrector(pPdf.get());
		oCorrector.SetTempDirectory(Path(L"temp"));

		pPdf->NewPage();
		pPdf->put_Width(210);
		pPdf->put_Height(297);
		for (int nRow = 0; nRow < nRows; ++nRow)
		{
			for (int nCol = 0; nCol < nCols; ++nCol)
			{
				// Cells of 48 x 15 pt, the default column width and a common row height: every
				// column starts on a whole tile, the rows alternate between two tile offsets
				double dX = 10 + nCol * 48 * dPtToMM;
				double dY = 10 + nRow * 15 * dPtToMM;
				double dW = 48 * dPtToMM, dH = 15 * dPtToMM;

				pPdf->put_BrushType(c_BrushTypeTexture);
				pPdf->put_BrushTexturePath(oCorrector.GetImagePath(wsUrl));
				pPdf->put_BrushTextureMode(c_BrushTextureModeTile);
				pPdf->put_BrushTextureAlpha(255);
				pPdf->PathCommandStart();
				pPdf->PathCommandMoveTo(dX, dY);
				pPdf->PathCommandLineTo(dX + dW, dY);
				pPdf->PathCommandLineTo(dX + dW, dY + dH);
				pPdf->PathCommandLineTo(dX, dY + dH);
				pPdf->PathCommandClose();
				pPdf->DrawPath(c_nWindingFillMode);
				pPdf->PathCommandEnd();
			}
		}
		ASSERT_EQ(0, pPdf->SaveToFile(wsPdf));
	}

	// The same URL gives the same image file
	{
		IMetafileToRenderter oCorrector(nullptr);
		oCorrector.SetTempDirectory(Path(L"temp"));
		std::wstring wsFirst = oCorrector.GetImagePath(wsUrl);
		EXPECT_FALSE(wsFirst.empty());
		EXPECT_EQ(wsFirst, oCorrector.GetImagePath(wsUrl));
	}

	EXPECT_EQ(1, CountInFile(wsPdf, "/Subtype /Image"));
	EXPECT_EQ(2, CountInFile(wsPdf, "/PatternType 1"));

	std::unique_ptr<CPdfFile> pRead = Load(wsPdf);
	EXPECT_EQ(1, pRead->GetPagesCount());
}

// Hatch fills with the same hatch and colours share one pattern
TEST_F(CPdfFileTest, RepeatedHatchFillsSharePattern)
{
	std::wstring wsPdf = Path(L"hatch.pdf");
	{
		std::unique_ptr<CPdfFile> pPdf = NewPdf();
		pPdf->CreatePdf();
		pPdf->NewPage();
		pPdf->put_Width(210);
		pPdf->put_Height(297);
		for (int nCell = 0; nCell < 50; ++nCell)
		{
			// Two hatches, alternating
			pPdf->put_BrushType(c_BrushTypeHatch1);
			pPdf->put_BrushTexturePath(nCell % 2 ? L"cross" : L"dkDnDiag");
			pPdf->put_BrushColor1(c_lBlack);
			pPdf->put_BrushColor2(c_lRed);
			pPdf->put_BrushAlpha1(255);
			pPdf->put_BrushAlpha2(255);
			double dX = 10 + (nCell % 10) * 15, dY = 10 + (nCell / 10) * 15;
			pPdf->PathCommandStart();
			pPdf->PathCommandMoveTo(dX, dY);
			pPdf->PathCommandLineTo(dX + 10, dY);
			pPdf->PathCommandLineTo(dX + 10, dY + 10);
			pPdf->PathCommandLineTo(dX, dY + 10);
			pPdf->PathCommandClose();
			pPdf->DrawPath(c_nWindingFillMode);
			pPdf->PathCommandEnd();
		}
		ASSERT_EQ(0, pPdf->SaveToFile(wsPdf));
	}

	EXPECT_EQ(2, CountInFile(wsPdf, "/PatternType 1"));
	EXPECT_EQ(2, CountInFile(wsPdf, "/Subtype /Image"));
}

// A PDF with the objects 1 to n, 1 is the catalog
static std::string MakePdf(const std::vector<std::string>& arrObjects)
{
	std::string s = "%PDF-1.7\n";
	std::string sXref = "xref\n0 " + std::to_string(arrObjects.size() + 1) + "\n0000000000 65535 f \n";
	for (size_t i = 0; i < arrObjects.size(); ++i)
	{
		char sEntry[32];
		snprintf(sEntry, sizeof(sEntry), "%010u 00000 n \n", (unsigned int)s.length());
		sXref += sEntry;
		s += std::to_string(i + 1) + " 0 obj\n" + arrObjects[i] + "\nendobj\n";
	}
	const size_t nXref = s.length();
	return s + sXref + "trailer\n<< /Size " + std::to_string(arrObjects.size() + 1) + " /Root 1 0 R >>\nstartxref\n" +
		   std::to_string(nXref) + "\n%%EOF\n";
}

// Three files: one in the name tree and also in an annotation, one with a name
// outside of ASCII and a filter, and an empty one without a size
static std::string MakeAttachmentsPdf()
{
	const std::string sText("a\0b\r\n", 5);
	return MakePdf({
		"<< /Type /Catalog /Pages 2 0 R /Names << /EmbeddedFiles << /Names [(a) 4 0 R (b) 6 0 R (c) 8 0 R] >> >> >>",
		"<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
		"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Annots [<< /Type /Annot /Subtype /FileAttachment /Rect [10 10 30 30] /FS 4 0 R >>] >>",
		"<< /Type /Filespec /F (plain.txt) /EF << /F 5 0 R >> >>",
		"<< /Type /EmbeddedFile /Length 5 /Params << /Size 5 >> >>\nstream\n" + sText + "\nendstream",
		"<< /Type /Filespec /F (x.pdf) /UF <FEFF00DC0062002E007000640066> /EF << /F 7 0 R >> >>",
		"<< /Type /EmbeddedFile /Length 7 /Filter /ASCIIHexDecode /Params << /Size 3 >> >>\nstream\n414243>\nendstream",
		"<< /Type /Filespec /F (empty.txt) /EF << /F 9 0 R >> >>",
		"<< /Type /EmbeddedFile /Length 0 >>\nstream\n\nendstream" });
}

struct CTestAttachment
{
	int nIndex;
	int nSize;
	std::string sName;
	std::string sDescription;
	bool bEditable;
	bool bRead;
	std::string sData;
};

static std::vector<CTestAttachment> ReadAttachments(CPdfFile& oPdf)
{
	std::vector<CTestAttachment> arrRes;
	BYTE* pList = oPdf.GetAttachments();
	if (!pList)
		return arrRes;
	for (int nPos = 4, nLength = ReadInt(pList); nPos < nLength;)
	{
		CTestAttachment oFile;
		oFile.nIndex = ReadInt(pList + nPos);
		oFile.nSize  = ReadInt(pList + nPos + 4);
		const int nName = ReadInt(pList + nPos + 8);
		oFile.sName.assign((const char*)pList + nPos + 12, nName);
		nPos += 12 + nName;
		const int nDescription = ReadInt(pList + nPos);
		oFile.sDescription.assign((const char*)pList + nPos + 4, nDescription);
		oFile.bEditable = ReadInt(pList + nPos + 4 + nDescription) == 1;
		nPos += 8 + nDescription;

		BYTE* pData = oPdf.GetAttachment(oFile.nIndex);
		oFile.bRead = pData != nullptr;
		if (pData)
			oFile.sData.assign((const char*)pData + 4, ReadInt(pData) - 4);
		free(pData);
		arrRes.push_back(oFile);
	}
	free(pList);
	return arrRes;
}

static void ExpectTestAttachments(CPdfFile& oPdf)
{
	std::vector<CTestAttachment> arrFiles = ReadAttachments(oPdf);
	ASSERT_EQ(3u, arrFiles.size());

	EXPECT_EQ("plain.txt", arrFiles[0].sName);
	EXPECT_EQ(5, arrFiles[0].nSize);
	EXPECT_EQ(std::string("a\0b\r\n", 5), arrFiles[0].sData);

	EXPECT_EQ("\xC3\x9C" "b.pdf", arrFiles[1].sName);
	EXPECT_EQ(3, arrFiles[1].nSize);
	EXPECT_EQ("ABC", arrFiles[1].sData);

	EXPECT_EQ("empty.txt", arrFiles[2].sName);
	EXPECT_EQ(-1, arrFiles[2].nSize);
	EXPECT_TRUE(arrFiles[2].bRead);
	EXPECT_EQ("", arrFiles[2].sData);
}

TEST_F(CPdfFileTest, Attachments)
{
	std::string sPdf = MakeAttachmentsPdf();
	std::unique_ptr<CPdfFile> pPdf = NewPdf();
	ASSERT_TRUE(pPdf->LoadFromMemory((BYTE*)sPdf.data(), (DWORD)sPdf.length()));
	ExpectTestAttachments(*pPdf);

	EXPECT_EQ(nullptr, pPdf->GetAttachment(-1));
	EXPECT_EQ(nullptr, pPdf->GetAttachment(100));
}

TEST_F(CPdfFileTest, NoAttachments)
{
	std::wstring wsFile = Path(L"none.pdf");
	WritePdf(wsFile, { c_oA4 });
	std::unique_ptr<CPdfFile> pPdf = Load(wsFile);
	EXPECT_TRUE(ReadAttachments(*pPdf).empty());
	EXPECT_EQ(nullptr, pPdf->GetAttachment(0));
}

// Editing a document must not lose the files embedded in it
TEST_F(CPdfFileTest, AttachmentsStayAfterEdit)
{
	std::string sPdf = MakeAttachmentsPdf();
	std::wstring wsFile = Path(L"source.pdf");
	NSFile::CFileBinary oFile;
	ASSERT_TRUE(oFile.CreateFileW(wsFile));
	oFile.WriteFile((BYTE*)sPdf.data(), (DWORD)sPdf.length());
	oFile.CloseFile();

	std::wstring wsEdited = Path(L"edited.pdf");
	{
		std::unique_ptr<CPdfFile> pPdf = Load(wsFile);
		ASSERT_TRUE(pPdf->EditPdf(wsEdited));
		ASSERT_TRUE(pPdf->AddPage(1));
		AddPage(*pPdf, c_oLetter);
		pPdf->Close();
	}

	std::unique_ptr<CPdfFile> pPdf = Load(wsEdited);
	EXPECT_GT(pPdf->GetPagesCount(), 1);
	ExpectTestAttachments(*pPdf);
}

// The command the way the editor writes it
class CAttachmentsWriter
{
public:
	void Delete(int nIndex)
	{
		Start(0, nIndex, 0);
	}
	void Describe(int nIndex, const std::u16string& sDescription)
	{
		Start(1, nIndex, 2);
		AddString(sDescription);
	}
	void Replace(int nIndex, const std::string& sData)
	{
		Start(1, nIndex, 4);
		AddData(sData);
	}
	void Add(const std::u16string& sName, const std::u16string& sDescription, const std::string& sData)
	{
		Start(2, -1, 7);
		AddString(sName);
		AddString(sDescription);
		AddData(sData);
	}
	bool Apply(CPdfFile& oPdf)
	{
		std::string sAll;
		AddInt(sAll, m_nCount);
		sAll += m_sData;
		NSOnlineOfficeBinToPdf::CBufferReader oReader((unsigned char*)&sAll[0], (int)sAll.length());
		CAttachments oCommand;
		return oCommand.Read(&oReader, nullptr, (int)sAll.length() + 4) && oPdf.AdvancedCommand(&oCommand) == S_OK;
	}

private:
	int m_nCount = 0;
	std::string m_sData;

	static void AddInt(std::string& sOut, int nValue)
	{
		sOut.append((const char*)&nValue, 4);
	}
	void Start(int nAction, int nIndex, int nFlags)
	{
		++m_nCount;
		AddInt(m_sData, nAction);
		AddInt(m_sData, nIndex);
		AddInt(m_sData, nFlags);
	}
	void AddString(const std::u16string& sValue)
	{
		const unsigned short nLength = (unsigned short)sValue.length();
		m_sData.append((const char*)&nLength, 2);
		m_sData.append((const char*)sValue.data(), sValue.length() * 2);
	}
	void AddData(const std::string& sValue)
	{
		AddInt(m_sData, (int)sValue.length());
		m_sData += sValue;
	}
};

class CPdfAttachmentsTest : public CPdfFileTest
{
public:
	std::wstring Write(const std::wstring& wsName, const std::string& sPdf)
	{
		std::wstring wsFile = Path(wsName);
		NSFile::CFileBinary oFile;
		EXPECT_TRUE(oFile.CreateFileW(wsFile));
		oFile.WriteFile((BYTE*)sPdf.data(), (DWORD)sPdf.length());
		oFile.CloseFile();
		return wsFile;
	}
	std::vector<CTestAttachment> Edit(const std::wstring& wsFile, const std::wstring& wsEdited, CAttachmentsWriter& oChanges)
	{
		{
			std::unique_ptr<CPdfFile> pPdf = Load(wsFile);
			EXPECT_TRUE(pPdf->EditPdf(Path(wsEdited)));
			EXPECT_TRUE(oChanges.Apply(*pPdf));
			pPdf->Close();
		}
		std::unique_ptr<CPdfFile> pPdf = Load(Path(wsEdited));
		EXPECT_EQ(1, pPdf->GetPagesCount());
		return ReadAttachments(*pPdf);
	}
	static std::string ReadAll(const std::wstring& wsFile)
	{
		BYTE* pData = nullptr;
		DWORD nSize = 0;
		std::string sRes;
		if (NSFile::CFileBinary::ReadAllBytes(wsFile, &pData, nSize))
			sRes.assign((const char*)pData, nSize);
		RELEASEARRAYOBJECTS(pData);
		return sRes;
	}
};

static const CTestAttachment* FindAttachment(const std::vector<CTestAttachment>& arrFiles, const std::string& sName)
{
	for (const CTestAttachment& oFile : arrFiles)
	{
		if (oFile.sName == sName)
			return &oFile;
	}
	return nullptr;
}

TEST_F(CPdfAttachmentsTest, EditableOnlyWithoutAnnotation)
{
	std::unique_ptr<CPdfFile> pPdf = Load(Write(L"source.pdf", MakeAttachmentsPdf()));
	std::vector<CTestAttachment> arrFiles = ReadAttachments(*pPdf);
	ASSERT_EQ(3u, arrFiles.size());
	EXPECT_FALSE(arrFiles[0].bEditable);
	EXPECT_TRUE(arrFiles[1].bEditable);
	EXPECT_TRUE(arrFiles[2].bEditable);
}

TEST_F(CPdfAttachmentsTest, AddToPdfWithoutAttachments)
{
	WritePdf(Path(L"none.pdf"), { c_oA4 });
	const std::string sData("%PDF-1.4\n\0\xFF binary", 19);
	CAttachmentsWriter oChanges;
	oChanges.Add(u"\u00DCbersetzung.pdf", u"Gr\u00FC\u00DFe \U0001F600", sData);
	oChanges.Add(u"leer.txt", u"", "");
	std::vector<CTestAttachment> arrFiles = Edit(Path(L"none.pdf"), L"added.pdf", oChanges);
	ASSERT_EQ(2u, arrFiles.size());

	const CTestAttachment* pFile = FindAttachment(arrFiles, "\xC3\x9C" "bersetzung.pdf");
	ASSERT_NE(nullptr, pFile);
	EXPECT_EQ("Gr\xC3\xBC\xC3\x9F" "e \xF0\x9F\x98\x80", pFile->sDescription);
	EXPECT_EQ((int)sData.length(), pFile->nSize);
	EXPECT_EQ(sData, pFile->sData);
	EXPECT_TRUE(pFile->bEditable);

	pFile = FindAttachment(arrFiles, "leer.txt");
	ASSERT_NE(nullptr, pFile);
	EXPECT_TRUE(pFile->bRead);
	EXPECT_EQ("", pFile->sData);
	EXPECT_NE(std::string::npos, ReadAll(Path(L"added.pdf")).find("/application#2Fpdf"));
}

TEST_F(CPdfAttachmentsTest, SameNameTwice)
{
	WritePdf(Path(L"none.pdf"), { c_oA4 });
	CAttachmentsWriter oChanges;
	oChanges.Add(u"a.txt", u"", "1");
	oChanges.Add(u"a.txt", u"", "2");
	std::vector<CTestAttachment> arrFiles = Edit(Path(L"none.pdf"), L"added.pdf", oChanges);
	ASSERT_EQ(2u, arrFiles.size());
	EXPECT_EQ("a.txt", arrFiles[0].sName);
	EXPECT_EQ("a.txt", arrFiles[1].sName);
	EXPECT_EQ("12", arrFiles[0].sData + arrFiles[1].sData);
}

TEST_F(CPdfAttachmentsTest, DeleteDescribeReplace)
{
	const std::wstring wsFile = Write(L"source.pdf", MakeAttachmentsPdf());
	CAttachmentsWriter oChanges;
	// the file of the annotation stays
	oChanges.Delete(0);
	oChanges.Describe(1, u"Beschreibung \u00E4");
	oChanges.Replace(1, "new content");
	oChanges.Delete(2);
	oChanges.Delete(100);
	std::vector<CTestAttachment> arrFiles = Edit(wsFile, L"edited.pdf", oChanges);
	ASSERT_EQ(2u, arrFiles.size());

	const CTestAttachment* pFile = FindAttachment(arrFiles, "plain.txt");
	ASSERT_NE(nullptr, pFile);
	EXPECT_EQ(std::string("a\0b\r\n", 5), pFile->sData);

	pFile = FindAttachment(arrFiles, "\xC3\x9C" "b.pdf");
	ASSERT_NE(nullptr, pFile);
	EXPECT_EQ("Beschreibung \xC3\xA4", pFile->sDescription);
	EXPECT_EQ("new content", pFile->sData);
	EXPECT_EQ(nullptr, FindAttachment(arrFiles, "empty.txt"));

	// an incremental update, the document before it is unchanged
	EXPECT_EQ(0u, ReadAll(Path(L"edited.pdf")).find(ReadAll(wsFile)));

	// remove the description again
	CAttachmentsWriter oNoDescription;
	oNoDescription.Describe(pFile->nIndex, u"");
	arrFiles = Edit(Path(L"edited.pdf"), L"edited2.pdf", oNoDescription);
	pFile = FindAttachment(arrFiles, "\xC3\x9C" "b.pdf");
	ASSERT_NE(nullptr, pFile);
	EXPECT_EQ("", pFile->sDescription);
	EXPECT_EQ("new content", pFile->sData);
}

// Tree with several levels, other name trees, the list of PDF/A-3 and a file specification that is no object of its own
TEST_F(CPdfAttachmentsTest, KeepOtherNames)
{
	const std::wstring wsFile = Write(L"source.pdf", MakePdf({
		"<< /Type /Catalog /Pages 2 0 R /Names 10 0 R /AF [4 0 R 6 0 R] >>",
		"<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
		"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] >>",
		"<< /Type /Filespec /F (one.txt) /Desc (first) /AFRelationship /Data /EF << /F 5 0 R >> >>",
		"<< /Type /EmbeddedFile /Length 3 >>\nstream\none\nendstream",
		"<< /Type /Filespec /F (two.txt) /EF << /F 7 0 R >> >>",
		"<< /Type /EmbeddedFile /Length 3 >>\nstream\ntwo\nendstream",
		"<< /Limits [(a) (b)] /Names [(a) 4 0 R (b) 6 0 R] >>",
		"<< /Type /EmbeddedFile /Length 5 >>\nstream\nthree\nendstream",
		"<< /Dests << /Names [(here) [3 0 R /Fit]] >> /EmbeddedFiles << /Kids [8 0 R << /Limits [(c) (c)] /Names [(c) << /Type /Filespec /F (three.txt) /EF << /F 9 0 R >> >>] >>] >> >>" }));

	CAttachmentsWriter oChanges;
	oChanges.Describe(0, u"changed");
	oChanges.Delete(1);
	oChanges.Describe(2, u"third");
	std::vector<CTestAttachment> arrFiles = Edit(wsFile, L"edited.pdf", oChanges);
	ASSERT_EQ(2u, arrFiles.size());
	EXPECT_EQ("one.txt", arrFiles[0].sName);
	EXPECT_EQ("changed", arrFiles[0].sDescription);
	EXPECT_EQ("one", arrFiles[0].sData);
	EXPECT_EQ("three.txt", arrFiles[1].sName);
	EXPECT_EQ("third", arrFiles[1].sDescription);
	EXPECT_EQ("three", arrFiles[1].sData);

	const std::string sAdded = ReadAll(Path(L"edited.pdf")).substr(ReadAll(wsFile).length());
	EXPECT_NE(std::string::npos, sAdded.find("/Dests"));
	EXPECT_NE(std::string::npos, sAdded.find("/AFRelationship"));
	const size_t nAF = sAdded.find("/AF ");
	ASSERT_NE(std::string::npos, nAF);
	const std::string sAF = sAdded.substr(nAF, sAdded.find(']', nAF) - nAF);
	EXPECT_NE(std::string::npos, sAF.find("4 0 R"));
	EXPECT_EQ(std::string::npos, sAF.find("6 0 R"));
}

TEST_F(CPdfAttachmentsTest, DeleteAll)
{
	const std::wstring wsFile = Write(L"source.pdf", MakePdf({
		"<< /Type /Catalog /Pages 2 0 R /Names << /EmbeddedFiles << /Names [(a) 4 0 R] >> >> >>",
		"<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
		"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] >>",
		"<< /Type /Filespec /F (one.txt) /EF << /F 5 0 R >> >>",
		"<< /Type /EmbeddedFile /Length 3 >>\nstream\none\nendstream" }));
	CAttachmentsWriter oChanges;
	oChanges.Delete(0);
	EXPECT_TRUE(Edit(wsFile, L"edited.pdf", oChanges).empty());
}

TEST(CAttachmentsCommandTest, DamagedData)
{
	// one new file with more bytes than there are
	int arrData[] = { 1, 2, -1, 4, 1000, 0 };
	NSOnlineOfficeBinToPdf::CBufferReader oReader((unsigned char*)arrData, sizeof(arrData));
	CAttachments oCommand;
	EXPECT_FALSE(oCommand.Read(&oReader, nullptr, sizeof(arrData) + 4));
}

TEST_F(CPdfAttachmentsTest, PasswordProtected)
{
	WritePdf(Path(L"locked.pdf"), { c_oA4 }, [](CPdfFile& oPdf) { oPdf.SetPassword(L"s3cret"); });
	CAttachmentsWriter oAdd, oChange;
	oAdd.Add(u"a.txt", u"first", "one");
	oAdd.Add(u"b.txt", u"second", "two");
	{
		std::unique_ptr<CPdfFile> pPdf = Load(Path(L"locked.pdf"), L"s3cret");
		ASSERT_TRUE(pPdf->EditPdf(Path(L"added.pdf")));
		EXPECT_TRUE(oAdd.Apply(*pPdf));
		pPdf->Close();
	}
	oChange.Delete(0);
	oChange.Describe(1, u"changed");
	{
		std::unique_ptr<CPdfFile> pPdf = Load(Path(L"added.pdf"), L"s3cret");
		ASSERT_EQ(2u, ReadAttachments(*pPdf).size());
		ASSERT_TRUE(pPdf->EditPdf(Path(L"changed.pdf")));
		EXPECT_TRUE(oChange.Apply(*pPdf));
		pPdf->Close();
	}
	std::unique_ptr<CPdfFile> pPdf = Load(Path(L"changed.pdf"), L"s3cret");
	std::vector<CTestAttachment> arrFiles = ReadAttachments(*pPdf);
	ASSERT_EQ(1u, arrFiles.size());
	EXPECT_EQ("b.txt", arrFiles[0].sName);
	EXPECT_EQ("changed", arrFiles[0].sDescription);
	EXPECT_EQ("two", arrFiles[0].sData);
}

// A document written as a new file loses its embedded files, the editor adds them again
TEST_F(CPdfAttachmentsTest, CompleteRewrite)
{
	const std::wstring wsFile = Write(L"source.pdf", MakePdf({
		"<< /Type /Catalog /Pages 2 0 R /Names << /Dests << /Names [(here) [3 0 R /Fit]] >> /EmbeddedFiles << /Names [(a) 4 0 R] >> >> >>",
		"<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
		"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] >>",
		"<< /Type /Filespec /F (one.txt) /EF << /F 5 0 R >> >>",
		"<< /Type /EmbeddedFile /Length 3 >>\nstream\none\nendstream" }));
	CAttachmentsWriter oChanges;
	oChanges.Add(u"one.txt", u"", "one");
	oChanges.Add(u"two.txt", u"", "two");
	{
		std::unique_ptr<CPdfFile> pPdf = Load(wsFile);
		ASSERT_TRUE(pPdf->EditPdf(Path(L"edited.pdf")));
		pPdf->SetEditType(1);
		EXPECT_TRUE(oChanges.Apply(*pPdf));
		pPdf->Close();
	}
	EXPECT_NE(0u, ReadAll(Path(L"edited.pdf")).find(ReadAll(wsFile)));
	std::unique_ptr<CPdfFile> pPdf = Load(Path(L"edited.pdf"));
	EXPECT_EQ(1, pPdf->GetPagesCount());
	std::vector<CTestAttachment> arrFiles = ReadAttachments(*pPdf);
	ASSERT_EQ(2u, arrFiles.size());
	EXPECT_EQ("one", arrFiles[0].sData);
	EXPECT_EQ("two", arrFiles[1].sData);
}

// What a PDF reader sees of a radio group
struct CRadioGroupResult
{
	std::vector<std::string> arrOnStates; // the name of each button's "on" appearance
	std::vector<std::string> arrStates;   // /AS of each button
	std::string sValue;                   // /V of the group, empty if there is none
};

class CPdfRadioTest : public CPdfFileTest
{
protected:
	// Writes a page with one radio group, given as the choice name of each
	// button and whether it is selected, and reads it back
	void WriteGroup(const std::vector<std::pair<std::wstring, bool>>& arrButtons, CRadioGroupResult& oResult)
	{
		const std::wstring wsFont = UTF8_TO_U(std::string(PDFFILE_TEST_TRUETYPE_FONT));
		ASSERT_TRUE(NSFile::CFileBinary::Exists(wsFont)) << PDFFILE_TEST_TRUETYPE_FONT;

		const std::wstring wsPdf = Path(L"radio.pdf");
		std::unique_ptr<CPdfFile> pPdf = NewPdf();
		pPdf->CreatePdf();
		pPdf->NewPage();
		pPdf->put_Width(c_oA4.dWidthMM);
		pPdf->put_Height(c_oA4.dHeightMM);
		// The symbol font isn't installed, so the buttons are drawn with this one
		pPdf->put_FontPath(wsFont);
		pPdf->put_FontSize(10);

		double dX = 20;
		for (const std::pair<std::wstring, bool>& oButton : arrButtons)
		{
			CFormFieldInfo oInfo;
			oInfo.SetBounds(dX, 20, 5, 5);
			oInfo.SetBaseLineOffset(4);
			oInfo.SetKey(oButton.first);
			oInfo.SetType(3); // checkbox or radio button
			CFormFieldInfo::CCheckBoxFormPr* pPr = oInfo.GetCheckBoxFormPr();
			pPr->SetChecked(oButton.second);
			pPr->SetType(2);
			pPr->SetCheckedSymbol(0x25C9);
			pPr->SetCheckedFont(L"Segoe UI Symbol");
			pPr->SetUncheckedSymbol(0x25CB);
			pPr->SetUncheckedFont(L"Segoe UI Symbol");
			pPr->SetGroupKey(L"kanal");
			ASSERT_EQ(S_OK, pPdf->AdvancedCommand(&oInfo));
			dX += 20;
		}
		ASSERT_EQ(0, pPdf->SaveToFile(wsPdf));

		const std::vector<BYTE> arrData = ReadAll(wsPdf);
		CPdfObjects oPdf(std::string(arrData.begin(), arrData.end()));
		const CPdfValue& oAnnots = oPdf.Resolve(oPdf.Page()["/Annots"]);
		ASSERT_EQ(arrButtons.size(), oAnnots.arrItems.size());

		const int nGroup = oPdf.Resolve(oAnnots.arrItems[0])["/Parent"].nRef;
		for (const CPdfValue& oRef : oAnnots.arrItems)
		{
			const CPdfValue& oButton = oPdf.Resolve(oRef);
			ASSERT_EQ(CPdfValue::Ref, oButton["/Parent"].eType);
			EXPECT_EQ(nGroup, oButton["/Parent"].nRef);
			oResult.arrStates.push_back(oButton["/AS"].sText);

			// The appearances are "Off" and one other state
			const CPdfValue& oNormal = oPdf.Resolve(oPdf.Resolve(oButton["/AP"])["/N"]);
			EXPECT_EQ(2u, oNormal.mDict.size());
			EXPECT_EQ(1u, oNormal.mDict.count("/Off"));
			for (const auto& oState : oNormal.mDict)
			{
				if (oState.first != "/Off")
					oResult.arrOnStates.push_back(oState.first);
			}
		}
		oResult.sValue = oPdf.Object(nGroup)["/V"].sText;
	}
};

using CNames = std::vector<std::string>;

// A radio button's form key is its choice name. It becomes the button's export
// value (the name of its "on" appearance and of /AS when selected), and the
// group's /V names the selected button, as ISO 32000-1, 12.7.4.2.4 asks.
TEST_F(CPdfRadioTest, ButtonsKeepTheirChoiceNames)
{
	CRadioGroupResult oLast;
	WriteGroup({ { L"brev", false }, { L"digital", true } }, oLast);
	EXPECT_EQ((CNames{ "/brev", "/digital" }), oLast.arrOnStates);
	EXPECT_EQ((CNames{ "/Off", "/digital" }), oLast.arrStates);
	EXPECT_EQ("/digital", oLast.sValue);

	// The unselected button after the selected one doesn't change the group's value
	CRadioGroupResult oFirst;
	WriteGroup({ { L"brev", true }, { L"digital", false } }, oFirst);
	EXPECT_EQ((CNames{ "/brev", "/Off" }), oFirst.arrStates);
	EXPECT_EQ("/brev", oFirst.sValue);

	CRadioGroupResult oNone;
	WriteGroup({ { L"brev", false }, { L"digital", false } }, oNone);
	EXPECT_EQ((CNames{ "/Off", "/Off" }), oNone.arrStates);
	EXPECT_EQ("", oNone.sValue);

	CRadioGroupResult oEscaped;
	WriteGroup({ { L"A/B #1", false }, { L"\u00E6\u00F8\u00E5", true } }, oEscaped);
	EXPECT_EQ((CNames{ "/A#2FB#20#231", "/#C3#A6#C3#B8#C3#A5" }), oEscaped.arrOnStates);
	EXPECT_EQ("/#C3#A6#C3#B8#C3#A5", oEscaped.sValue);
}

// "Off" names the unselected state, and a name has at most 127 bytes. A button
// with another choice name gets a generated one, so it can still be selected.
TEST_F(CPdfRadioTest, ButtonsWithoutUsableChoiceNameGetAnother)
{
	CRadioGroupResult oOff;
	WriteGroup({ { L"On", false }, { L"Off", true } }, oOff);
	EXPECT_EQ((CNames{ "/On", "/Unnamed2" }), oOff.arrOnStates);
	EXPECT_EQ((CNames{ "/Off", "/Unnamed2" }), oOff.arrStates);
	EXPECT_EQ("/Unnamed2", oOff.sValue);

	// 127 bytes, 128 bytes, and 128 bytes in 64 letters
	CRadioGroupResult oLong;
	WriteGroup({ { std::wstring(127, L'A'), true }, { std::wstring(128, L'A'), false }, { std::wstring(64, L'\u00E6'), false } }, oLong);
	EXPECT_EQ((CNames{ "/" + std::string(127, 'A'), "/Unnamed2", "/Unnamed3" }), oLong.arrOnStates);
	EXPECT_EQ("/" + std::string(127, 'A'), oLong.sValue);

	// The names the editors give buttons are kept, before and after a generated name
	CRadioGroupResult oChoices;
	WriteGroup({ { L"Choice2", false }, { L"Off", true }, { L"", false }, { L"Choice1", false }, { L"Choice3", false } }, oChoices);
	EXPECT_EQ((CNames{ "/Choice2", "/Unnamed2", "/Unnamed3", "/Choice1", "/Choice3" }), oChoices.arrOnStates);
	EXPECT_EQ("/Unnamed2", oChoices.sValue);

	// Even a choice name like the generated ones doesn't give two buttons the same name
	CRadioGroupResult oBefore;
	WriteGroup({ { L"Unnamed2", false }, { L"", true } }, oBefore);
	EXPECT_EQ((CNames{ "/Unnamed2", "/Unnamed3" }), oBefore.arrOnStates);
	EXPECT_EQ("/Unnamed3", oBefore.sValue);

	CRadioGroupResult oAfter;
	WriteGroup({ { L"", true }, { L"Unnamed1", false } }, oAfter);
	EXPECT_EQ((CNames{ "/Unnamed1", "/Unnamed2" }), oAfter.arrOnStates);
	EXPECT_EQ((CNames{ "/Unnamed1", "/Off" }), oAfter.arrStates);

	// The editors allow a choice name twice in a group, but only one of the buttons is selected
	CRadioGroupResult oSame;
	WriteGroup({ { L"mail", true }, { L"mail", false }, { L"mail", false } }, oSame);
	EXPECT_EQ((CNames{ "/mail", "/Unnamed2", "/Unnamed3" }), oSame.arrOnStates);
	EXPECT_EQ((CNames{ "/mail", "/Off", "/Off" }), oSame.arrStates);
	EXPECT_EQ("/mail", oSame.sValue);

	CRadioGroupResult oSameLast;
	WriteGroup({ { L"mail", false }, { L"mail", true } }, oSameLast);
	EXPECT_EQ((CNames{ "/Off", "/Unnamed2" }), oSameLast.arrStates);
	EXPECT_EQ("/Unnamed2", oSameLast.sValue);
}
