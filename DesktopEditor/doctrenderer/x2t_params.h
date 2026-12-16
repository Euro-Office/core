/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// The x2t task a docbuilder writes for OpenFile, OpenTmpFile and SaveFile.
//
// The builder writes its own elements (source, target, folders, options) and
// the convert parameters of the script between them. Some elements belong to
// the builder alone: the parameters must not set them, and after the task is
// read back the way x2t reads it (InputParams::FromXmlNode), each of them must
// hold exactly what the builder wrote. A task that fails this is refused as a
// whole; nothing is removed from the parameters.

#ifndef DOCTRENDERER_X2T_PARAMS_H
#define DOCTRENDERER_X2T_PARAMS_H

#include <string>
#include <utility>
#include <vector>

#include "../common/File.h"
#include "../common/StringBuilder.h"
#include "../xml/include/xmlutils.h"

namespace NSX2tParams
{
	// The builder-owned elements, in the order they are checked.
	enum EOwned
	{
		eFileFrom = 0,
		eFileTo,
		eFormatTo,
		eTempDir,
		eFontDir,
		eAllFontsPath,
		eThemeDir,
		eCmapDir,
		eSigningKeyStorePath,
		eOptions,

		eOwnedCount
	};

	inline std::wstring GetOwnedName(const int nOwned)
	{
		switch (nOwned)
		{
		case eFileFrom:            return L"m_sFileFrom";
		case eFileTo:              return L"m_sFileTo";
		case eFormatTo:            return L"m_nFormatTo";
		case eTempDir:             return L"m_sTempDir";
		case eFontDir:             return L"m_sFontDir";
		case eAllFontsPath:        return L"m_sAllFontsPath";
		case eThemeDir:            return L"m_sThemeDir";
		case eCmapDir:             return L"m_sCmapDir";
		case eSigningKeyStorePath: return L"m_sSigningKeyStorePath";
		case eOptions:             return L"options";
		default:
			break;
		}
		return L"";
	}

	// What x2t returns for wrong convert parameters (AVS_FILEUTILS_ERROR_CONVERT_PARAMS).
	const int c_nErrorConvertParams = 88;

	const wchar_t* const c_sThemeDir = L"./sdkjs/slide/themes";

	// Is sPath a path below sFolder? Compared by name: the path must start with
	// the folder and a separator, name something below it and have no ".."
	// component. An empty folder or the root holds nothing.
	inline bool IsPathInside(const std::wstring& sPath, const std::wstring& sFolder)
	{
		std::wstring::size_type nFolderLen = sFolder.length();
		while (nFolderLen > 0 && (sFolder[nFolderLen - 1] == '/' || sFolder[nFolderLen - 1] == '\\'))
			--nFolderLen;
		if (0 == nFolderLen)
			return false;

		if (sPath.length() <= nFolderLen + 1 || 0 != sPath.compare(0, nFolderLen, sFolder, 0, nFolderLen))
			return false;
		if (sPath[nFolderLen] != '/' && sPath[nFolderLen] != '\\')
			return false;

		bool bHasName = false;
		std::wstring::size_type nStart = nFolderLen + 1;
		while (nStart <= sPath.length())
		{
			std::wstring::size_type nEnd = sPath.find_first_of(L"/\\", nStart);
			if (std::wstring::npos == nEnd)
				nEnd = sPath.length();

			const std::wstring sPart = sPath.substr(nStart, nEnd - nStart);
			if (L".." == sPart)
				return false;
			if (!sPart.empty() && L"." != sPart)
				bHasName = true;

			nStart = nEnd + 1;
		}
		return bHasName;
	}

	// The input of a SaveFile task.
	struct CSaveTask
	{
		std::wstring m_sFileFrom;
		std::wstring m_sFileTo;
		int m_nFormatTo;
		bool m_bFromChanges;
		std::wstring m_sAllFonts;
		std::wstring m_sParams;   // from the script
		std::wstring m_sTempDir;
		std::wstring m_sOptions;  // NSProcessEnv::Save()
		std::wstring m_sAddon;    // CDocBuilderAddon::GetX2tSaveAddon()

		// --save-use-only-names: the save path must stay in m_sOutputFolder
		bool m_bServerMode;
		std::wstring m_sOutputFolder;

		CSaveTask() : m_nFormatTo(0), m_bFromChanges(false), m_bServerMode(false)
		{
		}
	};

	namespace NSPrivate
	{
		typedef std::vector<std::pair<std::wstring, std::wstring>> CChildren;

		// Names and texts of the children, as NSProcessEnv::Load reads an options element.
		inline CChildren GetChildren(XmlUtils::CXmlNode& oNode)
		{
			CChildren arChildren;
			std::vector<XmlUtils::CXmlNode> arNodes;
			oNode.GetChilds(arNodes);
			for (size_t i = 0; i < arNodes.size(); ++i)
				arChildren.push_back(std::make_pair(arNodes[i].GetName(), arNodes[i].GetText()));
			return arChildren;
		}

