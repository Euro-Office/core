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
#include "stdint.h"
#include "./UnicodeConverter.h"

#include "unicode/utypes.h"
#include "unicode/ustring.h"
#include "unicode/ucnv.h"     /* C   Converter API    */
#include "unicode/usprep.h"

#include <vector>

#if !defined (_WIN32) && !defined (_WIN64)
#if defined (_LINUX) && !defined(__ANDROID__) && !defined(_IOS) && !defined(_MAC)
#define USE_ICONV
#include "iconv.h"
#endif
#else
#include <windows.h>
#endif

#ifndef TRUE
#define TRUE 1
#endif

#ifndef FALSE
#define FALSE 0
#endif

std::string g_overrideIcuDataPath = "";

namespace NSUnicodeConverter
{
	// Last resort when a code page cannot be converted: each byte becomes the
	// character with that value (0..255, not sign-extended)
	static std::wstring WidenBytes(const char* sInput, unsigned int nInputLen)
	{
		std::wstring sRes;
		sRes.reserve(nInputLen);
		for (unsigned int i = 0; i < nInputLen; ++i)
			sRes.push_back((wchar_t)(unsigned char)sInput[i]);
		return sRes;
	}

	class CUnicodeConverter_Private
	{
	public:
		CUnicodeConverter_Private()
		{
#if 0
			std::wstring sDumpPath = NSFile::GetProcessDirectory() + L"/codepages.txt";
			NSFile::CFileBinary oFile;
			oFile.CreateFileW(sDumpPath);

			int32_t count = ucnv_countAvailable();

			for (int i = 0; i < count; ++i)
			{
				std::string sCodePage = ucnv_getAvailableName(i);

				UErrorCode _error = U_ZERO_ERROR;
				int nCountAliases = ucnv_countAliases(sCodePage.c_str(), &_error);

				char** palices = new char*[nCountAliases];
				ucnv_getAliases(sCodePage.c_str(), (const char**)palices, &_error);

				oFile.WriteStringUTF8(L"-----------------------------\r\n");
				oFile.WriteFile((BYTE*)sCodePage.c_str(), sCodePage.length());
				oFile.WriteStringUTF8(L"\r\n");

				for (int j = 0; j < nCountAliases; ++j)
				{
					oFile.WriteFile((BYTE*)palices[j], strlen(palices[j]));
					oFile.WriteStringUTF8(L"\r\n");
				}
			}

			oFile.CloseFile();
#endif
		}
		~CUnicodeConverter_Private()
		{
		}

