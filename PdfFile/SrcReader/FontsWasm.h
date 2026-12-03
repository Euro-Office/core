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
#ifndef _FONTS_WASM_H
#define _FONTS_WASM_H

#ifndef TEST_CPP_BINARY
#include "emscripten.h"
EM_JS(char*, js_get_stream_id, (unsigned char* data, unsigned char* status), {
	return self.AscViewer.CheckStreamId(data, status);
});
EM_JS(int, js_free_id, (unsigned char* data), {
	self.AscViewer.Free(data);
	return 1;
});
#endif

#include "../../DesktopEditor/graphics/pro/Fonts.h"
#include "../../DesktopEditor/common/File.h"

namespace NSWasm
{
	bool IsJSEnv()
	{
#ifdef TEST_CPP_BINARY
		return false;
#else
		return true;
#endif
	}

	std::wstring LoadFont(const std::wstring& sFontPath, int bBold, int bItalic)
	{
	#ifndef TEST_CPP_BINARY
		BYTE nStatus = 0;
		NSWasm::CData oRes;
		oRes.SkipLen();
		std::string sNameA = U_TO_UTF8(sFontPath);
		oRes.WriteString((unsigned char*)sNameA.c_str(), (unsigned int)sNameA.length());
		oRes.AddInt(bBold);
		oRes.AddInt(bItalic);
		oRes.WriteLen();
		char* pFontId = js_get_stream_id(oRes.GetBuffer(), &nStatus);
		std::wstring sRes;
		if (nStatus)
		{
			std::string wsFileNameA(pFontId);
			sRes = UTF8_TO_U(wsFileNameA);
		}
		js_free_id((unsigned char*)pFontId);
		return sRes;
	#else
		// It's a stub for now - need to read it in the stream in order to continue to work correctly with encodings
		if (!NSFonts::NSApplicationFontStream::GetGlobalMemoryStorage()->Get(sFontPath))
		{
			DWORD dwSize = 0;
			BYTE* pData = nullptr;
			if (NSFile::CFileBinary::ReadAllBytes(sFontPath, &pData, dwSize))
				NSFonts::NSApplicationFontStream::GetGlobalMemoryStorage()->Add(sFontPath, pData, (LONG)dwSize, true);
			else
				return std::wstring();
		}
		return sFontPath;
	#endif
	}
}

#endif // _FONTS_WASM_H
