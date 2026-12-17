/*
 * (c) Copyright Ascensio System SIA 2010-2023
 *
 * This program is a free software product. You can redistribute it and/or
 * modify it under the terms of the GNU Affero General Public License (AGPL)
 * version 3 as published by the Free Software Foundation. In accordance with
 * Section 7(a) of the GNU AGPL its Section 15 shall be amended to the effect
 * that Ascensio System SIA expressly excludes the warranty of non-infringement
 * of any third-party rights.
 *
 * This program is distributed WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR  PURPOSE. For
 * details, see the GNU AGPL at: http://www.gnu.org/licenses/agpl-3.0.html
 *
 * The  interactive user interfaces in modified source and object code versions
 * of the Program must display Appropriate Legal Notices, as required under
 * Section 5 of the GNU AGPL version 3.
 *
 * All the Product's GUI elements, including illustrations and icon sets, as
 * well as technical writing content are licensed under the terms of the
 * Creative Commons Attribution-ShareAlike 4.0 International. See the License
 * terms at http://creativecommons.org/licenses/by-sa/4.0/legalcode
 *
 */

#include "gtest/gtest.h"
#include "../../DesktopEditor/common/File.h"
#include "../../DesktopEditor/common/Directory.h"
#include "../../DesktopEditor/fontengine/ApplicationFontsWorker.h"
#include "../../DesktopEditor/xmlsec/src/include/CertificateCommon.h"
#include "../../DesktopEditor/graphics/MetafileToGraphicsRenderer.h"
#include "../../DesktopEditor/raster/BgraFrame.h"
#include "../../DjVuFile/DjVu.h"
#include "../PdfFile.h"
#include "../PdfWriter.h"
#include "../../OfficeUtils/src/OfficeUtils.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

// GoogleTest only defines the HRESULT assertion macros on Windows
// (GTEST_OS_WINDOWS). The PdfFile API returns an HRESULT that is >= 0 on
// success on every platform, so provide the macros here so the suite compiles
// on Linux/macOS too.
#ifndef EXPECT_HRESULT_SUCCEEDED
#define EXPECT_HRESULT_SUCCEEDED(expr) EXPECT_GE((HRESULT)(expr), (HRESULT)0)
#define ASSERT_HRESULT_SUCCEEDED(expr) ASSERT_GE((HRESULT)(expr), (HRESULT)0)
#define EXPECT_HRESULT_FAILED(expr)    EXPECT_LT((HRESULT)(expr), (HRESULT)0)
#define ASSERT_HRESULT_FAILED(expr)    ASSERT_LT((HRESULT)(expr), (HRESULT)0)
#endif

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

// A new RSA certificate for signing; the caller releases it
static ICertificate* NewTestCertificate()
{
	std::map<std::wstring, std::wstring> mapProps;
	mapProps.insert(std::make_pair(L"email", L"test@euro-office.example"));
	return NSCertificate::GenerateByAlg("rsa2048", mapProps);
}

// Writes sPdf to wsFile and returns what VerifySign reports for its one
// signature field, or -1 if that fails
static int VerifyTestSignedPdf(NSFonts::IApplicationFonts* pFonts, const std::wstring& wsTempDir,
							   const std::string& sPdf, ICertificate* pCertificate)
{
	const std::wstring wsFile = wsTempDir + L"/signed-bytes.pdf";
	NSFile::CFileBinary oFile;
	if (!oFile.CreateFileW(wsFile))
		return -1;
	oFile.WriteFile((const BYTE*)sPdf.data(), (DWORD)sPdf.length());
	oFile.CloseFile();

	CPdfFile oPdf(pFonts);
	oPdf.SetTempDirectory(wsTempDir);
	if (!oPdf.LoadFromFile(wsFile))
		return -1;
	BYTE* pResult = oPdf.VerifySign(wsFile, pCertificate);
	if (!pResult)
		return -1;

	// length-prefixed little-endian ints: the total length, then (field, result) pairs
	auto ReadInt = [](const BYTE* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24); };
	int nLength = ReadInt(pResult);
	int nRes = (nLength == 12) ? ReadInt(pResult + 8) : -1;
	RELEASEARRAYOBJECTS(pResult);
	return nRes;
}

class CPdfFileTest : public testing::Test
{
protected:
	static CApplicationFontsWorker* oWorker;
	static NSFonts::IApplicationFonts* pApplicationFonts;
	static std::wstring wsTempDir;
	static std::wstring wsSrcFile;
	static std::wstring wsDstFile;

	static std::wstring strDirIn;
	static std::wstring strDirOut;
	static std::wstring strDiffs;

public:
	CPdfFile* pdfFile;

public:
	static void SetUpTestSuite()
	{
		oWorker = new CApplicationFontsWorker();

		oWorker->m_sDirectory = NSFile::GetProcessDirectory() + L"/fonts_cache";
		oWorker->m_bIsNeedThumbnails = false;

		if (!NSDirectory::Exists(oWorker->m_sDirectory))
			NSDirectory::CreateDirectory(oWorker->m_sDirectory);

		pApplicationFonts = oWorker->Check();

		wsTempDir = NSFile::GetProcessDirectory() + L"/pdftemp";
		wsSrcFile = NSFile::GetProcessDirectory() + L"/test.pdf";
		wsDstFile = NSFile::GetProcessDirectory() + L"/test2.pdf";

		strDirIn  = NSFile::GetProcessDirectory() + L"/resI";
		strDirOut = NSFile::GetProcessDirectory() + L"/resO";
		strDiffs  = NSFile::GetProcessDirectory() + L"/resD";

		if (NSDirectory::Exists(wsTempDir))
			NSDirectory::DeleteDirectory(wsTempDir);
		NSDirectory::CreateDirectory(wsTempDir);

		if (!NSDirectory::Exists(strDirOut))
			NSDirectory::CreateDirectory(strDirOut);
	}
	static void TearDownTestSuite()
	{
		RELEASEINTERFACE(pApplicationFonts);
		RELEASEOBJECT(oWorker);
	}