		std::string SASLprepToUtf8(const wchar_t* sInput, const unsigned int& nInputLen)
		{
#ifndef DISABLE_ICU
			std::string sRes;
			UErrorCode status = U_ZERO_ERROR;

			int32_t nUCharCapacity = (int32_t)nInputLen;// UTF-16 uses 2 code-points per char
			if (sizeof(wchar_t) > 2)
				nUCharCapacity *= 2;

			UChar* pUChar = new UChar[(uint32_t)nUCharCapacity * sizeof(UChar)];
			if (pUChar)
			{
				const UChar* pUCharStart = pUChar;
				int32_t nUCharLength = 0;

				// Invalid code points (lone surrogates, above U+10FFFF) become U+FFFD instead of failing
				if (sizeof(wchar_t) == 4)
					u_strFromUTF32WithSub(pUChar, nUCharCapacity, &nUCharLength, (const UChar32*)sInput, (int32_t)nInputLen, 0xFFFD, nullptr, &status);
				else
					u_strFromWCS(pUChar, nUCharCapacity, &nUCharLength, sInput, (int32_t)nInputLen, &status);
				if (U_SUCCESS(status))
				{
					auto toUtf8 = [](const UChar* pText, int32_t nLength)
					{
						std::string sUtf8((size_t)nLength * 3, '\0');
						int32_t nUtf8Length = 0;
						UErrorCode utf8Status = U_ZERO_ERROR;
						u_strToUTF8WithSub(&sUtf8[0], (int32_t)sUtf8.size(), &nUtf8Length, pText, nLength, 0xFFFD, nullptr, &utf8Status);
						sUtf8.resize(U_SUCCESS(utf8Status) ? (size_t)nUtf8Length : 0);
						return sUtf8;
					};

					UStringPrepProfile *profile = usprep_openByType(USPREP_RFC4013_SASLPREP, &status);
					if (U_SUCCESS(status))
					{
						// Allow code points unassigned in Unicode 3.2 (as for queries), so text with emoji is prepared instead of rejected
						UParseError parseError;
						std::vector<UChar> prepared((size_t)nUCharLength * 3 + 1);
						int32_t nPreparedLength = usprep_prepare(profile, pUCharStart, nUCharLength, prepared.data(), (int32_t)prepared.size(), USPREP_ALLOW_UNASSIGNED, &parseError, &status);
						if (U_BUFFER_OVERFLOW_ERROR == status)
						{
							status = U_ZERO_ERROR;
							prepared.resize((size_t)nPreparedLength);
							nPreparedLength = usprep_prepare(profile, pUCharStart, nUCharLength, prepared.data(), nPreparedLength, USPREP_ALLOW_UNASSIGNED, &parseError, &status);
						}
						if (U_SUCCESS(status))
							sRes = toUtf8(prepared.data(), nPreparedLength);
						usprep_close(profile);
					}

					// Text SASLprep rejects (e.g. control characters) or maps entirely to
					// nothing (e.g. a soft hyphen) is used as it is
					if (sRes.empty())
						sRes = toUtf8(pUCharStart, nUCharLength);
				}
				delete []pUChar;
			}
			return sRes;
#else
			std::wstring strInput(sInput, nInputLen);
			std::string sRes(strInput.begin(), strInput.end());
			return sRes;
#endif
		}