		// What the builder wrote for the owned elements. An element that is not
		// written, or written empty, must not reach x2t at all.
		class COwnedValues
		{
		public:
			bool m_arWritten[eOwnedCount];
			std::wstring m_arValues[eOwnedCount];

			COwnedValues()
			{
				for (int i = 0; i < eOwnedCount; ++i)
					m_arWritten[i] = false;
			}
			void Set(const int nOwned, const std::wstring& sValue)
			{
				m_arWritten[nOwned] = true;
				m_arValues[nOwned] = sValue;
			}
			bool IsExpected(const int nOwned) const
			{
				return m_arWritten[nOwned] && !m_arValues[nOwned].empty();
			}
		};

		// Reads the task with the XML reader x2t uses and checks each owned
		// element the way InputParams::FromXmlNode takes it: only children of
		// the root, names compared exactly, a plain element only when it has
		// text (the last one wins), every options element (NSProcessEnv keeps
		// the first value of each key). On failure sError is the element name.
		inline bool CheckRead(const std::string& sUtf8, const COwnedValues& oOwned, const CChildren& arOptions, std::wstring& sError)
		{
			XmlUtils::CXmlNode oRoot;
			if (!oRoot.FromXmlStringA(sUtf8))
			{
				sError = L"TaskQueueDataConvert";
				return false;
			}

			std::vector<XmlUtils::CXmlNode> arNodes;
			oRoot.GetChilds(arNodes);

			for (int nOwned = 0; nOwned < eOwnedCount; ++nOwned)
			{
				const std::wstring sName = GetOwnedName(nOwned);
				size_t nCount = 0;
				bool bSameValue = true;

				for (size_t i = 0; i < arNodes.size(); ++i)
				{
					XmlUtils::CXmlNode& oNode = arNodes[i];
					if (!oNode.IsValid() || sName != oNode.GetName())
						continue;

					if (eOptions == nOwned)
					{
						++nCount;
						if (GetChildren(oNode) != arOptions)
							bSameValue = false;
					}
					else
					{
						std::wstring sValue;
						if (!oNode.GetTextIfExist(sValue))
							continue;
						++nCount;
						if (sValue != oOwned.m_arValues[nOwned])
							bSameValue = false;
					}
				}

				if (nCount != (oOwned.IsExpected(nOwned) ? 1 : 0) || !bSameValue)
				{
					sError = sName;
					return false;
				}
			}
			return true;
		}

		// The XML reader stops at the first error and keeps only the part of a
		// broken task it has read by then, which depends on where the reader's
		// chunks start. x2t reads the task from the file the builder writes with
		// a BOM (CFileBinary::SaveToFile), so the task is checked as those bytes
		// and as the plain string; both must hold the builder values.
		inline bool CheckTask(const std::wstring& sXml, const COwnedValues& oOwned, std::wstring& sError)
		{
			CChildren arOptions;
			if (oOwned.IsExpected(eOptions))
			{
				XmlUtils::CXmlNode oOptions;
				if (!oOptions.FromXmlString(oOwned.m_arValues[eOptions]))
				{
					sError = GetOwnedName(eOptions);
					return false;
				}
				arOptions = GetChildren(oOptions);
			}

			const LONG lLen = (LONG)sXml.length();
			return CheckRead(NSFile::CUtf8Converter::GetUtf8StringFromUnicode2(sXml.c_str(), lLen, false), oOwned, arOptions, sError) &&
				   CheckRead(NSFile::CUtf8Converter::GetUtf8StringFromUnicode2(sXml.c_str(), lLen, true), oOwned, arOptions, sError);
		}
	}