	void LoadFromFile(const std::wstring& _wsSrcFile = L"")
	{
		bool bResult = pdfFile->LoadFromFile(_wsSrcFile.empty() ? wsSrcFile : _wsSrcFile);
		if (!bResult)
		{
			std::wstring wsPassword = L"123456";
			bResult = pdfFile->LoadFromFile(_wsSrcFile.empty() ? wsSrcFile : _wsSrcFile, L"", wsPassword.c_str(), wsPassword.c_str());
		}

		ASSERT_TRUE(bResult);
	}
	void DrawSmth()
	{
		pdfFile->PathCommandStart();
		pdfFile->PathCommandMoveTo(10, 10);
		pdfFile->PathCommandLineTo(20, 20);
		pdfFile->PathCommandCurveTo(70, 30, 30, 20, 50, 50);
		pdfFile->PathCommandClose();
		pdfFile->put_BrushColor1(0xFF0000);
		pdfFile->put_PenColor(0x0000FF);
		pdfFile->put_PenSize(1);
		pdfFile->DrawPath(c_nStroke | c_nWindingFillMode);
		pdfFile->PathCommandEnd();
	}
	ICertificate* GetCertificate()
	{
		std::wstring wsCertificateFile = NSFile::GetProcessDirectory() + L"/pfx.pfx";
		std::wstring wsPrivateKeyFile  = L"";
		std::string sCertificateFilePassword = "123456";
		std::string sPrivateFilePassword = "";

		return NSCertificate::FromFiles(wsPrivateKeyFile, sPrivateFilePassword, wsCertificateFile, sCertificateFilePassword);
	}
	ICertificate* GenerateCertificateECDSA512()
	{
		std::map<std::wstring, std::wstring> properties;
		properties.insert(std::make_pair(L"DNS", L"8.8.8.8"));
		properties.insert(std::make_pair(L"email", L"sign@onlyoffice.com"));

		return NSCertificate::GenerateByAlg("ecdsa512", properties);
	}
	ICertificate* GenerateCertificateRSA2048()
	{
		std::map<std::wstring, std::wstring> properties;
		properties.insert(std::make_pair(L"DNS", L"8.8.8.8"));
		properties.insert(std::make_pair(L"email", L"sign@onlyoffice.com"));

		return NSCertificate::GenerateByAlg("rsa2048", properties);
	}

	virtual void SetUp() override
	{
		pdfFile = new CPdfFile(pApplicationFonts);
		pdfFile->SetTempDirectory(wsTempDir);
	}
	virtual void TearDown() override
	{
		RELEASEOBJECT(pdfFile);
	}
};

CApplicationFontsWorker* CPdfFileTest::oWorker = NULL;
NSFonts::IApplicationFonts* CPdfFileTest::pApplicationFonts = NULL;
std::wstring CPdfFileTest::wsTempDir;
std::wstring CPdfFileTest::wsSrcFile;
std::wstring CPdfFileTest::wsDstFile;
std::wstring CPdfFileTest::strDirIn;
std::wstring CPdfFileTest::strDirOut;
std::wstring CPdfFileTest::strDiffs;

TEST_F(CPdfFileTest, DjVuToPdf)
{
	GTEST_SKIP();

	CDjVuFile* pDjVu = new CDjVuFile(pApplicationFonts);
	pDjVu->LoadFromFile(NSFile::GetProcessDirectory() + L"/test.djvu");
	pDjVu->ConvertToPdf(wsDstFile);

	RELEASEOBJECT(pDjVu);
}

TEST_F(CPdfFileTest, GetMetaData)
{
	GTEST_SKIP();

	BYTE* pMetaData = NULL;
	DWORD nMetaLength = 0;

	if (pdfFile->GetMetaData(wsSrcFile, L"ONLYOFFICEFORM", &pMetaData, nMetaLength))
	{
		NSFile::CFileBinary oFile;
		if (oFile.CreateFileW(NSFile::GetProcessDirectory() + L"/ONLYOFFICEFORM.docxf"))
			oFile.WriteFile(pMetaData, nMetaLength);
		oFile.CloseFile();

		EXPECT_TRUE(pMetaData);
	}
	RELEASEARRAYOBJECTS(pMetaData);
}

TEST_F(CPdfFileTest, PdfType)
{
	GTEST_SKIP();

	NSFile::CFileBinary oFile;
	ASSERT_TRUE(oFile.OpenFile(wsSrcFile));

	int nSize = 4096;
	BYTE* pBuffer = new BYTE[nSize];
	if (!pBuffer)
	{
		oFile.CloseFile();
		return;
	}

	DWORD dwReadBytes = 0;
	oFile.ReadFile(pBuffer, nSize, dwReadBytes);
	oFile.CloseFile();

	char* pData = (char*)pBuffer;
	bool bPDF = false;
	for (int i = 0; i < nSize - 5; ++i)
	{
		int nPDF = strncmp(&pData[i], "%PDF-", 5);
		if (!nPDF)
		{
			bPDF = true;
			break;
		}
	}

	ASSERT_TRUE(bPDF);

	RELEASEARRAYOBJECTS(pBuffer);
}

