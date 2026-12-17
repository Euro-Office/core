/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
#pragma once

// The folder check the embedded objects use on a server: the rules of
// server_file_access.h by name plus the same check with links resolved.

#include <string>

#include "../../common/File.h"
#include "../server.h"
#include "./server_file_access.h"

#if !defined(_WIN32) && !defined(_WIN64)
#include <cerrno>
#include <cstdlib>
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
}
