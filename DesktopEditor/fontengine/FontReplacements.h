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
// Garamond". allfontsgen gives EB Garamond the name Garamond as one more of its names, in AllFonts.js
// and in font_selection.bin, so the font pickers find it by that name.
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

	// Lower case for the Latin letters up to U+017F. towlower depends on the locale of the server.
	// U+0130 (dotted capital I) stays, its lower case is two characters.
	inline wchar_t ToLower(wchar_t c)
	{
		if ((c >= L'A' && c <= L'Z') || (c >= 0x00C0 && c <= 0x00DE && 0x00D7 != c))
			return c + 0x20;
		if (0x0178 == c)
			return 0x00FF;
		// from here on, each capital letter is followed by its small one
		if ((c >= 0x0100 && c <= 0x012E) || (c >= 0x0132 && c <= 0x0136) || (c >= 0x014A && c <= 0x0176))
			return c | 1;
		if ((c >= 0x0139 && c <= 0x0147) || (c >= 0x0179 && c <= 0x017D))
			return c + (c & 1);
		return c;
	}

	// Two names are the same font if they have the same key: the case of Latin letters, spaces, dashes
	// and commas are ignored, as in sdkjs and the server. The font search compares names in a similar way
	// (CFontListNamePicker::IsEqualsFontsAdvanced), but only knows the case of A-Z and does not ignore a
	// dash or comma at the end of a name. An installed font must not be replaced because of that.
	inline std::wstring GetKey(const std::wstring& sName)
	{
		std::wstring sKey;
		for (wchar_t c : sName)
		{
			if (L'-' == c || L',' == c || L' ' == c)
				continue;
			sKey += ToLower(c);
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

	// What became of a line of the list
	enum EStatus
	{
		c_nStatusUsed = 0,     // the replacement has got the name of the missing font
		c_nStatusInstalled,    // the font itself is installed, so the line has no effect
		c_nStatusMissing,      // the replacement is not installed
		c_nStatusNotSupported  // the editors map the symbols of this font themselves
	};

	struct CResult
	{
		std::wstring m_sFont;        // as it is in the list
		std::wstring m_sReplacement; // as it is in the list
		std::wstring m_sFamily;      // the installed font that the line is about, if any
		EStatus      m_eStatus;
	};
	typedef std::vector<CResult> CResults;

	inline const wchar_t* GetStatusName(EStatus eStatus)
	{
		switch (eStatus)
		{
		case c_nStatusUsed:      return L"used";
		case c_nStatusInstalled: return L"installed";
		case c_nStatusMissing:   return L"missing";
		default:                 return L"not-supported";
		}
	}

	// The editors map the symbols of these fonts to the glyphs of a certain font (ChangeGlyphsMap in
	// sdkjs), so another font cannot take their place.
	inline bool IsSymbolFont(const std::wstring& sName)
	{
		const std::wstring sKey = GetKey(sName);
		return L"symbol" == sKey || L"wingdings" == sKey;
	}

	// Gives every face of a replacement the name of the font it replaces, as one more of its names.
	// The font pickers of core and of the editors compare a wanted name with all names of a font, so
	// a document that asks for the missing font gets the replacement, like a font that is installed
	// under two names. A line is skipped if its font is installed or its replacement is not. That is
	// decided before any name is added, so the lines do not depend on each other.
	inline CResults Apply(const CList& arReplacements, const std::vector<NSFonts::CFontInfo*>& arFonts)
	{
		CResults arResults;
		for (const CList::value_type& oItem : arReplacements)
		{
			CResult oResult = { oItem.first, oItem.second, L"", c_nStatusMissing };
			if (IsSymbolFont(oItem.first))
				oResult.m_eStatus = c_nStatusNotSupported;
			else if (!(oResult.m_sFamily = FindInstalled(arFonts, oItem.first)).empty())
				oResult.m_eStatus = c_nStatusInstalled;
			else if (!(oResult.m_sFamily = FindInstalled(arFonts, oItem.second)).empty())
				oResult.m_eStatus = c_nStatusUsed;
			arResults.push_back(oResult);
		}

		for (const CResult& oResult : arResults)
		{
			if (c_nStatusUsed != oResult.m_eStatus)
				continue;

			for (NSFonts::CFontInfo* pInfo : arFonts)
			{
				if (pInfo->m_wsFontName != oResult.m_sFamily)
					continue;

				// The first name can be shown in place of the font's name (CheckFontAlternateName,
				// NameToInterface in sdkjs), so it has to stay one of the font's own.
				if (pInfo->names.empty())
					pInfo->names.push_back(pInfo->m_wsFontName);

				bool bIsFound = false;
				for (size_t i = 0; !bIsFound && i < pInfo->names.size(); ++i)
					bIsFound = pInfo->names[i] == oResult.m_sFont;
				if (!bIsFound)
					pInfo->names.push_back(oResult.m_sFont);
			}
		}
		return arResults;
	}
}

#endif // _BUILD_FONT_REPLACEMENTS_H_