TEST_F(CPdfFileTest, GetEmbeddedFont)
{
	GTEST_SKIP();

	LoadFromFile();

	std::wcout << pdfFile->GetEmbeddedFontPath(L"Symbol") << std::endl;
}

TEST_F(CPdfFileTest, ValidMetaData)
{
	GTEST_SKIP();

	LoadFromFile();

	std::cout << "ValidMetaData " << (pdfFile->ValidMetaData() ? "true" : "false") << std::endl;
}

TEST_F(CPdfFileTest, PdfBinToPng)
{
	GTEST_SKIP();

	NSFile::CFileBinary oFile;
	ASSERT_TRUE(oFile.OpenFile(NSFile::GetProcessDirectory() + L"/pdf.bin"));

	DWORD dwFileSize = oFile.GetFileSize();
	BYTE* pFileContent = new BYTE[dwFileSize];
	if (!pFileContent)
	{
		oFile.CloseFile();
		FAIL();
	}

	DWORD dwReaded = 0;
	EXPECT_TRUE(oFile.ReadFile(pFileContent, dwFileSize, dwReaded));
	oFile.CloseFile();

	NSOnlineOfficeBinToPdf::CMetafileToRenderterRaster imageWriter(NULL);
	imageWriter.SetApplication(pApplicationFonts);
	imageWriter.SetRasterFormat(4);
	imageWriter.SetFileName(NSFile::GetProcessDirectory() + L"/resPdfBinToPng.png");

	imageWriter.ConvertBuffer(pFileContent, dwFileSize);
}

TEST_F(CPdfFileTest, PdfFromBin)
{
	GTEST_SKIP();

	pdfFile->CreatePdf();
	EXPECT_HRESULT_SUCCEEDED(pdfFile->OnlineWordToPdfFromBinary(NSFile::GetProcessDirectory() + L"/pdf.bin", wsDstFile));
}

TEST_F(CPdfFileTest, PdfFromBase64)
{
	GTEST_SKIP();

	pdfFile->CreatePdf();
	EXPECT_HRESULT_SUCCEEDED(pdfFile->OnlineWordToPdf(NSFile::GetProcessDirectory() + L"/base64.txt", wsDstFile));
}

TEST_F(CPdfFileTest, PdfToPdf)
{
	GTEST_SKIP();

	LoadFromFile();
	pdfFile->CreatePdf();

	double dPageDpiX, dPageDpiY, dW, dH;
	for (int i = 0; i < pdfFile->GetPagesCount(); i++)
	{
		pdfFile->NewPage();

		pdfFile->GetPageInfo(i, &dW, &dH, &dPageDpiX, &dPageDpiY);
		pdfFile->put_Width( dW / dPageDpiX * 25.4);
		pdfFile->put_Height(dH / dPageDpiY * 25.4);

		pdfFile->DrawPageOnRenderer(pdfFile, i, NULL);
	}

	pdfFile->SaveToFile(wsDstFile);
}

TEST_F(CPdfFileTest, SetMetaData)
{
	GTEST_SKIP();

	pdfFile->CreatePdf();

	BYTE* pFileData = NULL;
	DWORD nFileSize;
	std::wstring sFile = NSFile::GetProcessDirectory() + L"/ONLYOFFICEFORM.docxf";
	EXPECT_TRUE(NSFile::CFileBinary::ReadAllBytes(sFile, &pFileData, nFileSize));
	pdfFile->AddMetaData(L"ONLYOFFICEFORM", pFileData, nFileSize);
	RELEASEARRAYOBJECTS(pFileData);

	EXPECT_HRESULT_SUCCEEDED(pdfFile->OnlineWordToPdfFromBinary(NSFile::GetProcessDirectory() + L"/pdf.bin", wsDstFile));
}

TEST_F(CPdfFileTest, ConvertToRaster)
{
	GTEST_SKIP();

	LoadFromFile();

	double dPageDpiX, dPageDpiY, dWidth, dHeight;
	int i = 0;
	//for (i = 0; i < pdfFile->GetPagesCount(); i++)
	{
		pdfFile->GetPageInfo(i, &dWidth, &dHeight, &dPageDpiX, &dPageDpiY);
		pdfFile->ConvertToRaster(i, NSFile::GetProcessDirectory() + L"/resO/res" + std::to_wstring(i) + L".png", 4, dWidth, dHeight, true, pdfFile->GetFontManager());
	}
}