		static std::string fromUnicode(const wchar_t* sInput, const unsigned int& nInputLen, const char* converterName)
		{
			std::string sRes = "";
			UErrorCode status = U_ZERO_ERROR;
			UConverter* conv = ucnv_open(converterName, &status);
			if (U_SUCCESS(status))
			{
				int32_t nUCharCapacity = (int32_t)nInputLen;// UTF-16 uses 2 code-points per char
				if (sizeof(wchar_t) > 2)
					nUCharCapacity *= 2;

				UChar* pUChar = (UChar*)malloc((uint32_t)nUCharCapacity * sizeof(UChar));
				if (pUChar)
				{
					const UChar* pUCharStart = pUChar;
					int32_t nUCharLength = 0;

					u_strFromWCS(pUChar, nUCharCapacity, &nUCharLength, sInput, (int32_t)nInputLen, &status);
					if (U_SUCCESS(status))
					{
						const UChar* pUCharLimit = pUCharStart + nUCharLength;
						sRes.resize((size_t)(uint32_t)nUCharLength * (uint8_t)ucnv_getMaxCharSize(conv));// UTF-16 uses 2 code-points per char
						char *sResStart = &sRes[0];
						char *sResCur = sResStart;
						const char *sResLimit = sResCur + sRes.size();

						ucnv_fromUnicode(conv, &sResCur, sResLimit, &pUCharStart, pUCharLimit, nullptr, TRUE, &status);
						if (U_SUCCESS(status))
						{
							sRes.resize(sResCur - sResStart);
						}
						else
						{
							sRes.clear();
						}
					}
					free(pUChar);
				}
				ucnv_close(conv);
			}

			if (sRes.empty() && nInputLen > 0)
			{
				std::wstring ws(sInput, nInputLen);
				sRes = std::string(ws.begin(), ws.end());
			}
			return sRes;
		}
		std::wstring toUnicode(const char* sInput, const unsigned int& nInputLen, int nCodePage, bool isExact)
		{
			std::wstring sRes = L"";
			UErrorCode status = U_ZERO_ERROR;
			UConverter* conv = ucnv_openCCSID(nCodePage, UCNV_UNKNOWN, &status);
			if (U_SUCCESS(status))
			{
				//UConverter* conv = ucnv_openCCSID(5347, UCNV_IBM, &status);
				if (U_SUCCESS(status))
				{
					const char* source = sInput;
					const char* sourceLimit = source + nInputLen;

					// a character takes at least minCharSize bytes and gives at most 2 UChars
					// (a surrogate pair), which UTF-32 needs for a character outside the BMP
					unsigned int uBufSize = (nInputLen / (uint8_t)ucnv_getMinCharSize(conv)) * 2;

					UChar* targetStart = new UChar[uBufSize];
					if (targetStart)
					{
						UChar* target = targetStart;
						UChar* targetLimit = target + uBufSize;

						ucnv_toUnicode(conv, &target, targetLimit, &source, sourceLimit, nullptr, TRUE, &status);
						if (U_SUCCESS(status))
						{
							size_t nTargetSize = target - targetStart;
							sRes.resize(nTargetSize * 2);// UTF-16 uses 2 code-points per char
							int32_t nResLen = 0;

							u_strToWCS(&sRes[0], (int32_t)sRes.size(), &nResLen, targetStart, (int32_t)nTargetSize, &status);
							if (U_SUCCESS(status))
							{
								sRes.resize((size_t)nResLen);
							}
							else
							{
								sRes.clear();
							}
						}
						delete []targetStart;
					}
					ucnv_close(conv);
				}
			}
			else
			{//10008 & other
				sRes = convert_string(sInput, nInputLen, nCodePage);
			}

			if (!isExact && sRes.empty() && nInputLen > 0)
			{
				sRes = WidenBytes(sInput, nInputLen);
			}
			return sRes;
		}
		std::wstring toUnicode(const char* sInput, const unsigned int& nInputLen, const char* converterName, bool isExact)
		{
			std::wstring sRes = L"";
			UErrorCode status = U_ZERO_ERROR;
			UConverter* conv = ucnv_open(converterName, &status);
			if (U_SUCCESS(status))
			{
				//UConverter* conv = ucnv_openCCSID(5347, UCNV_IBM, &status);
				if (U_SUCCESS(status))
				{
					const char* source = sInput;
					const char* sourceLimit = source + nInputLen;

					// a character takes at least minCharSize bytes and gives at most 2 UChars
					// (a surrogate pair), which UTF-32 needs for a character outside the BMP
					unsigned int uBufSize = (nInputLen / (uint8_t)ucnv_getMinCharSize(conv)) * 2;

					UChar* targetStart = new UChar[uBufSize];
					if (targetStart)
					{
						UChar* target = targetStart;
						UChar* targetLimit = target + uBufSize;

						ucnv_toUnicode(conv, &target, targetLimit, &source, sourceLimit, nullptr, TRUE, &status);
						if (U_SUCCESS(status))
						{
							size_t nTargetSize = target - targetStart;
							sRes.resize(nTargetSize * 2);// UTF-16 uses 2 code-points per char
							int32_t nResLen = 0;

							u_strToWCS(&sRes[0], (int32_t)sRes.size(), &nResLen, targetStart, (int32_t)nTargetSize, &status);
							if (U_SUCCESS(status))
							{
								sRes.resize((size_t)nResLen);
							}
							else
							{
								sRes.clear();
							}
						}
						delete []targetStart;
					}
					ucnv_close(conv);
				}
			}

			if (isExact && sRes.empty() && nInputLen > 0)
			{
				sRes = WidenBytes(sInput, nInputLen);
			}
			return sRes;
		}
		std::wstring convert_string(const char* sInput, const unsigned int& nInputLen, int nCodepage = 0)
		{
			bool ansi = true;
			std::wstring sResult;

			size_t insize = (size_t)nInputLen;
			char* inptr = (char*)sInput;

			if (nCodepage > 0)
			{
#if defined (_WIN32) || defined (_WIN64)
				int outsize_with_0 = MultiByteToWideChar(nCodepage, 0, inptr, -1, NULL, NULL);
				sResult.resize(outsize_with_0);
				if (MultiByteToWideChar(nCodepage, 0, inptr, -1, (LPWSTR)sResult.c_str(), outsize_with_0) > 0)
				{
					sResult.erase(outsize_with_0 - 1);
					ansi = false;
				}
#elif defined(USE_ICONV)
				std::string sCodepage =  "CP" + std::to_string(nCodepage);

				iconv_t ic= iconv_open("WCHAR_T", sCodepage.c_str());
				if (ic != (iconv_t) -1)
				{
					sResult.resize(insize);
					char* outptr = (char*)sResult.c_str();

					size_t nconv = 0, avail = (insize) * sizeof(wchar_t), outsize = insize;
					nconv = iconv (ic, &inptr, &insize, &outptr, &avail);
					if (nconv == 0)
					{
						if (avail > 0)
						{
							outsize = outsize - avail/sizeof(wchar_t);
							sResult.erase(sResult.begin() + outsize);
						}
						ansi = false;
					}
					iconv_close(ic);
				}
#endif
				if (ansi)
				{
					// ICU could not open this code page by number and the platform could not convert it
					// (iconv does not know the name CP<n> for ISO-8859-x, KOI8, EUC, GB18030, UTF-8/16/32...,
					// macOS, Android and iOS have no iconv, and MultiByteToWideChar does not decode UTF-16 and
					// UTF-32 for native applications): open it by name instead, as RtfFile does
					std::map<int, std::string>::const_iterator pFind = mapEncodingsICU.find(nCodepage);
					if (pFind != mapEncodingsICU.end())
					{
						std::wstring sByName = toUnicode(sInput, nInputLen, pFind->second.c_str(), false);
						if (!sByName.empty())
							return sByName;
					}
				}
			}
			if (ansi)
			{
				sResult = WidenBytes(sInput, nInputLen);
			}

			return sResult;
		}
		std::string GetUtf8StringFromUnicode(const wchar_t* pUnicodes, size_t lCount)
		{
			if (nullptr == pUnicodes || 0 == lCount)
				return "";

			unsigned char* pData = new unsigned char[6 * lCount + 1];
			size_t lOutputCount = 0;

			unsigned char* pCodesCur = pData;

			const wchar_t* pEnd = pUnicodes + lCount;
			const wchar_t* pCur = pUnicodes;

			bool bIsUtf16 = (2 == sizeof(wchar_t));

			while (pCur < pEnd)
			{
				unsigned int code = (unsigned int)(uint32_t)*pCur++;
				if (bIsUtf16)
				{
					if (code >= 0xD800 && code <= 0xDFFF && pCur < pEnd)
					{
						code = 0x10000 + (((code & 0x3FF) << 10) | (0x03FF & *pCur++));
					}
				}

				if (code < 0x80)
				{
					*pCodesCur++ = (unsigned char)code;
				}
				else if (code < 0x0800)
				{
					*pCodesCur++ = 0xC0 | (code >> 6);
					*pCodesCur++ = 0x80 | (code & 0x3F);
				}
				else if (code < 0x10000)
				{
					*pCodesCur++ = 0xE0 | (code >> 12);
					*pCodesCur++ = 0x80 | (code >> 6 & 0x3F);
					*pCodesCur++ = 0x80 | (code & 0x3F);
				}
				else if (code < 0x1FFFFF)
				{
					*pCodesCur++ = 0xF0 | (code >> 18);
					*pCodesCur++ = 0x80 | (code >> 12 & 0x3F);
					*pCodesCur++ = 0x80 | (code >> 6 & 0x3F);
					*pCodesCur++ = 0x80 | (code & 0x3F);
				}
				else if (code < 0x3FFFFFF)
				{
					*pCodesCur++ = 0xF8 | (code >> 24);
					*pCodesCur++ = 0x80 | (code >> 18 & 0x3F);
					*pCodesCur++ = 0x80 | (code >> 12 & 0x3F);
					*pCodesCur++ = 0x80 | (code >> 6 & 0x3F);
					*pCodesCur++ = 0x80 | (code & 0x3F);
				}
				else if (code < 0x7FFFFFFF)
				{
					*pCodesCur++ = 0xFC | (code >> 30);
					*pCodesCur++ = 0x80 | (code >> 24 & 0x3F);
					*pCodesCur++ = 0x80 | (code >> 18 & 0x3F);
					*pCodesCur++ = 0x80 | (code >> 12 & 0x3F);
					*pCodesCur++ = 0x80 | (code >> 6 & 0x3F);
					*pCodesCur++ = 0x80 | (code & 0x3F);
				}
			}

			lOutputCount = (size_t)(pCodesCur - pData);
			*pCodesCur++ = 0;

			std::string s((char*)pData, lOutputCount);

			if (pData) delete []pData;
			pData = nullptr;
			return s;
		}
	};
}

