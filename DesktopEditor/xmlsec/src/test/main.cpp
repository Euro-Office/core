/*
 * SPDX-FileCopyrightText: Euro-Office contributors
 * Modified by Euro-Office contributors, see MODIFICATIONS.txt
 */

#include <cstdio>
#include "../../../common/File.h"
#include "../include/CertificateCommon.h"
#include "../include/OOXMLSigner.h"
#include "../include/OOXMLVerifier.h"

#ifdef _WIN32
//#define USE_MS_CRYPTO
#endif

#define USE_SIGN
#define USE_VERIFY
#define USE_VERIFY_LEGACY
#define USE_VERIFY_PKCS7

// Signs some data as a detached PKCS#7 signature, the way PDF signatures are
// made, and checks what VerifyPKCS7 reports for it. Bit 0 means the data is
// unchanged, bit 1 that the signer is trusted. Returns 0 on success.
static int CheckVerifyPKCS7()
{
	int nResult = 0;

	ICertificate* pSigner = NSCertificate::GenerateByAlg("rsa2048");
	ICertificate* pOther = NSCertificate::GenerateByAlg("rsa2048");
	if (!pSigner || !pOther)
	{
		printf("PKCS7: could not generate certificates\n");
		RELEASEOBJECT(pSigner);
		RELEASEOBJECT(pOther);
		return 1;
	}

	std::string sData = "%PDF-1.7 signed byte range /MediaBox [0 0 595 842]";

	unsigned char* pSign = NULL;
	unsigned int nSignLen = 0;
	if (!pSigner->SignPKCS7((unsigned char*)sData.c_str(), (unsigned int)sData.length(), pSign, nSignLen) || !pSign)
	{
		printf("PKCS7: signing failed\n");
		RELEASEOBJECT(pSigner);
		RELEASEOBJECT(pOther);
		return 1;
	}

	// the data as signed: unchanged and trusted
	int nRes = pSigner->VerifyPKCS7(pSign, nSignLen, (unsigned char*)sData.c_str(), (unsigned int)sData.length());
	printf("PKCS7: unchanged data -> %d\n", nRes);
	if (nRes != 3)
		nResult = 1;

	// one byte changed: must not be reported as unchanged
	std::string sChanged = sData;
	sChanged[sChanged.find("MediaBox")] = 'm';
	nRes = pSigner->VerifyPKCS7(pSign, nSignLen, (unsigned char*)sChanged.c_str(), (unsigned int)sChanged.length());
	printf("PKCS7: changed data -> %d\n", nRes);
	if (nRes & 1)
		nResult = 1;

	// checked against another certificate: unchanged, but not trusted
	nRes = pOther->VerifyPKCS7(pSign, nSignLen, (unsigned char*)sData.c_str(), (unsigned int)sData.length());
	printf("PKCS7: unchanged data, other certificate -> %d\n", nRes);
	if (nRes != 1)
		nResult = 1;

	// changed and checked against another certificate: nothing holds
	nRes = pOther->VerifyPKCS7(pSign, nSignLen, (unsigned char*)sChanged.c_str(), (unsigned int)sChanged.length());
	printf("PKCS7: changed data, other certificate -> %d\n", nRes);
	if (nRes != 0)
		nResult = 1;

	RELEASEARRAYOBJECTS(pSign);
	RELEASEOBJECT(pSigner);
	RELEASEOBJECT(pOther);
	return nResult;
}

// Generated certificates get a random serial number. Each one must read back
// from its own encoding through OpenSSL, which generated it and rejects a
// serial that is not in the shortest DER form. Returns 0 on success.
static int CheckGeneratedCertificatesReadBack()
{
	// one random serial in 512 used to make an unreadable certificate:
	// 4096 tries miss that with a chance of about 3 in 10000
	const int nCount = 4096;
	int nUnreadable = 0;
	for (int i = 0; i < nCount; ++i)
	{
		ICertificate* pCertificate = NSCertificate::GenerateByAlg("ed25519");
		if (!pCertificate)
		{
			printf("Generate: could not generate a certificate\n");
			return 1;
		}

		ICertificate* pRead = NSCertificate::CreateInstance(CERTIFICATE_ENGINE_TYPE_OPENSSL);
		if (!pRead || !pRead->LoadFromBase64Data(pCertificate->GetCertificateBase64()))
			++nUnreadable;

		RELEASEOBJECT(pRead);
		RELEASEOBJECT(pCertificate);
	}

	printf("Generate: %d of %d certificates do not read back\n", nUnreadable, nCount);
	return (0 == nUnreadable) ? 0 : 1;
}