TEST_F(CPdfFileTest, Base64ConvertToRaster)
{
	GTEST_SKIP();

	// reading and converting binary
	NSFile::CFileBinary oFile;
	ASSERT_TRUE(oFile.OpenFile(NSFile::GetProcessDirectory() + L"/base64.txt"));

	DWORD dwFileSize = oFile.GetFileSize();
	BYTE* pFileContent = new BYTE[dwFileSize];
	if (!pFileContent)
	{
		oFile.CloseFile();
		FAIL();
	}

	DWORD dwReaded;
	oFile.ReadFile(pFileContent, dwFileSize, dwReaded);
	oFile.CloseFile();

	int nBufferLen = NSBase64::Base64DecodeGetRequiredLength(dwFileSize);
	BYTE* pBuffer = new BYTE[nBufferLen];

	NSBase64::Base64Decode((const char*)pFileContent, dwFileSize, pBuffer, &nBufferLen);

	NSOnlineOfficeBinToPdf::CMetafileToRenderterRaster imageWriter(NULL);
	imageWriter.SetIsOnlyFirst(false);
	imageWriter.SetMediaDirectory(NSFile::GetProcessDirectory());
	imageWriter.SetApplication(pApplicationFonts);
	imageWriter.SetRasterFormat(4);
	imageWriter.SetFileName(NSFile::GetProcessDirectory() + L"/resO/res.png");

	imageWriter.ConvertBuffer(pBuffer, nBufferLen);
}

TEST_F(CPdfFileTest, BinConvertToRaster)
{
	GTEST_SKIP();

	// reading and converting binary
	NSFile::CFileBinary oFile;
	ASSERT_TRUE(oFile.OpenFile(NSFile::GetProcessDirectory() + L"/pdf.bin"));

	DWORD dwFileSize = oFile.GetFileSize();
	BYTE* pFileContent = new BYTE[dwFileSize];
	if (!pFileContent)
	{
		oFile.CloseFile();
		FAIL();
	}

	DWORD dwReaded;
	oFile.ReadFile(pFileContent, dwFileSize, dwReaded);
	oFile.CloseFile();

	NSOnlineOfficeBinToPdf::CMetafileToRenderterRaster imageWriter(NULL);
	imageWriter.SetIsOnlyFirst(true);
	imageWriter.SetMediaDirectory(NSFile::GetProcessDirectory());
	imageWriter.SetApplication(pApplicationFonts);
	imageWriter.SetRasterFormat(4);
	imageWriter.SetFileName(NSFile::GetProcessDirectory() + L"/resO/res.png");

	imageWriter.ConvertBuffer(pFileContent, dwFileSize);
}

TEST_F(CPdfFileTest, VerifySign)
{
	GTEST_SKIP();

	LoadFromFile();

	ICertificate* pCertificate = GetCertificate();
	ASSERT_TRUE(pCertificate);

	BYTE* pWidgets = pdfFile->VerifySign(wsSrcFile, pCertificate);
	EXPECT_TRUE(pWidgets);

	RELEASEARRAYOBJECTS(pWidgets);
	RELEASEOBJECT(pCertificate);
}

TEST_F(CPdfFileTest, VerifySignByteRange)
{
	const int nUnchanged  = PdfFile::signUnchanged;
	const int nVerified   = PdfFile::signVerified;
	const int nNotChecked = PdfFile::signNotChecked;
	const int nAppended   = PdfFile::signAppended;

	ICertificate* pSigner = NewTestCertificate();
	ICertificate* pOther  = NewTestCertificate();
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
	EXPECT_EQ(VerifyTestSignedPdf(pApplicationFonts, wsTempDir, oWhole.sData, pSigner), nUnchanged | nVerified);
	EXPECT_EQ(VerifyTestSignedPdf(pApplicationFonts, wsTempDir, oWhole.sData, pOther), nUnchanged);

	// a signed byte changed
	std::string sChanged = oWhole.sData;
	sChanged[sChanged.find("595 842")] = '4';
	EXPECT_EQ(VerifyTestSignedPdf(pApplicationFonts, wsTempDir, sChanged, pSigner), 0);

	// data added after signing: the signed bytes still match, the file does not
	EXPECT_EQ(VerifyTestSignedPdf(pApplicationFonts, wsTempDir, oWhole.sData + "% added after signing\n", pSigner), nVerified | nAppended);
	EXPECT_EQ(VerifyTestSignedPdf(pApplicationFonts, wsTempDir, oWhole.sData + "% added after signing\n", pOther), nAppended);

	// a correct signature over a range that leaves out more than /Contents
	CTestSignedPdf oNotFromStart = oBase;
	EXPECT_TRUE(SignByteRange(oNotFromStart, pSigner, 1, nGapStart - 1, nGapEnd, nSize - nGapEnd));
	EXPECT_EQ(VerifyTestSignedPdf(pApplicationFonts, wsTempDir, oNotFromStart.sData, pSigner), 0);

	CTestSignedPdf oWideGap = oBase;
	EXPECT_TRUE(SignByteRange(oWideGap, pSigner, 0, nGapStart, nGapEnd + 1, nSize - nGapEnd - 1));
	EXPECT_EQ(VerifyTestSignedPdf(pApplicationFonts, wsTempDir, oWideGap.sData, pSigner), 0);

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
		EXPECT_EQ(VerifyTestSignedPdf(pApplicationFonts, wsTempDir, oBad.sData, pSigner), 0) << "malformed ByteRange " << i;
	}

	// three numbers instead of four
	CTestSignedPdf oThree = oWhole;
	oThree.sData.replace(oThree.nByteRangePos + 33, 10, 10, ' ');
	EXPECT_EQ(VerifyTestSignedPdf(pApplicationFonts, wsTempDir, oThree.sData, pSigner), 0);

	// a signature type that signs something else than the bytes is not checked
	CTestSignedPdf oSha1 = MakeSignaturePdf("adbe.pkcs7.sha1");
	EXPECT_TRUE(SignByteRange(oSha1, pSigner, 0, oSha1.nGapStart, oSha1.nGapEnd, oSha1.sData.length() - oSha1.nGapEnd));
	EXPECT_EQ(VerifyTestSignedPdf(pApplicationFonts, wsTempDir, oSha1.sData, pSigner), nNotChecked);

	RELEASEOBJECT(pSigner);
	RELEASEOBJECT(pOther);
}

