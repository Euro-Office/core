/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// CXmlLiteReader::FromFile converts a part that declares a non-UTF encoding to UTF-8 before libxml2 reads it. It asks
// ICU for the converter by the declared name. Asking by code page number failed for most windows-* code pages (macOS
// has no iconv fallback and read the bytes as Latin-1), gave IBM's tables for 949 and 950, and aborted on
// encoding="windows" with no number.

#include "common.h"

#include "../../DesktopEditor/common/File.h"
#include "../../DesktopEditor/xml/include/xmlutils.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace
{
	std::wstring WriteFile(const std::wstring& sName, const std::string& sBytes)
	{
		const std::wstring sFile = GetWorkDir() + FILE_SEPARATOR_STR + sName;
		NSFile::CFileBinary oFile;
		EXPECT_TRUE(oFile.CreateFileW(sFile));
		oFile.WriteFile((BYTE*)sBytes.data(), (DWORD)sBytes.size());
		oFile.CloseFile();
		return sFile;
	}

	// The value of attribute a and the text of <t> in <root a="..."><t>...</t></root>.
	std::vector<std::wstring> ReadRoot(const std::wstring& sFile)
	{
		std::vector<std::wstring> arValues;
		XmlUtils::CXmlLiteReader oReader;
		EXPECT_TRUE(oReader.FromFile(sFile));
		while (oReader.ReadNextNode())
		{
			const std::wstring sName = oReader.GetName();
			if (L"root" == sName && oReader.MoveToFirstAttribute())
			{
				arValues.push_back(oReader.GetText());
				oReader.MoveToElement();
			}
			else if (L"t" == sName)
				arValues.push_back(oReader.GetText2());
		}
		return arValues;
	}

	std::string Document(const std::string& sEncoding, const std::string& sAttribute, const std::string& sText)
	{
		return "<?xml version=\"1.0\" encoding=\"" + sEncoding + "\"?><root a=\"" + sAttribute + "\"><t>" + sText + "</t></root>";
	}
}

// "При" and "Мир" in windows-1251. ICU has no converter for code page number 1251.
TEST(XmlLiteReaderEncoding, Windows1251)
{
	const std::wstring sFile = WriteFile(L"enc_cp1251.xml", Document("windows-1251", "\xCF\xF0\xE8", "\xCC\xE8\xF0"));
	EXPECT_EQ((std::vector<std::wstring>{L"При", L"Мир"}), ReadRoot(sFile));
}

// "똠방각하" in windows-949. The first syllable is outside EUC-KR; IBM's 949 table, which ICU gives for the number
// 949, reads its two bytes as U+001A and "c".
TEST(XmlLiteReaderEncoding, Windows949UsesMicrosoftTable)
{
	const std::string sText = "\x8C\x63\xB9\xE6\xB0\xA2\xC7\xCF";
	const std::wstring sFile = WriteFile(L"enc_cp949.xml", Document("windows-949", sText, sText));
	EXPECT_EQ((std::vector<std::wstring>{L"똠방각하", L"똠방각하"}), ReadRoot(sFile));
}

// The number used to be read from 8 characters after "windows", so "windows1251" became code page 251.
TEST(XmlLiteReaderEncoding, WindowsWithoutDash)
{
	const std::wstring sFile = WriteFile(L"enc_windows1251.xml", Document("windows1251", "\xCF\xF0\xE8", "\xCC\xE8\xF0"));
	EXPECT_EQ((std::vector<std::wstring>{L"При", L"Мир"}), ReadRoot(sFile));
}

// "windows" with no number threw from std::stoi and aborted the conversion. ICU knows no such converter, so the
// bytes go to libxml2 as they are.
TEST(XmlLiteReaderEncoding, WindowsWithoutNumberDoesNotAbort)
{
	for (const char* sEncoding : {"windows", "windows-", "WINDOWS-x"})
	{
		const std::wstring sFile = WriteFile(L"enc_windows_no_number.xml", Document(sEncoding, "a", "b"));
		XmlUtils::CXmlLiteReader oReader;
		EXPECT_TRUE(oReader.FromFile(sFile)) << sEncoding;
		while (oReader.ReadNextNode())
			;
	}
}