namespace NSUnicodeConverter
{
	CUnicodeConverter::CUnicodeConverter()
	{
		m_pInternal = new CUnicodeConverter_Private();
	}
	CUnicodeConverter::~CUnicodeConverter()
	{
		delete m_pInternal;
	}

	std::string CUnicodeConverter::fromUnicode(const wchar_t* sInput, const unsigned int& nInputLen, const char* converterName)
	{
		return m_pInternal->fromUnicode(sInput, nInputLen, converterName);
	}
	std::string CUnicodeConverter::fromUnicode(const std::wstring &sInput, const char *converterName)
	{
		return this->fromUnicode(sInput.c_str(), (unsigned int)sInput.size(), converterName);
	}
	std::wstring CUnicodeConverter::toUnicode(const char* sInput, const unsigned int& nInputLen, const char* converterName, bool isExact)
	{
		return m_pInternal->toUnicode(sInput, nInputLen, converterName, isExact);
	}
	std::wstring CUnicodeConverter::toUnicode(const std::string &sInput, const char *converterName, bool isExact)
	{
		return this->toUnicode(sInput.c_str(), (unsigned int)sInput.size(), converterName, isExact);
	}
	std::wstring CUnicodeConverter::toUnicode(const char* sInput, const unsigned int& nInputLen, int nCodePage, bool isExact)
	{
		if (nInputLen < 1) return std::wstring(L"");

		std::wstring result;
		result = m_pInternal->toUnicode(sInput, nInputLen, nCodePage, isExact);

		if (result.empty() && nInputLen > 0)
		{
			result = m_pInternal->convert_string(sInput, nInputLen, nCodePage);
		}
		return result;
	}
	std::wstring CUnicodeConverter::toUnicode(const std::string &sInput, int nCodePage, bool isExact)
	{
		return this->toUnicode(sInput.c_str(), (unsigned int)sInput.size(), nCodePage, isExact);
	}
	std::string CUnicodeConverter::SASLprepToUtf8(const std::wstring &sSrc)
	{
		return m_pInternal->SASLprepToUtf8(sSrc.c_str(), sSrc.length());
	}

	void CUnicodeConverter::setIcuDataPath(const std::wstring& sDirectory)
	{
		if (!g_overrideIcuDataPath.empty())
			return;
		CUnicodeConverter_Private internal;
		g_overrideIcuDataPath = internal.GetUtf8StringFromUnicode(sDirectory.c_str(), sDirectory.length());
		u_setDataDirectory(g_overrideIcuDataPath.c_str());
	}

}