TEST_F(CPdfFileTest, SplitPdf)
{
	GTEST_SKIP();

	LoadFromFile();

	int nBufferLen = NULL;
	BYTE* pBuffer = NULL;
	NSFile::CFileBinary oFile;
	if (oFile.OpenFile(NSFile::GetProcessDirectory() + L"/base64.txt"))
	{
		DWORD dwFileSize = oFile.GetFileSize();
		BYTE* pFileContent = new BYTE[dwFileSize];
		if (!pFileContent)
		{
			oFile.CloseFile();
			FAIL();
		}

		DWORD dwReaded;
		EXPECT_TRUE(oFile.ReadFile(pFileContent, dwFileSize, dwReaded));

		nBufferLen = NSBase64::Base64DecodeGetRequiredLength(dwFileSize);
		pBuffer = new BYTE[nBufferLen];
		if (!pBuffer)
		{
			RELEASEARRAYOBJECTS(pFileContent);
			FAIL();
		}

		EXPECT_TRUE(NSBase64::Base64Decode((const char*)pFileContent, dwFileSize, pBuffer, &nBufferLen));
	}
	oFile.CloseFile();

	std::vector<int> arrPages = { 1 };
	BYTE* pFile = pdfFile->SplitPages(arrPages.data(), arrPages.size(), pBuffer, nBufferLen);
	ASSERT_TRUE(pFile != NULL);

	std::wstring wsSplitFile = NSFile::GetProcessDirectory() + L"/test_split.pdf";
	if (oFile.CreateFileW(wsSplitFile))
	{
		int nLength = pFile[0] | pFile[1] << 8 | pFile[2] << 16 | pFile[3] << 24;
		oFile.WriteFile(pFile + 4, nLength - 4);
	}
	oFile.CloseFile();

	RELEASEARRAYOBJECTS(pFile);
	RELEASEARRAYOBJECTS(pBuffer);
}

TEST_F(CPdfFileTest, MergePdf)
{
	GTEST_SKIP();

	LoadFromFile();

	ASSERT_TRUE(pdfFile->EditPdf(wsDstFile));

	std::wstring wsSplitFile = NSFile::GetProcessDirectory() + L"/test_split.pdf";
	pdfFile->MergePages(wsSplitFile, 0, L"");

	pdfFile->Close();
}

TEST_F(CPdfFileTest, RedactPdf)
{
	GTEST_SKIP();

	LoadFromFile();
	ASSERT_TRUE(pdfFile->EditPdf(wsDstFile));

	pdfFile->SetEditType(1);

	EXPECT_TRUE(pdfFile->EditPage(0));
	{
		DrawSmth();
	}

	pdfFile->Close();
}

TEST_F(CPdfFileTest, EditPdf)
{
	GTEST_SKIP();

	LoadFromFile();
	ASSERT_TRUE(pdfFile->EditPdf(wsDstFile));

	EXPECT_TRUE(pdfFile->EditPage(0));
	{
		DrawSmth();
		pdfFile->RotatePage(90);
	}

	pdfFile->DeletePage(1);

	pdfFile->AddPage(2);

	pdfFile->Close();
}

TEST_F(CPdfFileTest, EditPdfFromBase64)
{
	//GTEST_SKIP();

	NSFonts::NSApplicationFontStream::SetGlobalMemoryStorage(NSFonts::NSApplicationFontStream::CreateDefaultGlobalMemoryStorage());

	LoadFromFile();
	ASSERT_TRUE(pdfFile->EditPdf(wsDstFile));

	// reading and converting binary
	NSFile::CFileBinary oFile;
	ASSERT_TRUE(oFile.OpenFile(NSFile::GetProcessDirectory() + L"/base64.txt"));

	DWORD dwFileSize = oFile.GetFileSize();
	BYTE* pFileContent = new BYTE[dwFileSize];
	if (!pFileContent)
	{
		oFile.CloseFile();
		FAIL();
	}

	DWORD dwReaded;
	EXPECT_TRUE(oFile.ReadFile(pFileContent, dwFileSize, dwReaded));
	oFile.CloseFile();

	int nBufferLen = NSBase64::Base64DecodeGetRequiredLength(dwFileSize);
	BYTE* pBuffer = new BYTE[nBufferLen];
	if (!pBuffer)
	{
		RELEASEARRAYOBJECTS(pFileContent);
		FAIL();
	}

	EXPECT_TRUE(NSBase64::Base64Decode((const char*)pFileContent, dwFileSize, pBuffer, &nBufferLen));
	CConvertFromBinParams* pParams = new CConvertFromBinParams();
	pParams->m_sMediaDirectory = NSFile::GetProcessDirectory();
	pdfFile->AddToPdfFromBinary(pBuffer + 4, nBufferLen - 4, pParams);

	RELEASEOBJECT(pParams);
	RELEASEARRAYOBJECTS(pBuffer);
	RELEASEARRAYOBJECTS(pFileContent);

	pdfFile->Close();
}

