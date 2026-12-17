/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
#pragma once

// The folder checks the embedded objects use on a server: the rules of
// server_file_access.h by name plus the same check with links resolved, for a
// file to read and for a file to write.

#include <string>

#include "../../common/File.h"
#include "../server.h"
#include "./server_file_access.h"

#if !defined(_WIN32) && !defined(_WIN64)
#include <cerrno>
#include <cstdlib>
#include <sys/stat.h>
#endif

namespace NSServerFileAccess
{
	// docbuilder runs for a server (--save-use-only-names).
	inline bool IsServer()
	{
		return CServerInstance::getInstance().IsEnable();
	}

#if !defined(_WIN32) && !defined(_WIN64)
	// The path with every link resolved, or an empty string. bMissing tells
	// whether it failed only because the path does not exist.
	inline std::wstring ResolveLinks(const std::wstring& sPath, bool& bMissing)
	{
		bMissing = false;
		std::string sPathA = U_TO_UTF8(sPath);
		char* pResolved = realpath(sPathA.c_str(), NULL);
		if (NULL == pResolved)
		{
			bMissing = (ENOENT == errno);
			return L"";
		}
		std::string sResolved(pResolved);
		free(pResolved);
		return UTF8_TO_U(sResolved);
	}
#endif

	// True when sPath is below sFolder, both by name and, where the path
	// exists, with links resolved (not on Windows: there by name only). A
	// path that does not exist passes on its name alone: there is nothing to
	// read.
	inline bool IsInsideFolder(const std::wstring& sFolder, const std::wstring& sPath)
	{
		if (!IsInside(sFolder, sPath))
			return false;
#if !defined(_WIN32) && !defined(_WIN64)
		bool bMissing = false;
		std::wstring sResolvedPath = ResolveLinks(sPath, bMissing);
		if (sResolvedPath.empty())
			return bMissing;
		std::wstring sResolvedFolder = ResolveLinks(sFolder, bMissing);
		return !sResolvedFolder.empty() && IsInside(sResolvedFolder, sResolvedPath);
#else
		return true;
#endif
	}

	// True when a file may be written at sPath: below sFolder by name, the
	// path itself is not a link (also not one whose target is missing), and
	// the folder it goes into is sFolder or below it with links resolved (not
	// on Windows: there by name only).
	inline bool IsWriteTargetInsideFolder(const std::wstring& sFolder, const std::wstring& sPath)
	{
		if (!IsInside(sFolder, sPath))
			return false;
#if !defined(_WIN32) && !defined(_WIN64)
		std::wstring::size_type nSlash = sPath.rfind(L'/');
		if (std::wstring::npos == nSlash)
			return false;
		std::wstring sName = sPath.substr(nSlash + 1);
		if (sName.empty() || L"." == sName || L".." == sName)
			return false;

		struct stat oStat;
		std::string sPathA = U_TO_UTF8(sPath);
		if (0 == lstat(sPathA.c_str(), &oStat))
		{
			if (S_ISLNK(oStat.st_mode))
				return false;
		}
		else if (ENOENT != errno)
			return false;

		bool bMissing = false;
		std::wstring sResolvedParent = ResolveLinks(0 == nSlash ? std::wstring(L"/") : sPath.substr(0, nSlash), bMissing);
		std::wstring sResolvedFolder = ResolveLinks(sFolder, bMissing);
		if (sResolvedParent.empty() || sResolvedFolder.empty())
			return false;
		return sResolvedParent == sResolvedFolder || IsInside(sResolvedFolder, sResolvedParent);
#else
		return true;
#endif
	}
}
