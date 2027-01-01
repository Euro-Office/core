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
#include "../../DesktopEditor/graphics/commands/FormField.h"
#include "../../OfficeUtils/src/OfficeUtils.h"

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

// A two-page PDF built by hand: a red A4 page with an empty /Resources dictionary and a blue
// A4 page with no /Resources at all, none to inherit either. Its fill needs no resources.
static std::string MakePdfWithoutResources()
{
	const std::string sRed  = "1 0 0 rg 0 0 595 842 re f\n";
	const std::string sBlue = "0 0 1 rg 0 0 595 842 re f\n";

	std::vector<std::string> arrObjects;
	arrObjects.push_back("<< /Type /Catalog /Pages 2 0 R >>");
	arrObjects.push_back("<< /Type /Pages /Kids [3 0 R 5 0 R] /Count 2 >>");
	arrObjects.push_back("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Resources << >> /Contents 4 0 R >>");
	arrObjects.push_back("<< /Length " + std::to_string(sRed.length()) + " >>\nstream\n" + sRed + "endstream");
	arrObjects.push_back("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Contents 6 0 R >>");
	arrObjects.push_back("<< /Length " + std::to_string(sBlue.length()) + " >>\nstream\n" + sBlue + "endstream");

	std::string s = "%PDF-1.7\n";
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
	return s;
}

class CPdfNoResourcesTest : public CPdfFileTest
{
protected:
	const PageSpec c_oBlueA4 = { 210.0, 297.0, c_lBlue };

	std::wstring WriteSource()
	{
		std::wstring wsFile = Path(L"no-resources.pdf");
		std::string sPdf = MakePdfWithoutResources();
		NSFile::CFileBinary oFile;
		EXPECT_TRUE(oFile.CreateFileW(wsFile));
		oFile.WriteFile((const BYTE*)sPdf.data(), (DWORD)sPdf.length());
		oFile.CloseFile();
		return wsFile;
	}
};

TEST_F(CPdfNoResourcesTest, EditPage)
{
	std::wstring wsFile = WriteSource();
	std::wstring wsEdited = Path(L"edited.pdf");
	{
		std::unique_ptr<CPdfFile> pPdf = Load(wsFile);
		ASSERT_TRUE(pPdf->EditPdf(wsEdited));
		ASSERT_TRUE(pPdf->EditPage(1));
		pPdf->Close();
	}

	std::unique_ptr<CPdfFile> pPdf = Load(wsEdited);
	ExpectPages(*pPdf, { c_oA4, c_oBlueA4 });
}

// Writing a new file copies every page on Close, not only the edited one
TEST_F(CPdfNoResourcesTest, EditPageIntoNewFile)
{
	std::wstring wsFile = WriteSource();
	std::wstring wsEdited = Path(L"edited.pdf");
	{
		std::unique_ptr<CPdfFile> pPdf = Load(wsFile);
		ASSERT_TRUE(pPdf->EditPdf(wsEdited));
		pPdf->SetEditType(1);
		ASSERT_TRUE(pPdf->EditPage(0));
		pPdf->Close();
	}

	std::unique_ptr<CPdfFile> pPdf = Load(wsEdited);
	ExpectPages(*pPdf, { c_oA4, c_oBlueA4 });
}

TEST_F(CPdfNoResourcesTest, SplitPages)
{
	std::unique_ptr<CPdfFile> pPdf = Load(WriteSource());
	std::vector<int> arrPages = { 1 };
	BYTE* pSplit = pPdf->SplitPages(arrPages.data(), (unsigned int)arrPages.size());
	ASSERT_NE(nullptr, pSplit);

	int nLength = ReadInt(pSplit);
	ASSERT_GT(nLength, 4);
	std::vector<BYTE> arrPdf(pSplit + 4, pSplit + nLength);
	RELEASEARRAYOBJECTS(pSplit);

	std::unique_ptr<CPdfFile> pPart = NewPdf();
	ASSERT_TRUE(pPart->LoadFromMemory(arrPdf.data(), (DWORD)arrPdf.size()));
	ExpectPages(*pPart, { c_oBlueA4 });
}

// Merging copies each page through the same loop as SplitPages. The merged pages are
// already registered for editing, so EditPage on one of them only selects it
TEST_F(CPdfNoResourcesTest, MergePagesAndEdit)
{
	std::wstring wsFile = WriteSource();
	std::wstring wsFirst = Path(L"first.pdf");
	WritePdf(wsFirst, { c_oLandscape });

	std::wstring wsMerged = Path(L"merged.pdf");
	{
		std::unique_ptr<CPdfFile> pPdf = Load(wsFirst);
		ASSERT_TRUE(pPdf->EditPdf(wsMerged));
		pPdf->SetEditType(1);
		ASSERT_TRUE(pPdf->MergePages(wsFile));
		ASSERT_TRUE(pPdf->EditPage(2));
		pPdf->Close();
	}

	std::unique_ptr<CPdfFile> pPdf = Load(wsMerged);
	ExpectPages(*pPdf, { c_oLandscape, c_oA4, c_oBlueA4 });
}