TEST_F(CPdfFileTest, EditPdfFromBin)
{
	GTEST_SKIP();

	LoadFromFile();
	ASSERT_TRUE(pdfFile->EditPdf(wsDstFile));

	// reading binary
	NSFile::CFileBinary oFile;
	ASSERT_TRUE(oFile.OpenFile(NSFile::GetProcessDirectory() + L"/changes.bin"));

	DWORD dwFileSize = oFile.GetFileSize();
	BYTE* pFileContent = new BYTE[dwFileSize];
	if (!pFileContent)
	{
		oFile.CloseFile();
		FAIL();
	}

	DWORD dwReaded;
	EXPECT_TRUE(oFile.ReadFile(pFileContent, dwFileSize, dwReaded));
	oFile.CloseFile();

	CConvertFromBinParams* pParams = new CConvertFromBinParams();
	pParams->m_sMediaDirectory = NSFile::GetProcessDirectory();
	pdfFile->AddToPdfFromBinary(pFileContent + 4, dwReaded - 4, pParams);

	RELEASEOBJECT(pParams);
	RELEASEARRAYOBJECTS(pFileContent);

	pdfFile->Close();
}

bool ParseByteRange(const BYTE* pData, DWORD dwLength, DWORD outRange[4])
{
	const BYTE pPattern[] = "ByteRange";
	const size_t nPatternLen = 9;

	const BYTE* it = std::find_end(pData, pData + dwLength, pPattern, pPattern + nPatternLen);
	if (it == pData + dwLength)
		return false;

	it += nPatternLen;

	while (it < pData + dwLength && *it != '[')
	{
		if (*it != ' ' && *it != '\t' && *it != '\r' && *it != '\n')
			return false;
		++it;
	}
	if (it >= pData + dwLength)
		return false;

	++it;

	for (int i = 0; i < 4; ++i)
	{
		while (it < pData + dwLength && (*it == ' ' || *it == '\t'))
			++it;
		if (it >= pData + dwLength)
			return false;

		if (*it < '0' || *it > '9')
			return false;

		DWORD nValue = 0;
		while (it < pData + dwLength && *it >= '0' && *it <= '9')
		{
			nValue = nValue * 10 + (*it - '0');
			++it;
		}
		outRange[i] = nValue;
	}

	while (it < pData + dwLength && (*it == ' ' || *it == '\t'))
		++it;
	if (it >= pData + dwLength || *it != ']')
		return false;

	return true;
}

TEST_F(CPdfFileTest, EditPdfSign)
{
	GTEST_SKIP();

	LoadFromFile();
	ASSERT_TRUE(pdfFile->EditPdf(wsDstFile));

	EXPECT_TRUE(pdfFile->EditPage(0));
	{
		pdfFile->Sign(10, 10, 100, 100, NSFile::GetProcessDirectory() + L"/test.jpeg");
		pdfFile->Sign(10, 150, 100, 100, NSFile::GetProcessDirectory() + L"/test.jpeg");
		pdfFile->Sign(10, 300, 100, 100, NSFile::GetProcessDirectory() + L"/test.jpeg");
	}

	// For a digital signature, it is important to first pdfFile->EditClose, in other cases pdfFile->Close() will do the same
	pdfFile->EditClose();

	// EditPdf & EditClose || CreatePdf & SaveToFile
	// And only after preparing the data for signing, we sign and record the signature
	for (int i = 0; i < 3; ++i)
	{
		pdfFile->PrepareSignature(wsDstFile);

		ICertificate* pCertificate = GetCertificate();
		ASSERT_TRUE(pCertificate);

		BYTE* pDataFile = NULL;
		DWORD dwDataLength = 0;

		NSFile::CFileBinary::ReadAllBytes(wsDstFile, &pDataFile, dwDataLength);

		DWORD aByteRange[4] = {0};
		ASSERT_TRUE(ParseByteRange(pDataFile, dwDataLength, aByteRange));
		ASSERT_TRUE(aByteRange[0] + aByteRange[1] <= dwDataLength);
		ASSERT_TRUE(aByteRange[2] + aByteRange[3] <= dwDataLength);

		DWORD dwDataSignLength = aByteRange[1] + aByteRange[3];
		BYTE* pDataToSign = new BYTE[dwDataSignLength];
		memcpy(pDataToSign, pDataFile + aByteRange[0], aByteRange[1]);
		memcpy(pDataToSign + aByteRange[1], pDataFile + aByteRange[2], aByteRange[3]);

		RELEASEARRAYOBJECTS(pDataFile);

		BYTE* pDatatoWrite = NULL;
		unsigned int dwLenDatatoWrite = 0;
		pCertificate->SignPKCS7(pDataToSign, dwDataSignLength, pDatatoWrite, dwLenDatatoWrite);
		RELEASEARRAYOBJECTS(pDataToSign);

		// FinalizeSignature is required - it will either fill in the data or make the signature empty
		pdfFile->FinalizeSignature(pDatatoWrite, dwLenDatatoWrite);

		RELEASEARRAYOBJECTS(pDatatoWrite);
		RELEASEOBJECT(pCertificate);
	}

	pdfFile->Close();
}

TEST_F(CPdfFileTest, PrintPdf)
{
	GTEST_SKIP();

	LoadFromFile(wsDstFile);

	int nPages = pdfFile->GetPagesCount();
	std::vector<bool> arrPages;
	for (int i = 0; i < nPages; ++i)
		arrPages.push_back(false);
	arrPages[0] = true;

	ASSERT_TRUE(pdfFile->PrintPages(arrPages, 2));

	pdfFile->SaveToFile(NSFile::GetProcessDirectory() + L"/test3.pdf");
	pdfFile->Close();
}

