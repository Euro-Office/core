/*
 * (c) Copyright Ascensio System SIA 2010-2023
 *
 * This program is a free software product. You can redistribute it and/or
 * modify it under the terms of the GNU Affero General Public License (AGPL)
 * version 3 as published by the Free Software Foundation. In accordance with
 * Section 7(a) of the GNU AGPL its Section 15 shall be amended to the effect
 * that Ascensio System SIA expressly excludes the warranty of non-infringement
 * of any third-party rights.
 *
 * This program is distributed WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR  PURPOSE. For
 * details, see the GNU AGPL at: http://www.gnu.org/licenses/agpl-3.0.html
 *
 * The  interactive user interfaces in modified source and object code versions
 * of the Program must display Appropriate Legal Notices, as required under
 * Section 5 of the GNU AGPL version 3.
 *
 * All the Product's GUI elements, including illustrations and icon sets, as
 * well as technical writing content are licensed under the terms of the
 * Creative Commons Attribution-ShareAlike 4.0 International. See the License
 * terms at http://creativecommons.org/licenses/by-sa/4.0/legalcode
 *
 */

#include "common.h"

#include "../../../DesktopEditor/common/Directory.h"
#include "../../../DesktopEditor/common/Path.h"
#include "../../../OfficeUtils/src/OfficeUtils.h"
#include "../../../DesktopEditor/fontengine/ApplicationFontsWorker.h"
#include "../../../Common/OfficeFileFormatChecker.h"
#include "../../../DesktopEditor/common/StringBuilder.h"
#include "../../src/dylib/x2t.h"
#if defined(_WIN32) || defined(_WIN64)
#include "tchar.h"
#endif
#include <cstdlib>
#include <locale>
#include <codecvt>
#include <filesystem>


static std::vector<std::wstring> g_workDirs;

std::wstring GetWorkDir()
{
    std::wstring curDir = NSFile::GetProcessDirectory();
    std::wstring dir = NSDirectory::CreateDirectoryWithUniqueName(curDir);
    g_workDirs.push_back(dir);
    return dir;
}

void RemoveWorkDirs()
{
    for (const std::wstring &dir : g_workDirs)
        NSDirectory::DeleteDirectory(dir);
    g_workDirs.clear();
}

void RemoveWorkDir(const std::wstring &dir)
{
    NSDirectory::DeleteDirectory(dir);
}

int ConvertFile(const std::wstring &fileName)
{
    x2tchar* args[2];
    args[0] = (x2tchar*)"";
#if defined(_WIN32) || defined(_WIN64)
    args[1] = (x2tchar*)fileName.c_str();
#else
    // X2T_Convert takes narrow UTF-8 char* on non-Windows (see src/dylib/x2t.h).
    // Casting wchar_t* directly truncates the path to its first character.
    std::string narrowPath = std::filesystem::path(fileName).string();
    args[1] = (x2tchar*)narrowPath.c_str();
#endif
    int nResultCode = X2T_Convert(2, args);
    return nResultCode;
}

bool ConvertTo(const std::wstring &from, const std::wstring &to, const std::wstring &tempDir, std::string &error, int csvEncoding)
{
    if (!NSFile::CFileBinary::Exists(from))
    {
        error = "missing input " + U_TO_UTF8(from);
        return false;
    }
    int code = ConvertFile(CreateParamsFile(from, to, tempDir, csvEncoding));
    if (code != 0 || !NSFile::CFileBinary::Exists(to))
    {
        error = "x2t returned " + std::to_string(code) + " converting " + U_TO_UTF8(from) + " to " + U_TO_UTF8(to);
        return false;
    }
    return true;
}

bool Unpack(const std::wstring &file, const std::wstring &dir, std::string &error)
{
    NSDirectory::CreateDirectory(dir);
    COfficeUtils oCOfficeUtils(NULL);
    if (S_OK != oCOfficeUtils.ExtractToDirectory(file, dir, NULL, 0))
    {
        error = "cannot unpack " + U_TO_UTF8(file);
        return false;
    }
    return true;
}

void PrepareFiles(const std::wstring &fileName, const std::wstring &exampleFileName, const std::wstring &tempDirName)
{
    std::wstring sTempUnpackedXLSB = tempDirName + FILE_SEPARATOR_STR + _T("result_unpacked");
    NSDirectory::CreateDirectory(sTempUnpackedXLSB);
    COfficeUtils oCOfficeUtils(NULL);
    _UINT32 nRes = oCOfficeUtils.ExtractToDirectory(fileName, sTempUnpackedXLSB, NULL, 0);

    std::wstring sTempUnpackedXLSX = tempDirName + FILE_SEPARATOR_STR + _T("example_unpacked");
    NSDirectory::CreateDirectory(sTempUnpackedXLSX);
    nRes = oCOfficeUtils.ExtractToDirectory(exampleFileName, sTempUnpackedXLSX, NULL, 0);
}

std::wstring CreateParamsFile(const std::wstring &pathFrom, const std::wstring &pathTo, const std::wstring &TempDir, int csvEncoding)
{   
    NSStringUtils::CStringBuilder oBuilder;

	oBuilder.WriteString(L"<?xml version=\"1.0\" encoding=\"utf-8\"?>");
	oBuilder.WriteString(L"<TaskQueueDataConvert>");

	// main
	oBuilder.WriteString(L"<m_sFileFrom>");
	oBuilder.WriteEncodeXmlString(pathFrom);
	oBuilder.WriteString(L"</m_sFileFrom>");

	oBuilder.WriteString(L"<m_sFileTo>");
	oBuilder.WriteEncodeXmlString(pathTo);
	oBuilder.WriteString(L"</m_sFileTo>");

	// changes
	oBuilder.WriteString(L"<m_bFromChanges>false</m_bFromChanges>");

	oBuilder.WriteString(L"<m_bDontSaveAdditional>true</m_bDontSaveAdditional>");

	// temp directory
	oBuilder.WriteString(L"<m_sTempDir>");
	oBuilder.WriteEncodeXmlString(TempDir);
	oBuilder.WriteString(L"</m_sTempDir>");

	// txt/csv
	oBuilder.WriteString(L"<m_nCsvTxtEncoding>");
	oBuilder.WriteEncodeXmlString(std::to_wstring(csvEncoding));
	oBuilder.WriteString(L"</m_nCsvTxtEncoding>");

	oBuilder.WriteString(L"<m_nCsvDelimiter>");
	oBuilder.WriteEncodeXmlString(L"4");
	oBuilder.WriteString(L"</m_nCsvDelimiter>");

	oBuilder.WriteString(L"</TaskQueueDataConvert>");

    auto xml = TempDir + FILE_SEPARATOR_STR + L"params.xml";
    // writing xml data into file
	if(NSFile::CFileBinary::Exists(xml))
		NSFile::CFileBinary::Remove(xml);

	NSFile::CFileBinary xml_file;
	xml_file.CreateFile(xml);
	xml_file.WriteStringUTF8(oBuilder.GetData());
	xml_file.CloseFile();

    return xml;
}

