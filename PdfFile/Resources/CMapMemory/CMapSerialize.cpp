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
#include "../../../DesktopEditor/graphics/pro/js/wasm/src/serialize.h"
#include "../../../DesktopEditor/common/File.h"
#include "../../../DesktopEditor/common/Directory.h"

#include <vector>
#include <string>

std::wstring GetWString(const char* s) {
    std::string str(s);
    return std::wstring(str.begin(), str.end());
}

int main(int argc, char* argv[])
{

    std::wstring sCMapPath;

    // Check if a path was passed as an argument
    if (argc > 1) {
        sCMapPath = GetWString(argv[1]);
    } else {
        // Fallback to original hardcoded relative logic
        sCMapPath = NSFile::GetProcessDirectory() + L"/../../../CMap/CMap";
    }

    std::vector<std::wstring> arrFiles = NSDirectory::GetFiles(sCMapPath);

    NSWasm::CData oRes;
    for (const std::wstring& sFile : arrFiles)
    {
        BYTE* pData = nullptr;
        DWORD nSize;
        NSFile::CFileBinary oFile;
        if (oFile.ReadAllBytes(sFile, &pData, nSize))
        {
            std::wstring sFileName = NSFile::GetFileName(sFile);
            BYTE* pStr = nullptr;
            LONG nStrSize;
            NSFile::CUtf8Converter::GetUtf8StringFromUnicode(sFileName.c_str(), (LONG)sFileName.length(), pStr, nStrSize);
            oRes.WriteString(pStr, nStrSize);
            RELEASEARRAYOBJECTS(pStr);

            oRes.AddInt(nSize);
            oRes.Write(pData, nSize);

            oFile.CloseFile();
        }

        RELEASEARRAYOBJECTS(pData);
    }

    NSFile::CFileBinary oFile;
	if (oFile.CreateFileW(NSFile::GetProcessDirectory() + L"/cmap.bin"))
    {
        oFile.WriteFile(oRes.GetBuffer(), oRes.GetSize());
        oFile.CloseFile();
    }

    oRes.Clear();
    return 0;
}