	// The task of ConvertToInternalFormat: sFile into sFolder/Editor.bin.
	inline bool MakeConvertTask(const std::wstring& sFile, const std::wstring& sFolder, const std::wstring& sAllFonts,
								const std::wstring& sParams, const std::wstring& sOptions,
								std::wstring& sXml, std::wstring& sError)
	{
		sError = L"";
		const std::wstring sFontDir = NSFile::GetDirectoryName(sAllFonts);

		NSStringUtils::CStringBuilder oBuilder;
		oBuilder.WriteString(L"<?xml version=\"1.0\" encoding=\"utf-8\"?><TaskQueueDataConvert><m_sFileFrom>");
		oBuilder.WriteEncodeXmlString(sFile);
		oBuilder.WriteString(L"</m_sFileFrom><m_sFileTo>");
		oBuilder.WriteEncodeXmlString(sFolder);
		oBuilder.WriteString(L"/Editor.bin</m_sFileTo><m_nFormatTo>8192</m_nFormatTo>");

		oBuilder.WriteString(L"<m_sFontDir>");
		oBuilder.WriteEncodeXmlString(sFontDir);
		oBuilder.WriteString(L"</m_sFontDir>");

		oBuilder.WriteString(L"<m_sAllFontsPath>");
		oBuilder.WriteEncodeXmlString(sAllFonts);
		oBuilder.WriteString(L"</m_sAllFontsPath>");

		oBuilder.WriteString(L"<m_bIsNoBase64>true</m_bIsNoBase64>");
		oBuilder.WriteString(L"<m_sThemeDir>");
		oBuilder.WriteString(c_sThemeDir);
		oBuilder.WriteString(L"</m_sThemeDir><m_bDontSaveAdditional>true</m_bDontSaveAdditional>");
		oBuilder.WriteString(sParams);
		oBuilder.WriteString(sOptions);
		oBuilder.WriteString(L"</TaskQueueDataConvert>");

		sXml = oBuilder.GetData();

		NSPrivate::COwnedValues oOwned;
		oOwned.Set(eFileFrom, sFile);
		oOwned.Set(eFileTo, sFolder + L"/Editor.bin");
		oOwned.Set(eFormatTo, L"8192");
		oOwned.Set(eFontDir, sFontDir);
		oOwned.Set(eAllFontsPath, sAllFonts);
		oOwned.Set(eThemeDir, c_sThemeDir);
		oOwned.Set(eOptions, sOptions);
		return NSPrivate::CheckTask(sXml, oOwned, sError);
	}

	// The task of SaveFile: m_sFileFrom into m_sFileTo in the format m_nFormatTo.
	inline bool MakeSaveTask(const CSaveTask& oTask, std::wstring& sXml, std::wstring& sError)
	{
		sXml = L"";
		sError = L"";
		if (oTask.m_bServerMode && !IsPathInside(oTask.m_sFileTo, oTask.m_sOutputFolder))
		{
			sError = L"the save path must stay inside the output folder";
			return false;
		}

		const std::wstring sFontDir = NSFile::GetDirectoryName(oTask.m_sAllFonts);
		const std::wstring sFormatTo = std::to_wstring(oTask.m_nFormatTo);

		NSStringUtils::CStringBuilder oBuilder;
		oBuilder.WriteString(L"<?xml version=\"1.0\" encoding=\"utf-8\"?><TaskQueueDataConvert><m_sFileFrom>");
		oBuilder.WriteEncodeXmlString(oTask.m_sFileFrom);
		oBuilder.WriteString(L"</m_sFileFrom><m_sFileTo>");
		oBuilder.WriteEncodeXmlString(oTask.m_sFileTo);
		oBuilder.WriteString(L"</m_sFileTo><m_nFormatTo>");
		oBuilder.WriteString(sFormatTo);
		oBuilder.WriteString(L"</m_nFormatTo><m_sThemeDir>");
		oBuilder.WriteEncodeXmlString(c_sThemeDir);
		if (!oTask.m_bFromChanges)
			oBuilder.WriteString(L"</m_sThemeDir><m_bDontSaveAdditional>true</m_bDontSaveAdditional>");
		else
			oBuilder.WriteString(L"</m_sThemeDir><m_bFromChanges>true</m_bFromChanges><m_bDontSaveAdditional>true</m_bDontSaveAdditional>");
		oBuilder.WriteString(L"<m_nCsvTxtEncoding>46</m_nCsvTxtEncoding><m_nCsvDelimiter>4</m_nCsvDelimiter>");

		oBuilder.WriteString(L"<m_sFontDir>");
		oBuilder.WriteEncodeXmlString(sFontDir);
		oBuilder.WriteString(L"</m_sFontDir>");

		oBuilder.WriteString(L"<m_sAllFontsPath>");
		oBuilder.WriteEncodeXmlString(oTask.m_sAllFonts);
		oBuilder.WriteString(L"</m_sAllFontsPath>");

		oBuilder.WriteString(oTask.m_sParams);

		oBuilder.WriteString(L"<m_sTempDir>");
		oBuilder.WriteEncodeXmlString(oTask.m_sTempDir);
		oBuilder.WriteString(L"</m_sTempDir>");

		oBuilder.WriteString(oTask.m_sOptions);
		oBuilder.WriteString(oTask.m_sAddon);
		oBuilder.WriteString(L"</TaskQueueDataConvert>");

		sXml = oBuilder.GetData();

		NSPrivate::COwnedValues oOwned;
		oOwned.Set(eFileFrom, oTask.m_sFileFrom);
		oOwned.Set(eFileTo, oTask.m_sFileTo);
		oOwned.Set(eFormatTo, sFormatTo);
		oOwned.Set(eTempDir, oTask.m_sTempDir);
		oOwned.Set(eFontDir, sFontDir);
		oOwned.Set(eAllFontsPath, oTask.m_sAllFonts);
		oOwned.Set(eThemeDir, c_sThemeDir);
		oOwned.Set(eOptions, oTask.m_sOptions);
		return NSPrivate::CheckTask(sXml, oOwned, sError);
	}
}

#endif // DOCTRENDERER_X2T_PARAMS_H