TEST_F(CPdfFileTest, ChangePasswordToEmpty)
{
	GTEST_SKIP();

	LoadFromFile();
	EXPECT_HRESULT_SUCCEEDED(pdfFile->ChangePassword(wsDstFile));
}

TEST_F(CPdfFileTest, ChangePasswordToPassword)
{
	GTEST_SKIP();

	LoadFromFile();
	EXPECT_HRESULT_SUCCEEDED(pdfFile->ChangePassword(wsDstFile, L"123456"));
}

TEST_F(CPdfFileTest, ImgDiff)
{
	GTEST_SKIP();

	if (NSDirectory::Exists(strDirIn))
		NSDirectory::DeleteDirectory(strDirIn);
	NSDirectory::CreateDirectory(strDirIn);
	if (NSDirectory::Exists(strDirOut))
		NSDirectory::DeleteDirectory(strDirOut);
	NSDirectory::CreateDirectory(strDirOut);
	if (NSDirectory::Exists(strDiffs))
		NSDirectory::DeleteDirectory(strDiffs);
	NSDirectory::CreateDirectory(strDiffs);

	LoadFromFile();

	int nCountInPages = pdfFile->GetPagesCount();
	for (int nPage = 0; nPage < nCountInPages; ++nPage)
	{
		std::wstring sPageI = strDirIn + L"/res" + std::to_wstring(nPage) + L".png";
		std::wstring sPageO = strDirOut + L"/res" + std::to_wstring(nPage) + L".png";
		std::wstring sPageDiff = strDiffs + L"/res" + std::to_wstring(nPage) + L".png";

		CBgraFrame frameI;
		frameI.OpenFile(sPageI);

		CBgraFrame frameO;
		frameO.OpenFile(sPageO);

		int nW_I = frameI.get_Width();
		int nH_I = frameI.get_Height();

		int nW_O = frameO.get_Width();
		int nH_O = frameO.get_Height();

		if (nW_I != nW_O || nH_I != nH_O)
		{
			if (!NSDirectory::Exists(strDiffs))
				NSDirectory::CreateDirectories(CorrectPathW(strDiffs));

			std::wstring sFilePagesDiff = sPageDiff;
			NSFile::CFileBinary oFile;
			oFile.CreateFileW(sPageDiff);
			oFile.WriteStringUTF8(L"sizes!");
			oFile.CloseFile();
			continue;
		}

		BYTE* pDataI = frameI.get_Data();
		BYTE* pDataO = frameO.get_Data();
		size_t sizeMemory = 4 * nW_I * nH_I;

		if (0 == memcmp(pDataI, pDataO, sizeMemory))
			continue;

		int nEpsilonEps = 3;
		int nEpsilonNatural = 5;

		int nDivExist = 0;
		for (int indexPixH = 0; indexPixH < nH_I; indexPixH++)
		{
			for (int indexPixW = 0; indexPixW < nW_I; indexPixW++)
			{
				if (pDataI[0] != pDataO[0] || pDataI[1] != pDataO[1] || pDataI[2] != pDataO[2])
				{
					// test epsilon natural
					if ((abs(pDataI[0] - pDataO[0]) < nEpsilonNatural) &&
							(abs(pDataI[1] - pDataO[1]) < nEpsilonNatural) &&
							(abs(pDataI[2] - pDataO[2]) < nEpsilonNatural))
					{
						pDataI += 4;
						pDataO += 4;
						continue;
					}

					// test epsilon left, right, top, bottom
					int nEpsUp = nEpsilonEps;
					if (indexPixH > 0)
					{
						BYTE* pByteI = frameI.get_Data() + 4 * (indexPixH - 1) * nW_I + 4 * indexPixW;

						if ((abs(pByteI[0] - pDataO[0]) < nEpsilonEps) &&
								(abs(pByteI[1] - pDataO[1]) < nEpsilonEps) &&
								(abs(pByteI[2] - pDataO[2]) < nEpsilonEps))
						{
							nEpsUp = nEpsilonEps - 1;
						}
					}

					int nEpsDown = nEpsilonEps;
					if (indexPixH < (nH_I - 1))
					{
						BYTE* pByteI = frameI.get_Data() + 4 * (indexPixH + 1) * nW_I + 4 * indexPixW;

						if ((abs(pByteI[0] - pDataO[0]) < nEpsilonEps) &&
								(abs(pByteI[1] - pDataO[1]) < nEpsilonEps) &&
								(abs(pByteI[2] - pDataO[2]) < nEpsilonEps))
						{
							nEpsDown = nEpsilonEps - 1;
						}
					}

					int nEpsLeft = nEpsilonEps;
					if (indexPixW > 0)
					{
						BYTE* pByteI = pDataI - 4;

						if ((abs(pByteI[0] - pDataO[0]) < nEpsilonEps) &&
								(abs(pByteI[1] - pDataO[1]) < nEpsilonEps) &&
								(abs(pByteI[2] - pDataO[2]) < nEpsilonEps))
						{
							nEpsLeft = nEpsilonEps - 1;
						}
					}

					int nEpsRight = nEpsilonEps;
					if (indexPixW < (nW_I - 1))
					{
						BYTE* pByteI = pDataI + 4;

						if ((abs(pByteI[0] - pDataO[0]) < nEpsilonEps) &&
								(abs(pByteI[1] - pDataO[1]) < nEpsilonEps) &&
								(abs(pByteI[2] - pDataO[2]) < nEpsilonEps))
						{
							nEpsRight = nEpsilonEps - 1;
						}
					}

					if ((nEpsLeft < nEpsilonEps) ||
							(nEpsRight < nEpsilonEps) ||
							(nEpsUp < nEpsilonEps) ||
							(nEpsDown < nEpsilonEps))
					{
						pDataI += 4;
						pDataO += 4;
						continue;
					}

					++nDivExist;

					if (pDataO[0] == 0x00 && pDataO[1] == 0x00 && pDataO[2] == 0xFF)
					{
						pDataO[0] = 0xFF;
						pDataO[1] = 0x00;
						pDataO[2] = 0x00;
					}
					else
					{
						pDataO[0] = 0x00;
						pDataO[1] = 0x00;
						pDataO[2] = 0xFF;
					}
				}
				pDataI += 4;
				pDataO += 4;
			}
		}

		if (nDivExist > 7)
		{
			if (!NSDirectory::Exists(strDiffs))
				NSDirectory::CreateDirectories(CorrectPathW(strDiffs));

			CBgraFrame frameOSrc;
			frameOSrc.OpenFile(sPageO);

			BYTE* pData1 = frameI.get_Data();
			BYTE* pData2 = frameOSrc.get_Data();
			BYTE* pData3 = frameO.get_Data();

			int nRowW = 4 * nW_I;
			BYTE* pDataAll = new BYTE[3 * nRowW * nH_I];
			BYTE* pDataAllSrc = pDataAll;
			for (int j = 0; j < nH_I; j++)
			{
				memcpy(pDataAll, pData1, nRowW);
				pDataAll += nRowW;
				pData1 += nRowW;

				memcpy(pDataAll, pData2, nRowW);
				pDataAll += nRowW;
				pData2 += nRowW;

				memcpy(pDataAll, pData3, nRowW);
				pDataAll += nRowW;
				pData3 += nRowW;
			}

			CBgraFrame oFrameAll;
			oFrameAll.put_Data(pDataAllSrc);
			oFrameAll.put_Width(3 * nW_I);
			oFrameAll.put_Height(nH_I);
			oFrameAll.put_Stride(-3 * nRowW);
			oFrameAll.SaveFile(sPageDiff, 4);
		}
	}
}