TEST_F(CPdfNoResourcesTest, PrintPages)
{
	std::wstring wsPrinted = Path(L"printed.pdf");
	{
		std::unique_ptr<CPdfFile> pPdf = Load(WriteSource());
		ASSERT_TRUE(pPdf->PrintPages({ false, true }, 0));
		ASSERT_EQ(0, pPdf->SaveToFile(wsPrinted));
	}

	std::unique_ptr<CPdfFile> pPdf = Load(wsPrinted);
	ExpectPages(*pPdf, { c_oBlueA4 });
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

// A small OpenType font with CFF outlines, built in memory for the CFF subset
// tests below. Glyph 0 is .notdef; the other glyphs take the given charstrings.
// When a text command uses such a font, SaveToFile writes a subset of its CFF
// data (CIDFontType0C) and runs each used glyph's charstring through the
// subsetter's own interpreter.
namespace
{
	void PutU8(std::string& s, unsigned int n) { s.push_back((char)(n & 0xFF)); }
	void PutU16(std::string& s, unsigned int n) { PutU8(s, n >> 8); PutU8(s, n); }
	void PutU32(std::string& s, unsigned int n) { PutU16(s, n >> 16); PutU16(s, n); }

	// CFF INDEX with the given 4-byte offsets and data, as they are
	std::string CffIndexRaw(const std::vector<unsigned int>& arrOffsets, const std::string& sData)
	{
		std::string s;
		PutU16(s, (unsigned int)arrOffsets.size() - 1);
		PutU8(s, 4);
		for (unsigned int nOffset : arrOffsets)
			PutU32(s, nOffset);
		return s + sData;
	}
	// CFF INDEX with 4-byte offsets
	std::string CffIndex(const std::vector<std::string>& arrItems)
	{
		std::string s;
		PutU16(s, (unsigned int)arrItems.size());
		if (arrItems.empty())
			return s;
		PutU8(s, 4);
		unsigned int nOffset = 1;
		PutU32(s, nOffset);
		for (const std::string& sItem : arrItems)
		{
			nOffset += (unsigned int)sItem.size();
			PutU32(s, nOffset);
		}
		for (const std::string& sItem : arrItems)
			s += sItem;
		return s;
	}
	// CFF2 INDEX: a 4-byte count, then as CffIndex
	std::string Cff2Index(const std::vector<std::string>& arrItems)
	{
		std::string s;
		PutU32(s, (unsigned int)arrItems.size());
		return s + CffIndex(arrItems).substr(2);
	}
	// DICT operand, always 5 bytes, so the DICT sizes are known before the offsets
	std::string CffDictInt(int n)
	{
		std::string s;
		PutU8(s, 29);
		PutU32(s, (unsigned int)n);
		return s;
	}
	// charstring operand, 3 bytes
	std::string CffNum(int n)
	{
		std::string s;
		PutU8(s, 28);
		PutU16(s, (unsigned int)(n & 0xFFFF));
		return s;
	}
	const std::string c_sCffPut     = "\x0c\x14";
	const std::string c_sCffEndChar = "\x0e";
	// a 400 x 600 box, then endchar
	std::string CffBox()
	{
		return CffNum(100) + CffNum(0) + "\x15" + CffNum(400) + CffNum(0) + CffNum(0) + CffNum(600) +
			   CffNum(-400) + CffNum(0) + "\x05" + c_sCffEndChar;
	}
	// the same box as the subsetter writes it: every number in its shortest form
	const std::string c_sCffBoxInSubset("\xef\x8b\x15\xf8\x24\x8b\x8b\xf8\xec\xfc\x24\x8b\x05\x0e", 14);

	struct CCffSpec
	{
		std::vector<std::string> arrGlyphs; // charstrings of glyphs 1..n
		std::string sNotdef = c_sCffEndChar; // charstring of glyph 0 (.notdef)
		std::string sEncoding;              // custom Encoding data, empty = standard encoding
		bool bCID = false;                  // CID-keyed, with one Font DICT
		std::string sFDSelect;              // FDSelect data of a CID-keyed font
		bool bFDSelectLast = false;         // CID-keyed: the FDSelect comes last in the CFF data
		std::string sStrings;               // String INDEX of a font that is not CID-keyed, empty = no strings
		std::string sTopPrefix;             // DICT data put before the Top DICT's own entries
		std::string sTopSuffix;             // DICT data put after the Top DICT's own entries
		std::string sExtraTopDict;          // a second Top DICT for a font that has only one name, empty = none
		std::string sTopGap;                // bytes in the Top DICT INDEX data before the font's Top DICT; the
		                                    // first offset points past them
		std::string sFontDictSuffix;        // CID-keyed: DICT data put after the first Font DICT's own entries
		std::string sSecondFontDict;        // CID-keyed: DICT data put before the Private entry of a second Font
		                                    // DICT; empty = one Font DICT
		std::string sSecondFontDictSubrs;   // CID-keyed: the second Font DICT has its own Private DICT, with this
		                                    // Subrs INDEX right after it; empty = the first one's Private DICT
		unsigned int nMoreFontDicts = 0;    // CID-keyed: Font DICTs added after the others, each with the first
		                                    // one's Private DICT
		std::string sLocalSubrs;            // local Subrs INDEX after the Private DICT, empty = none
		std::string sCidTopSubrs;           // CID-keyed: a Private DICT named only by the Top DICT, with this Subrs
		                                    // INDEX right after it at the end of the data, empty = none
	};

	std::string MakeCff(const CCffSpec& oSpec)
	{
		const unsigned int nGlyphs = (unsigned int)oSpec.arrGlyphs.size() + 1;
		std::vector<std::string> arrCharStrings(1, oSpec.sNotdef);
		arrCharStrings.insert(arrCharStrings.end(), oSpec.arrGlyphs.begin(), oSpec.arrGlyphs.end());

		const std::string sHeader("\x01\x00\x04\x04", 4);
		const std::string sName = CffIndex({ "TestCff" });
		const std::string sStrings = oSpec.bCID ? CffIndex({ "Adobe", "Identity" }) : (oSpec.sStrings.empty() ? CffIndex({}) : oSpec.sStrings);
		const std::string sGlobalSubrs = CffIndex({});
		std::string sCharset;
		PutU8(sCharset, 0);
		for (unsigned int i = 1; i < nGlyphs; ++i)
			PutU16(sCharset, oSpec.bCID ? i : 33 + i); // CIDs, or the standard strings "A", "B", ...
		const std::string sCharStrings = CffIndex(arrCharStrings);
		std::string sPrivate("\x8b\x14", 2); // defaultWidthX 0
		if (!oSpec.sLocalSubrs.empty())
			sPrivate += CffDictInt((int)sPrivate.size() + 6) + "\x13"; // Subrs, right after this DICT

		// Top DICT: [ROS] charset [Encoding] CharStrings Private | FDArray FDSelect
		const bool bTopPrivate = oSpec.bCID && !oSpec.sCidTopSubrs.empty();
		const std::string sTopPrivate = bTopPrivate ? CffDictInt(6) + "\x13" : std::string(); // Subrs, right after this DICT
		const size_t nTopSize = oSpec.sTopPrefix.size() + (oSpec.bCID ? 17 : 0) + 6 + (oSpec.sEncoding.empty() ? 0 : 6) + 6 + (oSpec.bCID ? 14 : 11) +
								(bTopPrivate ? 11 : 0) + oSpec.sTopSuffix.size();
		const size_t nTopIndexSize = 2 + 1 + (oSpec.sExtraTopDict.empty() ? 8 : 12) + oSpec.sTopGap.size() + nTopSize +
									 oSpec.sExtraTopDict.size();
		const bool bSecondFontDict = oSpec.bCID && !oSpec.sSecondFontDict.empty();
		const size_t nFontDicts = 1 + (bSecondFontDict ? 1 : 0) + oSpec.nMoreFontDicts;
		const size_t nFDArraySize = oSpec.bCID ? 2 + 1 + 4 * (nFontDicts + 1) + 11 * nFontDicts + oSpec.sFontDictSuffix.size() +
												 (bSecondFontDict ? oSpec.sSecondFontDict.size() : 0) : 0;

		size_t nPos = sHeader.size() + sName.size() + nTopIndexSize + sStrings.size() + sGlobalSubrs.size();
		const size_t nCharset = nPos;     nPos += sCharset.size();
		const size_t nEncoding = nPos;    nPos += oSpec.sEncoding.size();
		size_t nFDSelect = nPos;          nPos += oSpec.bFDSelectLast ? 0 : oSpec.sFDSelect.size();
		const size_t nCharStrings = nPos; nPos += sCharStrings.size();
		const size_t nFDArray = nPos;     nPos += nFDArraySize;
		const size_t nPrivate = nPos;     nPos += sPrivate.size() + oSpec.sLocalSubrs.size();
		const bool bSecondPrivate = bSecondFontDict && !oSpec.sSecondFontDictSubrs.empty();
		const std::string sSecondPrivate = bSecondPrivate ? std::string("\x8b\x14", 2) + CffDictInt(8) + "\x13" : std::string(); // Subrs, right after this DICT
		const size_t nSecondPrivate = nPos; nPos += sSecondPrivate.size() + (bSecondPrivate ? oSpec.sSecondFontDictSubrs.size() : 0);
		const size_t nTopPrivate = nPos;
		if (oSpec.bFDSelectLast)
			nFDSelect = nTopPrivate + (bTopPrivate ? sTopPrivate.size() + oSpec.sCidTopSubrs.size() : 0);

		const std::string sPrivateRef = CffDictInt((int)sPrivate.size()) + CffDictInt((int)nPrivate) + "\x12";
		const std::string sSecondPrivateRef = bSecondPrivate ? CffDictInt((int)sSecondPrivate.size()) + CffDictInt((int)nSecondPrivate) + "\x12" : sPrivateRef;
		std::string sTop = oSpec.sTopPrefix;
		if (oSpec.bCID)
			sTop += CffDictInt(391) + CffDictInt(392) + CffDictInt(0) + "\x0c\x1e";
		sTop += CffDictInt((int)nCharset) + "\x0f";
		if (!oSpec.sEncoding.empty())
			sTop += CffDictInt((int)nEncoding) + "\x10";
		sTop += CffDictInt((int)nCharStrings) + "\x11";
		if (oSpec.bCID)
			sTop += CffDictInt((int)nFDArray) + "\x0c\x24" + CffDictInt((int)nFDSelect) + "\x0c\x25";
		else
			sTop += sPrivateRef;
		if (bTopPrivate)
			sTop += CffDictInt((int)sTopPrivate.size()) + CffDictInt((int)nTopPrivate) + "\x12";
		sTop += oSpec.sTopSuffix;
		std::vector<unsigned int> arrTopOffsets = { 1 + (unsigned int)oSpec.sTopGap.size() };
		arrTopOffsets.push_back(arrTopOffsets.back() + (unsigned int)sTop.size());
		if (!oSpec.sExtraTopDict.empty())
			arrTopOffsets.push_back(arrTopOffsets.back() + (unsigned int)oSpec.sExtraTopDict.size());
		const std::string sTopIndex = CffIndexRaw(arrTopOffsets, oSpec.sTopGap + sTop + oSpec.sExtraTopDict);
		std::vector<std::string> arrFontDicts = { sPrivateRef + oSpec.sFontDictSuffix };
		if (bSecondFontDict)
			arrFontDicts.push_back(oSpec.sSecondFontDict + sSecondPrivateRef);
		if (oSpec.bCID)
			arrFontDicts.insert(arrFontDicts.end(), oSpec.nMoreFontDicts, sPrivateRef);
		const std::string sFDArray = oSpec.bCID ? CffIndex(arrFontDicts) : std::string();
		EXPECT_EQ(nTopIndexSize, sTopIndex.size());
		EXPECT_EQ(nFDArraySize, sFDArray.size());

		return sHeader + sName + sTopIndex + sStrings + sGlobalSubrs + sCharset + oSpec.sEncoding +
			   (oSpec.bFDSelectLast ? std::string() : oSpec.sFDSelect) + sCharStrings + sFDArray + sPrivate + oSpec.sLocalSubrs +
			   (bSecondPrivate ? sSecondPrivate + oSpec.sSecondFontDictSubrs : std::string()) + (bTopPrivate ? sTopPrivate + oSpec.sCidTopSubrs : std::string()) +
			   (oSpec.bFDSelectLast ? oSpec.sFDSelect : std::string());
	}

	// CFF2 data with these charstrings: Top DICT, empty Global Subrs INDEX, CharStrings and one Font DICT
	// without a Private DICT
	std::string MakeCff2(const std::vector<std::string>& arrCharStrings)
	{
		const size_t nTopSize = 6 + 7;
		std::string s("\x02\x00\x05", 3);
		PutU16(s, (unsigned int)nTopSize);
		const std::string sGlobalSubrs = Cff2Index({});
		const std::string sCharStrings = Cff2Index(arrCharStrings);
		const size_t nCharStrings = s.size() + nTopSize + sGlobalSubrs.size();
		const size_t nFDArray = nCharStrings + sCharStrings.size();
		s += CffDictInt((int)nCharStrings) + "\x11" + CffDictInt((int)nFDArray) + "\x0c\x24";
		EXPECT_EQ(5 + nTopSize, s.size());
		return s + sGlobalSubrs + sCharStrings + Cff2Index({ CffDictInt(0) + CffDictInt(0) + "\x12" });
	}

	struct COpenTypeSpec
	{
		int nHMetrics = -1;         // numberOfHMetrics in hhea, -1 = one per glyph
		bool bLeadingCff = false;   // put a 'CFF ' entry at nLeadingCffOffset before the real one
		unsigned int nLeadingCffOffset = 0;
		unsigned int nLeadingCffLength = 0;
		bool bCff2 = false;         // add a 'CFF2' table with the data sCff2 (empty: an entry of length 0)
		std::string sCff2;
		bool bSecondCff2 = false;   // add a second 'CFF2' entry after the first, with the data sSecondCff2
		std::string sSecondCff2;
		int nCffLength = -1;        // length in the 'CFF ' entry, -1 = the size of the CFF data
		bool bCffLast = false;      // put the CFF data last in the file, with no padding after it
	};

	// OpenType wrapper (OTTO) around CFF data, with every table FreeType and the
	// PDF writer read
	std::string MakeOpenTypeCff(const std::string& sCff, unsigned int nGlyphs, const COpenTypeSpec& oSpec = COpenTypeSpec())
	{
		const unsigned int nHMetrics = oSpec.nHMetrics < 0 ? nGlyphs : (unsigned int)oSpec.nHMetrics;

		std::string sOS2;
		PutU16(sOS2, 4);   // version
		PutU16(sOS2, 600); // xAvgCharWidth
		PutU16(sOS2, 400); // usWeightClass
		PutU16(sOS2, 5);   // usWidthClass
		sOS2.resize(68, '\0'); // fsType 0 (embedding allowed) ... usLastCharIndex
		PutU16(sOS2, 800);    // sTypoAscender
		PutU16(sOS2, 0xFF38); // sTypoDescender -200
		PutU16(sOS2, 0);      // sTypoLineGap
		PutU16(sOS2, 800);    // usWinAscent
		PutU16(sOS2, 200);    // usWinDescent
		sOS2.resize(96, '\0');

		std::string sCmap; // format 4, 'A' -> glyph 1
		PutU16(sCmap, 0); PutU16(sCmap, 1);
		PutU16(sCmap, 3); PutU16(sCmap, 1); PutU32(sCmap, 12);
		PutU16(sCmap, 4); PutU16(sCmap, 32); PutU16(sCmap, 0);
		PutU16(sCmap, 4); PutU16(sCmap, 4); PutU16(sCmap, 1); PutU16(sCmap, 0);
		PutU16(sCmap, 0x41); PutU16(sCmap, 0xFFFF); // end codes
		PutU16(sCmap, 0);                           // reserved
		PutU16(sCmap, 0x41); PutU16(sCmap, 0xFFFF); // start codes
		PutU16(sCmap, 0xFFC0); PutU16(sCmap, 1);    // deltas
		PutU16(sCmap, 0); PutU16(sCmap, 0);         // range offsets

		std::string sHead;
		PutU32(sHead, 0x00010000); PutU32(sHead, 0x00010000); PutU32(sHead, 0); PutU32(sHead, 0x5F0F3CF5);
		PutU16(sHead, 0); PutU16(sHead, 1000);    // flags, unitsPerEm
		sHead.resize(36, '\0');                   // created, modified
		PutU16(sHead, 0); PutU16(sHead, 0xFF38); PutU16(sHead, 600); PutU16(sHead, 800); // bbox
		PutU16(sHead, 0); PutU16(sHead, 8); PutU16(sHead, 2); PutU16(sHead, 0); PutU16(sHead, 0);

		std::string sHhea;
		PutU32(sHhea, 0x00010000);
		PutU16(sHhea, 800); PutU16(sHhea, 0xFF38); PutU16(sHhea, 0); PutU16(sHhea, 600);
		PutU16(sHhea, 0); PutU16(sHhea, 0); PutU16(sHhea, 600); PutU16(sHhea, 1); PutU16(sHhea, 0); PutU16(sHhea, 0);
		sHhea.resize(34, '\0');
		PutU16(sHhea, nHMetrics); // numberOfHMetrics

		std::string sHmtx; // full entries, then left side bearings for the remaining glyphs
		for (unsigned int i = 0; i < nHMetrics; ++i)
		{
			PutU16(sHmtx, 600);
			PutU16(sHmtx, 0);
		}
		for (unsigned int i = nHMetrics; i < nGlyphs; ++i)
			PutU16(sHmtx, 0);

		std::string sMaxp;
		PutU32(sMaxp, 0x00005000);
		PutU16(sMaxp, nGlyphs);

		std::string sName; // PostScript name, Windows platform
		const std::string sPsName("\0T\0e\0s\0t\0C\0f\0f", 14);
		PutU16(sName, 0); PutU16(sName, 1); PutU16(sName, 18);
		PutU16(sName, 3); PutU16(sName, 1); PutU16(sName, 0x409); PutU16(sName, 6);
		PutU16(sName, (unsigned int)sPsName.size()); PutU16(sName, 0);
		sName += sPsName;

		std::string sPost;
		PutU32(sPost, 0x00030000);
		sPost.resize(32, '\0');

		// sorted by tag
		std::vector<std::pair<std::string, std::string>> arrTables = {
			{ "CFF ", sCff }, { "OS/2", sOS2 }, { "cmap", sCmap }, { "head", sHead }, { "hhea", sHhea },
			{ "hmtx", sHmtx }, { "maxp", sMaxp }, { "name", sName }, { "post", sPost } };
		if (oSpec.bCff2)
			arrTables.insert(arrTables.begin() + 1, { "CFF2", oSpec.sCff2 });
		if (oSpec.bCff2 && oSpec.bSecondCff2)
			arrTables.insert(arrTables.begin() + 2, { "CFF2", oSpec.sSecondCff2 });

		const size_t nEntries = arrTables.size() + (oSpec.bLeadingCff ? 1 : 0);
		std::string sFont = "OTTO";
		PutU16(sFont, (unsigned int)nEntries);
		PutU16(sFont, 128); PutU16(sFont, 3); PutU16(sFont, (unsigned int)nEntries * 16 - 128);
		if (oSpec.bLeadingCff)
		{
			sFont += "CFF ";
			PutU32(sFont, 0);
			PutU32(sFont, oSpec.nLeadingCffOffset);
			PutU32(sFont, oSpec.nLeadingCffLength);
		}
		// the data in directory order, or with the CFF data last; padded to 4 bytes between tables
		std::vector<size_t> arrOrder;
		for (size_t i = oSpec.bCffLast ? 1 : 0; i < arrTables.size(); ++i)
			arrOrder.push_back(i);
		if (oSpec.bCffLast)
			arrOrder.push_back(0);
		std::vector<size_t> arrOffsets(arrTables.size());
		std::string sData;
		for (size_t i = 0; i < arrOrder.size(); ++i)
		{
			if (i > 0)
				sData.resize((sData.size() + 3) & ~(size_t)3, '\0');
			arrOffsets[arrOrder[i]] = 12 + 16 * nEntries + sData.size();
			sData += arrTables[arrOrder[i]].second;
		}
		for (size_t i = 0; i < arrTables.size(); ++i)
		{
			const bool bCff = (0 == i && oSpec.nCffLength >= 0);
			sFont += arrTables[i].first;
			PutU32(sFont, 0);
			PutU32(sFont, (unsigned int)arrOffsets[i]);
			PutU32(sFont, bCff ? (unsigned int)oSpec.nCffLength : (unsigned int)arrTables[i].second.size());
		}
		return sFont + sData;
	}

	unsigned int GetU16(const std::string& s, size_t nPos)
	{
		return ((unsigned int)(unsigned char)s[nPos] << 8) | (unsigned char)s[nPos + 1];
	}
	unsigned int GetU32(const std::string& s, size_t nPos)
	{
		return (GetU16(s, nPos) << 16) | GetU16(s, nPos + 2);
	}

	// The tables of a font file by tag; empty when the table directory does not fit
	std::map<std::string, std::string> FontTables(const std::string& sFont)
	{
		std::map<std::string, std::string> mapTables;
		if (sFont.size() < 12)
			return mapTables;
		const unsigned int nTables = GetU16(sFont, 4);
		if (sFont.size() < 12 + 16 * (size_t)nTables)
			return std::map<std::string, std::string>();
		for (unsigned int i = 0; i < nTables; ++i)
		{
			const size_t nEntry = 12 + 16 * (size_t)i;
			const size_t nOffset = GetU32(sFont, nEntry + 8);
			const size_t nLength = GetU32(sFont, nEntry + 12);
			if (nOffset > sFont.size() || nLength > sFont.size() - nOffset)
				return std::map<std::string, std::string>();
			mapTables[sFont.substr(nEntry, 4)] = sFont.substr(nOffset, nLength);
		}
		return mapTables;
	}

	// TrueType font file from its tables (8 to 15 of them with the empty entries).
	// nEmpty: entries of length 0 put in front of the tables in the directory.
	// unChecksum: the checksum the directory gives every table.
	std::string MakeSfnt(const std::map<std::string, std::string>& mapTables, unsigned int nEmpty = 0, unsigned int unChecksum = 0)
	{
		const unsigned int nEntries = (unsigned int)mapTables.size() + nEmpty;
		const unsigned int nDataStart = 12 + 16 * nEntries;
		std::string sFont;
		PutU32(sFont, 0x00010000);
		PutU16(sFont, nEntries);
		PutU16(sFont, 128); PutU16(sFont, 3); PutU16(sFont, nEntries * 16 - 128);
		for (unsigned int i = 0; i < nEmpty; ++i)
		{
			sFont += "zz";
			PutU16(sFont, i);
			PutU32(sFont, unChecksum);
			PutU32(sFont, nDataStart);
			PutU32(sFont, 0);
		}
		std::string sData;
		for (const auto& oTable : mapTables)
		{
			sData.resize((sData.size() + 3) & ~(size_t)3, '\0');
			sFont += oTable.first;
			PutU32(sFont, unChecksum);
			PutU32(sFont, nDataStart + (unsigned int)sData.size());
			PutU32(sFont, (unsigned int)oTable.second.size());
			sData += oTable.second;
		}
		return sFont + sData;
	}

	// Sum of the table's 32-bit big-endian words, the last one padded with zeros
	unsigned int TableChecksum(std::string sTable)
	{
		sTable.resize((sTable.size() + 3) & ~(size_t)3, '\0');
		unsigned int unSum = 0;
		for (size_t i = 0; i < sTable.size(); i += 4)
			unSum += GetU32(sTable, i);
		return unSum;
	}

	// TrueType font (glyf outlines) with nGlyphs glyphs: glyph 1 is a box, the
	// others are empty. The other tables are those of MakeOpenTypeCff.
	std::string MakeTrueType(unsigned int nGlyphs)
	{
		std::map<std::string, std::string> mapTables = FontTables(MakeOpenTypeCff(std::string(), nGlyphs));
		mapTables.erase("CFF ");

		std::string sMaxp; // version 1.0, as TrueType outlines need
		PutU32(sMaxp, 0x00010000);
		PutU16(sMaxp, nGlyphs);
		PutU16(sMaxp, 4); PutU16(sMaxp, 1); // maxPoints, maxContours
		sMaxp.resize(32, '\0');
		mapTables["maxp"] = sMaxp;

		std::string sGlyf; // the box: one contour of 4 points, coordinates as 16-bit deltas
		PutU16(sGlyf, 1);
		PutU16(sGlyf, 100); PutU16(sGlyf, 0); PutU16(sGlyf, 500); PutU16(sGlyf, 600);
		PutU16(sGlyf, 3); PutU16(sGlyf, 0);
		sGlyf.append(4, '\x01');
		PutU16(sGlyf, 100); PutU16(sGlyf, 400); PutU16(sGlyf, 0); PutU16(sGlyf, 0xFE70);
		PutU16(sGlyf, 0); PutU16(sGlyf, 0); PutU16(sGlyf, 600); PutU16(sGlyf, 0);
		sGlyf.resize(36, '\0');
		mapTables["glyf"] = sGlyf;

		std::string sLoca; // short offsets (head indexToLocFormat 0), in units of 2 bytes
		for (unsigned int i = 0; i <= nGlyphs; ++i)
			PutU16(sLoca, i < 2 ? 0 : 18);
		mapTables["loca"] = sLoca;
		return MakeSfnt(mapTables);
	}
}


class CPdfCffFontTest : public CPdfFileTest
{
protected:
	// Writes the font, draws its glyphs 1 to nDrawnGlyphs (glyph 1 is a box) into a
	// new PDF, saves the PDF and reads it back. bKept: the font's CFF subset in the
	// PDF holds the box; otherwise the subset stopped early and the box is not in
	// the PDF.
	void SaveWithFont(const std::wstring& wsName, const CCffSpec& oSpec, bool bKept, const COpenTypeSpec& oOpenType = COpenTypeSpec(),
					  unsigned int nDrawnGlyphs = 1)
	{
		m_sSubset.clear();
		const std::string sFont = MakeOpenTypeCff(MakeCff(oSpec), (unsigned int)oSpec.arrGlyphs.size() + 1, oOpenType);
		const std::wstring wsFont = Path(wsName + L".otf");
		NSFile::CFileBinary oFile;
		ASSERT_TRUE(oFile.CreateFileW(wsFont));
		oFile.WriteFile((const BYTE*)sFont.data(), (DWORD)sFont.size());
		oFile.CloseFile();

		const std::wstring wsPdf = Path(wsName + L".pdf");
		std::unique_ptr<CPdfFile> pPdf = NewPdf();
		pPdf->CreatePdf();
		pPdf->NewPage();
		pPdf->put_Width(c_oA4.dWidthMM);
		pPdf->put_Height(c_oA4.dHeightMM);
		pPdf->put_FontPath(wsFont);
		pPdf->put_FontSize(12);
		for (unsigned int nGid = 1; nGid <= nDrawnGlyphs; ++nGid)
		{
			// glyph g gets the unicode 'A' + g - 1, skipping the surrogate range, and its
			// own place on a 16 x 25 grid
			unsigned int nUnicode = L'A' + nGid - 1;
			if (nUnicode >= 0xD800)
				nUnicode += 0x800;
			EXPECT_EQ(S_OK, pPdf->CommandDrawTextExCHAR(nUnicode, nGid, 10 + (nGid - 1) % 16 * 10, 10 + (nGid - 1) / 16 % 25 * 10, 10, 10));
		}
		ASSERT_EQ(0, pPdf->SaveToFile(wsPdf));

		BYTE* pData = nullptr;
		DWORD dwSize = 0;
		ASSERT_TRUE(NSFile::CFileBinary::ReadAllBytes(wsPdf, &pData, dwSize));
		const std::string sPdf((const char*)pData, dwSize);
		RELEASEARRAYOBJECTS(pData);
		EXPECT_NE(std::string::npos, sPdf.find("/CIDFontType0C")) << "the font is embedded as CFF data";
		m_sSubset = CffSubset(sPdf);
		EXPECT_EQ(bKept, m_sSubset.find(c_sCffBoxInSubset) != std::string::npos)
			<< (bKept ? "the CFF subset holds the box" : "no CFF subset with the box");

		std::unique_ptr<CPdfFile> pRead = Load(wsPdf);
		EXPECT_EQ(1, pRead->GetPagesCount());
	}

	// The CFF subset of the last SaveWithFont, empty when there is none
	std::string m_sSubset;

	// The inflated data of the CIDFontType0C stream, empty when there is none
	static std::string CffSubset(const std::string& sPdf)
	{
		const size_t nType = sPdf.find("/CIDFontType0C");
		if (std::string::npos == nType)
			return std::string();
		size_t nStart = sPdf.find("stream", nType);
		if (std::string::npos == nStart)
			return std::string();
		nStart += 6;
		if (nStart < sPdf.size() && '\r' == sPdf[nStart])
			++nStart;
		if (nStart < sPdf.size() && '\n' == sPdf[nStart])
			++nStart;
		const size_t nEnd = sPdf.find("endstream", nStart);
		if (std::string::npos == nEnd || nEnd <= nStart)
			return std::string();

		std::vector<BYTE> arrSource(sPdf.begin() + nStart, sPdf.begin() + nEnd);
		std::vector<BYTE> arrData(1 << 23); // room for a subset of 65535 glyphs
		ULONG nSize = (ULONG)arrData.size();
		COfficeUtils oUtils;
		if (S_OK != oUtils.Uncompress(arrData.data(), &nSize, arrSource.data(), (ULONG)arrSource.size()))
			return std::string();
		return std::string((const char*)arrData.data(), nSize);
	}

	// The inflated data of the font's CIDSet stream, empty when there is none.
	// pRaw: gets the stream data as it is in the PDF, untouched when there is no stream.
	static std::string CidSet(const std::string& sPdf, std::string* pRaw = nullptr)
	{
		return ReferencedStream(sPdf, "/CIDSet ", 1 << 16, pRaw);
	}

	// The inflated data of the font's FontFile2 stream (the embedded TrueType font)
	static std::string FontFile2(const std::string& sPdf)
	{
		return ReferencedStream(sPdf, "/FontFile2 ", 1 << 23);
	}

	// The inflated data (up to nRoom bytes) of the stream that the first sKey in the
	// PDF refers to, empty when there is none
	static std::string ReferencedStream(const std::string& sPdf, const std::string& sKey, size_t nRoom, std::string* pRaw = nullptr)
	{
		const size_t nKey = sPdf.find(sKey);
		if (std::string::npos == nKey)
			return std::string();
		const std::string sObject = "\n" + std::to_string(std::atoi(sPdf.c_str() + nKey + sKey.size())) + " 0 obj";
		const size_t nObject = sPdf.find(sObject);
		if (std::string::npos == nObject)
			return std::string();
		size_t nStart = sPdf.find("stream", nObject);
		if (std::string::npos == nStart || nStart > sPdf.find("endobj", nObject))
			return std::string();
		nStart += 6;
		if (nStart < sPdf.size() && '\r' == sPdf[nStart])
			++nStart;
		if (nStart < sPdf.size() && '\n' == sPdf[nStart])
			++nStart;
		const size_t nEnd = sPdf.find("endstream", nStart);
		if (std::string::npos == nEnd || nEnd < nStart)
			return std::string();
		if (pRaw)
			*pRaw = sPdf.substr(nStart, nEnd - nStart);
		if (nEnd == nStart)
			return std::string();

		std::vector<BYTE> arrSource(sPdf.begin() + nStart, sPdf.begin() + nEnd);
		std::vector<BYTE> arrData(nRoom);
		ULONG nSize = (ULONG)arrData.size();
		COfficeUtils oUtils;
		if (S_OK != oUtils.Uncompress(arrData.data(), &nSize, arrSource.data(), (ULONG)arrSource.size()))
			return std::string();
		return std::string((const char*)arrData.data(), nSize);
	}
};

// The charstring operator put stores a value in a transient array of 32
// entries. A glyph that names an entry outside it stops the interpreter, so the
// font's CFF subset stops before its glyphs, and the PDF is still written.
TEST_F(CPdfCffFontTest, PutOutsideTheTransientArray)
{
	for (int nIndex : { 31, 32, -1 })
	{
		SCOPED_TRACE(nIndex);
		CCffSpec oSpec;
		oSpec.arrGlyphs.push_back(CffNum(1) + CffNum(nIndex) + c_sCffPut + CffBox());
		SaveWithFont(L"put" + std::to_wstring(nIndex), oSpec, 31 == nIndex);
	}
}

// FDSelect maps glyphs (format 0) or glyph ranges (format 3) to Font DICTs.
// A font whose ranges end past its glyphs or go backwards, or that names a
// Font DICT it doesn't have, is not read. A glyph without a Font DICT stops the
// interpreter. In both cases the CFF subset stops before the glyphs, and the PDF
// is still written.
TEST_F(CPdfCffFontTest, FDSelectOutsideTheFont)
{
	// pairs of (Font DICT, first glyph of the next range); the last one is the sentinel
	auto fdselect = [](const std::vector<std::pair<unsigned int, unsigned int>>& arrRanges) {
		std::string s;
		PutU8(s, 3);
		PutU16(s, (unsigned int)arrRanges.size());
		PutU16(s, 0);
		for (const auto& oRange : arrRanges)
		{
			PutU8(s, oRange.first);
			PutU16(s, oRange.second);
		}
		return s;
	};
	const std::vector<std::pair<std::wstring, std::string>> arrCases = {
		{ L"fds-valid",     fdselect({ { 0, 2 } }) },
		{ L"fds-past",      fdselect({ { 0, 0xFFFF } }) },
		{ L"fds-backwards", fdselect({ { 0, 2 }, { 0, 0 }, { 0, 2 } }) },
		{ L"fds-dict",      fdselect({ { 3, 2 } }) },
		{ L"fds-uncovered", fdselect({ { 0, 1 } }) },
		{ L"fds0-valid",    std::string("\x00\x00\x00", 3) },
		{ L"fds0-dict",     std::string("\x00\x03\x03", 3) } };
	for (const auto& oCase : arrCases)
	{
		SCOPED_TRACE(U_TO_UTF8(oCase.first));
		CCffSpec oSpec;
		oSpec.bCID = true;
		oSpec.sFDSelect = oCase.second;
		oSpec.arrGlyphs.push_back(CffBox());
		SaveWithFont(oCase.first, oSpec, oCase.first == L"fds-valid" || oCase.first == L"fds0-valid");
	}
}

// An FDSelect may be the last data in the font file: its last entry (format 0)
// or its sentinel (format 3) ends exactly where the CFF data the reader sees
// ends, which is the end of the file (the 'CFF ' table comes last). It is read
// in full, and the font is subset as usual.
TEST_F(CPdfCffFontTest, FDSelectAtTheEndOfTheFont)
{
	const std::vector<std::pair<std::wstring, std::string>> arrCases = {
		{ L"fds0-last", std::string("\x00\x00\x00", 3) },
		{ L"fds3-last", std::string("\x03\x00\x01\x00\x00\x00\x00\x02", 8) } };
	for (const auto& oCase : arrCases)
	{
		SCOPED_TRACE(U_TO_UTF8(oCase.first));
		CCffSpec oSpec;
		oSpec.bCID = true;
		oSpec.sFDSelect = oCase.second;
		oSpec.bFDSelectLast = true;
		oSpec.arrGlyphs.push_back(CffBox());
		COpenTypeSpec oOpenType;
		oOpenType.bCffLast = true;
		SaveWithFont(oCase.first, oSpec, true, oOpenType);
	}
}

// A format 1 Encoding lists ranges of codes, and their sum can be larger than
// its one-byte code count. Codes past 255 are not read, and the font is
// subset as usual. Supplements after the codes are read from where the codes
// end.
TEST_F(CPdfCffFontTest, EncodingWithMoreCodesThanItsCount)
{
	// format 1, then pairs of (first code, codes left in the range)
	auto encoding = [](const std::vector<std::pair<unsigned int, unsigned int>>& arrRanges) {
		std::string s;
		PutU8(s, 1);
		PutU8(s, (unsigned int)arrRanges.size());
		for (const auto& oRange : arrRanges)
		{
			PutU8(s, oRange.first);
			PutU8(s, oRange.second);
		}
		return s;
	};
	const std::vector<std::pair<std::wstring, std::string>> arrCases = {
		{ L"enc-valid", encoding({ { 0x41, 1 } }) },
		{ L"enc-many",  encoding({ { 0x20, 255 }, { 0x20, 255 }, { 0x20, 2 } }) },
		// format 0 with supplements: one code (A), then one supplement (B for the glyph named A)
		{ L"enc-supplement", std::string("\x80\x01\x41\x01\x42\x00\x22", 7) } };
	for (const auto& oCase : arrCases)
	{
		SCOPED_TRACE(U_TO_UTF8(oCase.first));
		CCffSpec oSpec;
		oSpec.sEncoding = oCase.second;
		oSpec.arrGlyphs.push_back(CffBox());
		SaveWithFont(oCase.first, oSpec, true);
		if (oCase.first == L"enc-supplement")
		{
			// format 0 with supplements, one code, then one supplement: code B for SID 34 (A)
			const size_t nSupplement = m_sSubset.find(std::string("\x01\x42\x00\x22", 4));
			EXPECT_TRUE(std::string::npos != nSupplement && nSupplement >= 3 && '\x80' == m_sSubset[nSupplement - 3])
				<< "the subset encoding keeps the supplement";
		}
	}
}

// Every subset also carries glyph 0 (.notdef), and its charstring runs through
// the same interpreter. Operators that find too few operands, a subroutine that
// does not exist, an integer division by zero, a get outside the transient
// array or a stack that grows past its limit stop the interpreter: the CFF
// subset stops before the glyphs, and the PDF is still written.
TEST_F(CPdfCffFontTest, NotdefProgramsThatStopTheInterpreter)
{
	const std::string sMul("\x0c\x18", 2), sDiv("\x0c\x0c", 2), sGet("\x0c\x15", 2);
	const std::string sDup("\x0c\x1b", 2), sIndex("\x0c\x1d", 2), sRoll("\x0c\x1e", 2);
	std::string sManyDup = CffNum(1);
	for (int i = 0; i < 60; ++i)
		sManyDup += sDup;
	const std::vector<std::pair<std::wstring, std::string>> arrCases = {
		{ L"notdef-valid",    CffNum(6) + CffNum(3) + sDiv + "\x0c\x12" + c_sCffEndChar }, // 6 3 div drop
		{ L"notdef-roll",     CffNum(1) + sRoll + c_sCffEndChar },
		{ L"notdef-index",    CffNum(5) + sIndex + c_sCffEndChar },
		{ L"notdef-callsubr", CffNum(0) + "\x0a" + c_sCffEndChar },
		{ L"notdef-div",      CffNum(1) + CffNum(0) + sDiv + c_sCffEndChar },
		{ L"notdef-get",      CffNum(30000) + CffNum(30000) + sMul + sGet + c_sCffEndChar },
		{ L"notdef-dup",      sManyDup + c_sCffEndChar } };
	for (const auto& oCase : arrCases)
	{
		SCOPED_TRACE(U_TO_UTF8(oCase.first));
		CCffSpec oSpec;
		oSpec.sNotdef = oCase.second;
		oSpec.arrGlyphs.push_back(CffBox());
		SaveWithFont(oCase.first, oSpec, oCase.first == L"notdef-valid");
	}
}

// The offsets of a CFF INDEX start at 1 and never go down. A String INDEX whose
// offsets start elsewhere or go down is not read, so no CFF subset is written,
// and the PDF is still written. A font with ordinary strings is subset as usual.
TEST_F(CPdfCffFontTest, StringIndexWithOffsetsThatGoDown)
{
	const std::vector<std::pair<std::wstring, std::string>> arrCases = {
		{ L"strings-valid", CffIndexRaw({ 1, 3, 5, 7 }, "abcdef") },
		{ L"strings-down",  CffIndexRaw({ 1, 3, 2, 7 }, "abcdef") },
		{ L"strings-first", CffIndexRaw({ 0, 3, 5, 7 }, "abcdef") } };
	for (const auto& oCase : arrCases)
	{
		SCOPED_TRACE(U_TO_UTF8(oCase.first));
		CCffSpec oSpec;
		oSpec.sStrings = oCase.second;
		oSpec.arrGlyphs.push_back(CffBox());
		SaveWithFont(oCase.first, oSpec, oCase.first == L"strings-valid");
	}
}

// When a Top DICT names a key twice, the last value counts, as in FreeType,
// which renders the glyphs: here the first CharStrings offset points into the
// header and the second one to the real CharStrings. The font is subset as usual.
TEST_F(CPdfCffFontTest, TopDictWithARepeatedKey)
{
	CCffSpec oSpec;
	oSpec.sTopPrefix = CffDictInt(1) + "\x11";
	oSpec.arrGlyphs.push_back(CffBox());
	SaveWithFont(L"dict-repeated", oSpec, true);
}

// The hhea table names how many glyphs have a full metrics entry, and maxp how
// many glyphs the font has. Only entries for the font's glyphs are read; with no
// full entry at all, the other glyphs get an advance width of 0. The font is
// subset as usual.
TEST_F(CPdfCffFontTest, HorizontalMetricsForMoreGlyphsThanTheFontHas)
{
	const std::vector<std::pair<std::wstring, int>> arrCases = {
		{ L"hmtx-valid", -1 },
		{ L"hmtx-more",  4096 },
		{ L"hmtx-none",  0 } };
	for (const auto& oCase : arrCases)
	{
		SCOPED_TRACE(U_TO_UTF8(oCase.first));
		CCffSpec oSpec;
		oSpec.arrGlyphs.push_back(CffBox());
		COpenTypeSpec oOpenType;
		oOpenType.nHMetrics = oCase.second;
		SaveWithFont(oCase.first, oSpec, true, oOpenType);
	}
}

// A table directory entry that points outside the file or runs past its end is
// left out, and a later entry with the same tag is used, as FreeType, which
// renders the glyphs, does. Here a 'CFF ' entry outside the file, or one that
// starts at the beginning of the file and is longer than it, comes before the
// real one. The font is subset as usual.
TEST_F(CPdfCffFontTest, TableDirectoryEntryOutsideTheFile)
{
	struct CCase
	{
		std::wstring wsName;
		unsigned int nOffset;
		unsigned int nLength;
	};
	const std::vector<CCase> arrCases = {
		{ L"table-high", 0xFFFFFF00, 0 },
		{ L"table-half", 0x80000000, 0 },
		{ L"table-past", 0x00100000, 0 },
		{ L"table-long", 0, 0xFFFFFFFF } };
	for (const auto& oCase : arrCases)
	{
		SCOPED_TRACE(U_TO_UTF8(oCase.wsName));
		CCffSpec oSpec;
		oSpec.arrGlyphs.push_back(CffBox());
		COpenTypeSpec oOpenType;
		oOpenType.bLeadingCff = true;
		oOpenType.nLeadingCffOffset = oCase.nOffset;
		oOpenType.nLeadingCffLength = oCase.nLength;
		SaveWithFont(oCase.wsName, oSpec, true, oOpenType);
	}
}

// A Top DICT INDEX needs one entry per name in the Name INDEX; more entries are
// not needed but allowed, and only the entries of the fonts are read, as FreeType
// does. The font is subset as usual, also when the extra entry holds a byte that
// is no DICT data.
TEST_F(CPdfCffFontTest, TopDictIndexWithMoreDictsThanFonts)
{
	const std::vector<std::pair<std::wstring, std::string>> arrCases = {
		{ L"topdict-extra", CffDictInt(0) + "\x0f" }, // charset 0
		{ L"topdict-extra-unknown", std::string("\xff", 1) } };
	for (const auto& oCase : arrCases)
	{
		SCOPED_TRACE(U_TO_UTF8(oCase.first));
		CCffSpec oSpec;
		oSpec.sExtraTopDict = oCase.second;
		oSpec.arrGlyphs.push_back(CffBox());
		SaveWithFont(oCase.first, oSpec, true);
	}
}

// Each Top DICT is read from where its offset points, and the String INDEX
// starts where the Top DICT INDEX ends, as in FreeType, which renders the
// glyphs. Here the Top DICT ends with the first byte of a 5-byte number, so the
// number runs into the String INDEX, and the first offset of the Top DICT INDEX
// points past a byte that is no DICT data. The font is subset as usual, with
// its strings (the subset writes its own String INDEX, so only the string data
// is compared).
TEST_F(CPdfCffFontTest, TopDictWhoseLastNumberRunsPastItsEnd)
{
	const std::string sStrings = CffIndexRaw({ 1, 3, 5, 7 }, "abcdef");
	const std::vector<std::pair<std::wstring, std::string>> arrCases = {
		{ L"topdict-number-past-end", std::string() },
		{ L"topdict-number-past-end-gap", std::string("\xff", 1) } };
	for (const auto& oCase : arrCases)
	{
		SCOPED_TRACE(U_TO_UTF8(oCase.first));
		CCffSpec oSpec;
		oSpec.sStrings = sStrings;
		oSpec.sTopSuffix = "\x1d";
		oSpec.sTopGap = oCase.second;
		oSpec.arrGlyphs.push_back(CffBox());
		SaveWithFont(oCase.first, oSpec, true);
		EXPECT_NE(std::string::npos, m_sSubset.find("abcdef")) << "the subset holds the strings";
	}
}

// The first of two Font DICTs of a CID-keyed font ends in the first byte of a
// number, so the number runs into the second Font DICT, which glyph 1 uses. Each
// Font DICT is read from where its offset points, so the font is subset as usual.
// Glyph 1 draws the box with a subroutine of the second Font DICT's own Private
// DICT; the subroutine of the first Font DICT draws something else, so the box
// is in the subset only when glyph 1 uses its own Font DICT.
TEST_F(CPdfCffFontTest, FontDictWhoseLastNumberRunsIntoTheNext)
{
	const std::string sBox = CffBox();
	CCffSpec oSpec;
	oSpec.bCID = true;
	oSpec.sFDSelect = std::string("\x00\x00\x01", 3); // format 0: glyph 0 uses Font DICT 0, glyph 1 Font DICT 1
	oSpec.sFontDictSuffix = "\x1d";
	oSpec.sSecondFontDict = CffDictInt(255) + "\x0d"; // UniqueID; four bytes later the reserved byte 255 would come first
	oSpec.sLocalSubrs = CffIndex({ CffNum(50) + CffNum(0) + "\x15\x0b" }); // rmoveto, return
	oSpec.sSecondFontDictSubrs = CffIndex({ sBox.substr(0, sBox.size() - 1) + "\x0b" }); // the box without endchar, return
	oSpec.arrGlyphs.push_back(CffNum(-107) + "\x0a" + c_sCffEndChar); // callsubr 0 (bias 107), endchar
	SaveWithFont(L"fontdict-number-into-next", oSpec, true);
}

// FreeType uses the Font DICTs of a CID-keyed font only when it has at most
// 256 of them. A font with more is not subset, and the PDF is still written. A
// font with 256 Font DICTs is subset as usual.
TEST_F(CPdfCffFontTest, CidFontWithMoreThan256FontDicts)
{
	for (unsigned int nFontDicts : { 256u, 257u })
	{
		SCOPED_TRACE(nFontDicts);
		CCffSpec oSpec;
		oSpec.bCID = true;
		oSpec.sFDSelect = std::string("\x00\x00\x00", 3);
		oSpec.nMoreFontDicts = nFontDicts - 1;
		oSpec.arrGlyphs.push_back(CffBox());
		SaveWithFont(L"fontdicts-" + std::to_wstring(nFontDicts), oSpec, 256 == nFontDicts);
	}
}

// A CID-keyed font with 256 Font DICTs in which each glyph uses its own Font
// DICT. When 255 or all 256 of them are drawn, the subset holds that many Font
// DICTs and the PDF is written.
TEST_F(CPdfCffFontTest, CidFontWithAFontDictForEachGlyph)
{
	for (unsigned int nFontDicts : { 255u, 256u })
	{
		SCOPED_TRACE(nFontDicts);
		CCffSpec oSpec;
		oSpec.bCID = true;
		oSpec.sFDSelect = std::string(1, '\0'); // format 0: glyph i uses Font DICT i
		for (unsigned int i = 0; i < 256; ++i)
			oSpec.sFDSelect += (char)i;
		oSpec.nMoreFontDicts = 255;
		oSpec.arrGlyphs.assign(255, CffBox());
		// glyph 0 is always in the subset, so drawing glyphs 1 to n uses n + 1 Font DICTs
		SaveWithFont(L"fontdict-per-glyph-" + std::to_wstring(nFontDicts), oSpec, true, COpenTypeSpec(), nFontDicts - 1);
	}
}

// A CID-keyed font with 65535 glyphs, the most a CFF font can hold. When all of
// them are drawn, the subset holds 65535 glyphs and the PDF is written.
TEST_F(CPdfCffFontTest, CidFontWithEveryGlyphDrawn)
{
	CCffSpec oSpec;
	oSpec.bCID = true;
	// format 3, one range: every glyph uses Font DICT 0, then the sentinel
	oSpec.sFDSelect = std::string("\x03\x00\x01\x00\x00\x00\xff\xff", 8);
	oSpec.arrGlyphs.assign(65534, CffBox());
	// glyph 0 is always in the subset, so drawing glyphs 1 to 65534 puts all 65535 in it
	SaveWithFont(L"every-glyph", oSpec, true, COpenTypeSpec(), 65534);
}

// A local Subrs INDEX is read with the font. One whose offsets go down is not
// read, so no CFF subset is written, and the PDF is still written. A font with an
// ordinary local Subrs INDEX is subset as usual.
TEST_F(CPdfCffFontTest, LocalSubrsIndexThatCannotBeRead)
{
	const std::vector<std::pair<std::wstring, std::string>> arrCases = {
		{ L"subrs-valid", CffIndexRaw({ 1, 2, 3, 4 }, "\x0b\x0b\x0b") },
		{ L"subrs-down",  CffIndexRaw({ 1, 3, 2, 4 }, "\x0b\x0b\x0b") } };
	for (const auto& oCase : arrCases)
	{
		SCOPED_TRACE(U_TO_UTF8(oCase.first));
		CCffSpec oSpec;
		oSpec.sLocalSubrs = oCase.second;
		oSpec.arrGlyphs.push_back(CffBox());
		SaveWithFont(oCase.first, oSpec, oCase.first == L"subrs-valid");
	}
}

// The Top DICT of a CID-keyed font may name a Private DICT, which FreeType does
// not read. One whose offset lies outside the CFF data is not read either, so no
// CFF subset is written, and the PDF is still written.
TEST_F(CPdfCffFontTest, CidTopDictWithAPrivateDictOutsideTheCffData)
{
	CCffSpec oSpec;
	oSpec.bCID = true;
	oSpec.sFDSelect = std::string("\x00\x00\x00", 3);
	oSpec.sTopPrefix = CffDictInt(2) + CffDictInt(-2) + "\x12"; // Private: 2 bytes at offset 0xFFFFFFFE
	oSpec.arrGlyphs.push_back(CffBox());
	SaveWithFont(L"cid-top-dict-outside", oSpec, false);
}

// A charset offset below 0 points before the start of the CFF data. The font is
// not read, so no CFF subset is written, and the PDF is still written.
TEST_F(CPdfCffFontTest, CharsetBeforeTheCffData)
{
	CCffSpec oSpec;
	oSpec.sTopSuffix = std::string("\x89\x0f", 2); // charset -2, after the font's own charset entry
	oSpec.arrGlyphs.push_back(CffBox());
	SaveWithFont(L"charset-before", oSpec, false);
}

// The local Subrs INDEX of a Private DICT that only the Top DICT of a CID-keyed
// font names is read with the font, though FreeType does not read it. Here the
// CFF data is last in the file and the INDEX ends at the end of the file. When
// its last offset points one byte past the end, the INDEX is not read, so no CFF
// subset is written, and the PDF is still written. With the right last offset the
// font is subset as usual.
TEST_F(CPdfCffFontTest, CidTopDictSubrsAtTheEndOfTheFile)
{
	const std::vector<std::pair<std::wstring, std::string>> arrCases = {
		{ L"cid-top-subrs-end", CffIndexRaw({ 1, 2 }, "\x0b") },
		{ L"cid-top-subrs-past", CffIndexRaw({ 1, 3 }, "\x0b") } };
	for (const auto& oCase : arrCases)
	{
		SCOPED_TRACE(U_TO_UTF8(oCase.first));
		CCffSpec oSpec;
		oSpec.bCID = true;
		oSpec.sFDSelect = std::string("\x00\x00\x00", 3);
		oSpec.sCidTopSubrs = oCase.second;
		oSpec.arrGlyphs.push_back(CffBox());
		COpenTypeSpec oOpenType;
		oOpenType.bCffLast = true;
		SaveWithFont(oCase.first, oSpec, oCase.first == L"cid-top-subrs-end", oOpenType);
	}
}

// The length of the 'CFF ' table in the table directory is not used: FreeType,
// which draws the glyphs, reads the CFF data without it. A font whose 'CFF '
// entry names a length that is too short is subset as usual.
TEST_F(CPdfCffFontTest, CffTableWithAShortLength)
{
	CCffSpec oSpec;
	oSpec.arrGlyphs.push_back(CffBox());
	COpenTypeSpec oOpenType;
	oOpenType.nCffLength = 4;
	SaveWithFont(L"cff-short-length", oSpec, true, oOpenType);
}

// FreeType draws the glyphs of a font that has a 'CFF2' table from that table,
// not from the 'CFF ' table. Such a font gets no CFF subset, and the PDF is still
// written. An empty 'CFF2' table counts as missing, so that font is subset as
// usual; with two 'CFF2' entries the first one counts, as in FreeType, so a
// font whose first 'CFF2' entry is empty is subset as usual too.
TEST_F(CPdfCffFontTest, FontWithACff2Table)
{
	const std::string sBox = CffBox();
	const std::vector<std::pair<std::wstring, std::string>> arrCases = {
		{ L"cff2-table", MakeCff2({ std::string(), sBox.substr(0, sBox.size() - 1) }) }, // no endchar in CFF2
		{ L"cff2-empty", std::string() },
		{ L"cff2-empty-first", std::string() } };
	for (const auto& oCase : arrCases)
	{
		SCOPED_TRACE(U_TO_UTF8(oCase.first));
		CCffSpec oSpec;
		oSpec.arrGlyphs.push_back(sBox);
		COpenTypeSpec oOpenType;
		oOpenType.bCff2 = true;
		oOpenType.sCff2 = oCase.second;
		oOpenType.bSecondCff2 = (oCase.first == L"cff2-empty-first");
		oOpenType.sSecondCff2 = arrCases[0].second;
		SaveWithFont(oCase.first, oSpec, oCase.first != L"cff2-table", oOpenType);
	}
}

// A CFF2 table can hold more than 65535 glyphs, and codes in the PDF are two
// bytes. With glyph 0 and glyphs 1 to 65535 drawn, the first 65535 glyphs take a
// code each and the last one takes none: the CIDSet has one bit per code, 8192
// bytes, and the PDF is written.
TEST_F(CPdfCffFontTest, Cff2FontWithMoreGlyphsThanCodes)
{
	CCffSpec oSpec;
	oSpec.arrGlyphs.push_back(CffBox());
	COpenTypeSpec oOpenType;
	oOpenType.bCff2 = true;
	oOpenType.sCff2 = MakeCff2(std::vector<std::string>(65536)); // empty charstrings
	SaveWithFont(L"cff2-more-glyphs-than-codes", oSpec, false, oOpenType, 65535);

	BYTE* pData = nullptr;
	DWORD dwSize = 0;
	ASSERT_TRUE(NSFile::CFileBinary::ReadAllBytes(Path(L"cff2-more-glyphs-than-codes.pdf"), &pData, dwSize));
	const std::string sPdf((const char*)pData, dwSize);
	RELEASEARRAYOBJECTS(pData);
	EXPECT_EQ(8192u, CidSet(sPdf).size());
}

// A font whose CFF2 table holds no glyphs gives no glyph a code, not even glyph
// 0, so its CIDSet stays empty and the PDF is written. The same font with one
// glyph gives glyph 0 the only code: a CIDSet of one byte.
TEST_F(CPdfCffFontTest, Cff2FontWithoutGlyphs)
{
	for (unsigned int nGlyphs : { 0u, 1u })
	{
		SCOPED_TRACE(nGlyphs);
		CCffSpec oSpec;
		oSpec.arrGlyphs.push_back(CffBox());
		COpenTypeSpec oOpenType;
		oOpenType.bCff2 = true;
		oOpenType.sCff2 = MakeCff2(std::vector<std::string>(nGlyphs)); // empty charstrings
		const std::string sFont = MakeOpenTypeCff(MakeCff(oSpec), (unsigned int)oSpec.arrGlyphs.size() + 1, oOpenType);
		const std::wstring wsName = L"cff2-glyphs-" + std::to_wstring(nGlyphs);
		const std::wstring wsFont = Path(wsName + L".otf");
		NSFile::CFileBinary oFile;
		ASSERT_TRUE(oFile.CreateFileW(wsFont));
		oFile.WriteFile((const BYTE*)sFont.data(), (DWORD)sFont.size());
		oFile.CloseFile();

		const std::wstring wsPdf = Path(wsName + L".pdf");
		std::unique_ptr<CPdfFile> pPdf = NewPdf();
		pPdf->CreatePdf();
		pPdf->NewPage();
		pPdf->put_Width(c_oA4.dWidthMM);
		pPdf->put_Height(c_oA4.dHeightMM);
		pPdf->put_FontPath(wsFont);
		pPdf->put_FontSize(12);
		pPdf->CommandDrawTextExCHAR(L'A', 1, 10, 10, 10, 10);
		ASSERT_EQ(0, pPdf->SaveToFile(wsPdf));

		BYTE* pData = nullptr;
		DWORD dwSize = 0;
		ASSERT_TRUE(NSFile::CFileBinary::ReadAllBytes(wsPdf, &pData, dwSize));
		const std::string sPdf((const char*)pData, dwSize);
		RELEASEARRAYOBJECTS(pData);
		EXPECT_NE(std::string::npos, sPdf.find("/CIDSet ")) << "the font is in the PDF";
		std::string sRaw = "none";
		EXPECT_EQ(nGlyphs, CidSet(sPdf, &sRaw).size());
		if (0 == nGlyphs)
			EXPECT_EQ(std::string::npos, sRaw.find_first_not_of("\r\n")) << "the CIDSet stream is empty";

		std::unique_ptr<CPdfFile> pRead = Load(wsPdf);
		EXPECT_EQ(1, pRead->GetPagesCount());
	}
}

// The subset of a TrueType font gets a cmap subtable of format 6, which keeps its
// length in 16 bits: room for 32762 entries. With more codes than that, the
// subtable holds the first 32762 and the PDF is written.
TEST_F(CPdfCffFontTest, TrueTypeFontWithMoreCodesThanItsCmapHolds)
{
	const std::string sFont = MakeTrueType(32763);
	const std::wstring wsFont = Path(L"truetype-codes.ttf");
	NSFile::CFileBinary oFile;
	ASSERT_TRUE(oFile.CreateFileW(wsFont));
	oFile.WriteFile((const BYTE*)sFont.data(), (DWORD)sFont.size());
	oFile.CloseFile();

	// glyph 0 always gets a code, so drawing glyphs 1 to n - 1 gives n codes
	for (unsigned int nCodes : { 32762u, 32763u })
	{
		SCOPED_TRACE(nCodes);
		const std::wstring wsPdf = Path(L"truetype-codes-" + std::to_wstring(nCodes) + L".pdf");
		std::unique_ptr<CPdfFile> pPdf = NewPdf();
		pPdf->CreatePdf();
		pPdf->NewPage();
		pPdf->put_Width(c_oA4.dWidthMM);
		pPdf->put_Height(c_oA4.dHeightMM);
		pPdf->put_FontPath(wsFont);
		pPdf->put_FontSize(12);
		for (unsigned int nGid = 1; nGid < nCodes; ++nGid)
		{
			unsigned int nUnicode = L'A' + nGid - 1;
			if (nUnicode >= 0xD800)
				nUnicode += 0x800;
			EXPECT_EQ(S_OK, pPdf->CommandDrawTextExCHAR(nUnicode, nGid, 10 + (nGid - 1) % 16 * 10, 10 + (nGid - 1) / 16 % 25 * 10, 10, 10));
		}
		ASSERT_EQ(0, pPdf->SaveToFile(wsPdf));

		BYTE* pData = nullptr;
		DWORD dwSize = 0;
		ASSERT_TRUE(NSFile::CFileBinary::ReadAllBytes(wsPdf, &pData, dwSize));
		const std::string sPdf((const char*)pData, dwSize);
		RELEASEARRAYOBJECTS(pData);
		const std::map<std::string, std::string> mapTables = FontTables(FontFile2(sPdf));
		ASSERT_EQ(1u, mapTables.count("cmap")) << "the TrueType subset is in the PDF";
		const std::string& sCmap = mapTables.at("cmap");
		ASSERT_EQ(12u + 10u + 2u * 32762u, sCmap.size());
		EXPECT_EQ(6u, GetU16(sCmap, 12));                 // format
		EXPECT_EQ(10u + 2u * 32762u, GetU16(sCmap, 14));  // subtable length
		EXPECT_EQ(32761u, GetU16(sCmap, 22 + 2 * 32761)) << "the last entry is the glyph of code 32761";

		std::unique_ptr<CPdfFile> pRead = Load(wsPdf);
		EXPECT_EQ(1, pRead->GetPagesCount());
	}
}

// Entries of length 0 in the table directory are left out of the TrueType subset.
// When they come before the tables, the subset still gets the checksum of each
// table it copies from the font, not the one the font's directory gives.
TEST_F(CPdfCffFontTest, TrueTypeFontWithEmptyTablesFirst)
{
	const unsigned int nEmpty = 3;
	const std::string sFont = MakeSfnt(FontTables(MakeTrueType(4)), nEmpty, 0x12345678);
	const std::wstring wsFont = Path(L"truetype-empty.ttf");
	NSFile::CFileBinary oFile;
	ASSERT_TRUE(oFile.CreateFileW(wsFont));
	oFile.WriteFile((const BYTE*)sFont.data(), (DWORD)sFont.size());
	oFile.CloseFile();

	const std::wstring wsPdf = Path(L"truetype-empty.pdf");
	std::unique_ptr<CPdfFile> pPdf = NewPdf();
	pPdf->CreatePdf();
	pPdf->NewPage();
	pPdf->put_Width(c_oA4.dWidthMM);
	pPdf->put_Height(c_oA4.dHeightMM);
	pPdf->put_FontPath(wsFont);
	pPdf->put_FontSize(12);
	for (unsigned int nGid = 1; nGid < 4; ++nGid)
		EXPECT_EQ(S_OK, pPdf->CommandDrawTextExCHAR(L'A' + nGid - 1, nGid, 10 + nGid * 10, 10, 10, 10));
	ASSERT_EQ(0, pPdf->SaveToFile(wsPdf));

	BYTE* pData = nullptr;
	DWORD dwSize = 0;
	ASSERT_TRUE(NSFile::CFileBinary::ReadAllBytes(wsPdf, &pData, dwSize));
	const std::string sPdf((const char*)pData, dwSize);
	RELEASEARRAYOBJECTS(pData);
	const std::string sSubset = FontFile2(sPdf);
	const std::map<std::string, std::string> mapTables = FontTables(sSubset);
	ASSERT_EQ(1u, mapTables.count("glyf")) << "the TrueType subset is in the PDF";

	const unsigned int nTables = GetU16(sSubset, 4);
	EXPECT_EQ(mapTables.size(), nTables);
	for (unsigned int i = 0; i < nTables; ++i)
	{
		const std::string sTag = sSubset.substr(12 + 16 * i, 4);
		SCOPED_TRACE(sTag);
		EXPECT_NE(0u, sSubset.compare(12 + 16 * i, 2, "zz")) << "an empty entry is in the subset";
		if ("cmap" == sTag || "glyf" == sTag || "loca" == sTag)
			continue; // built anew for the subset, with checksums of their own
		std::string sTable = mapTables.at(sTag);
		if ("head" == sTag && sTable.size() >= 12)
			sTable.replace(8, 4, 4, '\0'); // the checksum of 'head' leaves out checkSumAdjustment
		EXPECT_EQ(TableChecksum(sTable), GetU32(sSubset, 12 + 16 * i + 4));
	}

	std::unique_ptr<CPdfFile> pRead = Load(wsPdf);
	EXPECT_EQ(1, pRead->GetPagesCount());
}
