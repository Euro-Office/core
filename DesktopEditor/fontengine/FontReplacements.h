/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#ifndef _BUILD_FONT_REPLACEMENTS_H_
#define _BUILD_FONT_REPLACEMENTS_H_

#include <string>
#include <utility>
#include <vector>

#include "../graphics/pro/Fonts.h"

// Font replacements chosen by the administrator: "use EB Garamond where a document asks for
// Garamond". allfontsgen writes them to AllFonts.js, where sdkjs looks them up before it searches
// for the closest font.
namespace NSFontReplacements
{
	// (missing font, font to use instead)
	typedef std::vector<std::pair<std::wstring, std::wstring>> CList;

	// also removes no-break spaces, which come along when a name is copied from a document
	inline std::wstring Trim(const std::wstring& sValue)
	{
		const wchar_t* sSpaces = L" \t\r\u00A0";
		size_t nStart = sValue.find_first_not_of(sSpaces);
		if (std::wstring::npos == nStart)
			return L"";
		return sValue.substr(nStart, sValue.find_last_not_of(sSpaces) - nStart + 1);
	}

	// Two names are the same font if they have the same key: case (A-Z), spaces, dashes and commas
	// are ignored, as in sdkjs and the server. The font search compares names like this as well, but
	// not a dash or comma at the end of a name (CFontListNamePicker::IsEqualsFontsAdvanced), and an
	// installed font must not be replaced because of that.
	inline std::wstring GetKey(const std::wstring& sName)
	{
		std::wstring sKey;
		for (wchar_t c : sName)
		{
			if (L'-' == c || L',' == c || L' ' == c)
				continue;
			sKey += (c >= L'A' && c <= L'Z') ? (wchar_t)(c - L'A' + L'a') : c;
		}
		return sKey;
	}

	inline bool HasControlCharacter(const std::wstring& sValue)
	{
		for (wchar_t c : sValue)
		{
			if (c < 0x20 || 0x7F == c)
				return true;
		}
		return false;
	}

	// One "Missing font = Font to use" per line. Empty lines, lines starting with # and lines
	// that are not a pair of names are skipped. A later line for the same font wins.
	inline CList Parse(const std::wstring& sText)
	{
		CList arResult;
		size_t nPos = 0;
		while (nPos < sText.length())
		{
			size_t nEnd = sText.find(L'\n', nPos);
			if (std::wstring::npos == nEnd)
				nEnd = sText.length();
			std::wstring sLine = Trim(sText.substr(nPos, nEnd - nPos));
			nPos = nEnd + 1;

			size_t nSeparator = sLine.find(L'=');
			if (sLine.empty() || L'#' == sLine[0] || std::wstring::npos == nSeparator)
				continue;

			std::wstring sMissing = Trim(sLine.substr(0, nSeparator));
			std::wstring sReplacement = Trim(sLine.substr(nSeparator + 1));
			if (sMissing.empty() || sReplacement.empty() || HasControlCharacter(sMissing) || HasControlCharacter(sReplacement))
				continue;

			const std::wstring sKey = GetKey(sMissing);
			for (CList::iterator i = arResult.begin(); i != arResult.end(); ++i)
			{
				if (GetKey(i->first) == sKey)
				{
					arResult.erase(i);
					break;
				}
			}
			arResult.push_back(std::make_pair(sMissing, sReplacement));
		}
		return arResult;
	}

	// The family name of an installed font, also found under its localized names. Names with the
	// same key are the same font. Empty if the font is not installed.
	inline std::wstring FindInstalled(const std::vector<NSFonts::CFontInfo*>& arFonts, const std::wstring& sName)
	{
		const std::wstring sKey = GetKey(sName);
		std::wstring sFound;
		for (const NSFonts::CFontInfo* pInfo : arFonts)
		{
			if (pInfo->m_wsFontName == sName)
				return sName;
			if (!sFound.empty())
				continue;

			bool bIsFound = GetKey(pInfo->m_wsFontName) == sKey;
			for (size_t i = 0; !bIsFound && i < pInfo->names.size(); ++i)
				bIsFound = GetKey(pInfo->names[i]) == sKey;
			if (bIsFound)
				sFound = pInfo->m_wsFontName;
		}
		return sFound;
	}

	// The replacements that apply to these fonts: the first font is missing and the second one is
	// installed. The second name becomes the family name that AllFonts.js lists.
	inline CList GetActive(const CList& arReplacements, const std::vector<NSFonts::CFontInfo*>& arFonts)
	{
		CList arResult;
		for (const CList::value_type& oItem : arReplacements)
		{
			if (!FindInstalled(arFonts, oItem.first).empty())
				continue;
			std::wstring sReplacement = FindInstalled(arFonts, oItem.second);
			if (!sReplacement.empty())
				arResult.push_back(std::make_pair(oItem.first, sReplacement));
		}
		return arResult;
	}
}

#endif // _BUILD_FONT_REPLACEMENTS_H_
