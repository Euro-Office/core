/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
#pragma once

// Path rules for the native bridge when doctrenderer runs on a server: a script
// reads only files below the job folder. Standard library only, so the rules
// can be tested on their own.

#include <cstddef>
#include <string>
#include <vector>

namespace NSServerFileAccess
{
	// The separators of the platform. On Linux a backslash is a plain character
	// of a file name; counting it as a separator would let "a\b/../.." look
	// like a path inside the folder that the system resolves outside of it.
	inline bool IsSeparator(wchar_t c, bool bWindows)
	{
		return c == L'/' || (bWindows && c == L'\\');
	}

#if defined(_WIN32) || defined(_WIN64)
	const bool c_bWindowsPaths = true;
#else
	const bool c_bWindowsPaths = false;
#endif

	// Resolves "." and ".." by name only and joins the parts with '/'.
	// Returns an empty string for everything it cannot place: a relative path,
	// one that climbs above its root, and on Windows a network or device path
	// ("\\server\share", "\\?\C:\..."). It does not follow links.
	inline std::wstring Normalize(const std::wstring& sPath, bool bWindows = c_bWindowsPaths)
	{
		size_t nStart = 0;
		std::wstring sRoot;
		if (bWindows)
		{
			if (sPath.length() < 3 || sPath[1] != L':' || !IsSeparator(sPath[2], true))
				return L"";
			sRoot = sPath.substr(0, 2) + L"/";
			nStart = 3;
		}
		else
		{
			if (sPath.empty() || sPath[0] != L'/')
				return L"";
			sRoot = L"/";
			nStart = 1;
		}

		std::vector<std::wstring> arParts;
		std::wstring sPart;
		for (size_t i = nStart; i <= sPath.length(); ++i)
		{
			if (i < sPath.length() && !IsSeparator(sPath[i], bWindows))
			{
				if (sPath[i] == L'\0')
					return L"";
				sPart += sPath[i];
				continue;
			}
			if (sPart == L"..")
			{
				if (arParts.empty())
					return L"";
				arParts.pop_back();
			}
			else if (!sPart.empty() && sPart != L".")
				arParts.push_back(sPart);
			sPart.clear();
		}

		std::wstring sResult = sRoot;
		for (size_t i = 0; i < arParts.size(); ++i)
		{
			if (i != 0)
				sResult += L"/";
			sResult += arParts[i];
		}
		return sResult;
	}

	// True when sPath names something below sDirectory. Both are normalized
	// first, so "dir/../other" and a sibling such as "dir-old" do not count.
	// Nothing is inside a root such as "/". By name only: links are resolved
	// by the caller (IsInsideFolder in server_file_check.h).
	inline bool IsInside(const std::wstring& sDirectory, const std::wstring& sPath, bool bWindows = c_bWindowsPaths)
	{
		std::wstring sDir = Normalize(sDirectory, bWindows);
		std::wstring sFile = Normalize(sPath, bWindows);
		if (sDir.empty() || sFile.empty() || sDir[sDir.length() - 1] == L'/')
			return false;
		sDir += L"/";
		return sFile.length() > sDir.length() && 0 == sFile.compare(0, sDir.length(), sDir);
	}
}