// Covers the redaction early-return in CPdfWriter::DrawText (#224). Text that
// lands inside a redaction area returns before CRendererTextCommand takes
// ownership of the buffer, so DrawText has to free it. This case drives that
// path and checks it succeeds; it does not measure the heap.
TEST_F(CPdfFileTest, DrawTextInsideRedaction)
{
	ASSERT_NE(pApplicationFonts, nullptr);

	CPdfWriter writer(pApplicationFonts, false, nullptr, true, wsTempDir);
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

	const std::wstring wsPdf = wsTempDir + L"/glyphs.pdf";
	pdfFile->CreatePdf();
	pdfFile->NewPage();
	pdfFile->put_Width(210.0);
	pdfFile->put_Height(297.0);
	pdfFile->put_FontPath(wsFont);
	pdfFile->put_FontSize(12);
	// The test font has 5 glyphs: 1 is in it, 4000 is not.
	EXPECT_EQ(S_OK, pdfFile->CommandDrawTextExCHAR(L'A', 1, 10, 10, 10, 10));
	EXPECT_EQ(S_OK, pdfFile->CommandDrawTextExCHAR(L'B', 4000, 20, 10, 10, 10));
	ASSERT_EQ(0, pdfFile->SaveToFile(wsPdf));

	CPdfFile oRead(pApplicationFonts);
	oRead.SetTempDirectory(wsTempDir);
	ASSERT_TRUE(oRead.LoadFromFile(wsPdf));
	EXPECT_EQ(1, oRead.GetPagesCount());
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

	// Size of the pages the font cases draw on, in mm
	struct CffTestPage
	{
		double dWidthMM;
		double dHeightMM;
	};
	const CffTestPage c_oA4 = { 210.0, 297.0 };
}


class CPdfCffFontTest : public CPdfFileTest
{
protected:
	// Each case writes its fonts and PDFs into a folder of its own, kept when the case fails
	void SetUp() override
	{
		CPdfFileTest::SetUp();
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
		CPdfFileTest::TearDown();
	}

	std::wstring Path(const std::wstring& wsName) { return m_wsDir + L"/" + wsName; }

	std::unique_ptr<CPdfFile> NewPdf()
	{
		std::unique_ptr<CPdfFile> pPdf(new CPdfFile(pApplicationFonts));
		const std::wstring wsTemp = Path(L"temp");
		NSDirectory::CreateDirectory(wsTemp);
		pPdf->SetTempDirectory(wsTemp);
		return pPdf;
	}

	std::unique_ptr<CPdfFile> Load(const std::wstring& wsPath)
	{
		std::unique_ptr<CPdfFile> pPdf = NewPdf();
		EXPECT_TRUE(pPdf->LoadFromFile(wsPath)) << U_TO_UTF8(wsPath);
		return pPdf;
	}

	std::wstring m_wsDir;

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