int main()
{
	// Sample files (file.docx, keys/) are expected in the current working
	// directory - CMake copies them next to the built binary in
	// ${EO_CORE_OUTPUT_DIR}, so just run xmlsec_test from there.
	//ICertificate* pCertificate = NSCertificate::FromFiles(L"keys/key.key", "", L"keys/cert.crt", "");

	std::map<std::wstring, std::wstring> properties;
	properties.insert(std::make_pair(L"email", L"sign@onlyoffice.com"));
	properties.insert(std::make_pair(L"phone", L"+00000000000"));
	std::wstring sNameTest = L"NameTest";
	std::wstring sValueTest = L"ValueTest";
	properties.insert(std::make_pair(sNameTest, sValueTest));

	//ICertificate* pCertificate = NSCertificate::GenerateByAlg("rsa2048", properties);
	ICertificate* pCertificate = NSCertificate::GenerateByAlg("ed25519", properties);

	unsigned char* pSignData = NULL;
	unsigned int nSignDataLen = 0;
	std::string sSignData = "Hello world!";
	//bool bRes = pCertificate->SignPKCS7((unsigned char*)sSignData.c_str(), (unsigned int)sSignData.length(), pSignData, nSignDataLen);
	bool bRes = pCertificate->Sign((unsigned char*)sSignData.c_str(), (unsigned int)sSignData.length(), pSignData, nSignDataLen);

	RELEASEARRAYOBJECTS(pSignData);

	BYTE* pDataDst = NULL;
	unsigned long nLenDst = 0;
	int nResult = 0;

#ifdef USE_SIGN
#if 0
	COOXMLSigner oSigner(L"file", pCertificate);
	oSigner.Sign(pDataDst, nLenDst);
#else
	BYTE* pDataSrc = NULL;
	unsigned long nLenSrc = 0;
	NSFile::CFileBinary::ReadAllBytes(L"file.docx", &pDataSrc, nLenSrc);

	COOXMLSigner oSigner(pDataSrc, nLenSrc, pCertificate);
	oSigner.Sign(pDataDst, nLenDst);
	RELEASEARRAYOBJECTS(pDataSrc);

	NSFile::CFileBinary oFileDst;
	oFileDst.CreateFileW(L"file2.docx");
	oFileDst.WriteFile(pDataDst, nLenDst);
	oFileDst.CloseFile();
#endif
#endif

#ifdef USE_VERIFY
#if 1
	// Verify the signed bytes produced by USE_SIGN above directly (the
	// CZipFolderMemory-backed constructor), rather than reading back a
	// "file" path from disk via the other constructor - that one expects an
	// already-extracted OOXML package folder, which nothing here produces,
	// so it always silently found zero signatures.
	COOXMLVerifier oVerifier(pDataDst, nLenDst);
	int nCount = oVerifier.GetSignatureCount();
	printf("Verify: found %d signature(s)\n", nCount);
	if (nCount == 0)
		nResult = 1;

	for (int i = 0; i < nCount; i++)
	{
		COOXMLSignature* pSign = oVerifier.GetSignature(i);
		pSign->Check();
		int nValid = pSign->GetValid();
		printf("Verify: signature %d -> %s (code %d)\n", i,
			(nValid == OOXML_SIGNATURE_VALID) ? "VALID" : "INVALID", nValid);
		if (nValid != OOXML_SIGNATURE_VALID)
			nResult = 1;
	}
#endif
#endif

#ifdef USE_VERIFY_LEGACY
	// Separate from the same-build round trip above: verifies
	// legacy-signed.docx, a document signed by upstream ONLYOFFICE Desktop
	// Editors under an old OpenSSL version, committed as a permanent
	// regression fixture proving documents signed before the 1.1.1w -> 4.0.1
	// migration still verify.
	{
		BYTE* pLegacyData = NULL;
		unsigned long nLegacyLen = 0;
		NSFile::CFileBinary::ReadAllBytes(L"legacy-signed.docx", &pLegacyData, nLegacyLen);

		COOXMLVerifier oLegacyVerifier(pLegacyData, nLegacyLen);
		int nLegacyCount = oLegacyVerifier.GetSignatureCount();
		printf("Legacy verify: found %d signature(s)\n", nLegacyCount);
		if (nLegacyCount == 0)
			nResult = 1;

		for (int i = 0; i < nLegacyCount; i++)
		{
			COOXMLSignature* pSign = oLegacyVerifier.GetSignature(i);
			pSign->Check();
			int nValid = pSign->GetValid();
			printf("Legacy verify: signature %d -> %s (code %d)\n", i,
				(nValid == OOXML_SIGNATURE_VALID) ? "VALID" : "INVALID", nValid);
			if (nValid != OOXML_SIGNATURE_VALID)
				nResult = 1;
		}
		RELEASEARRAYOBJECTS(pLegacyData);
	}
#endif

#ifdef USE_VERIFY_PKCS7
	if (CheckVerifyPKCS7() != 0)
		nResult = 1;
#endif

	if (CheckGeneratedCertificatesReadBack() != 0)
		nResult = 1;

	RELEASEARRAYOBJECTS(pDataDst);

	delete pCertificate;
	return nResult;
}
