// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef DOCBUILDER_X2T_PARAMS_H
#define DOCBUILDER_X2T_PARAMS_H

#include <string>
#include <vector>
#include "../common/File.h"
#include "../common/StringBuilder.h"
#include "../xml/include/xmlutils.h"

// Builds and checks the task file the doc builder hands to x2t.
//
// Scripts pass extra convert parameters that end up in the same task file as
// the elements the builder writes. x2t reads the task in
// InputParams::FromXmlNode (X2tConverter/src/cextracttools.h): for a plain
// element the last non-empty value wins, and for <options> NSProcessEnv keeps
// the first value of each key, so the script block, which comes first, would
// win over the builder's. The elements below must therefore only ever come
// from the builder. A task where the script parameters set one of them, or
// hide the builder's own value, is rejected. The builder drops m_sFileFrom,
// m_sFileTo and m_sTempDir from the script parameters before (upstream's
// RemoveUnsafeX2tParams in docbuilder_p.h), so for those three this check is
// a second line; nothing else is stripped.
namespace NSX2tParams
{
	// The elements only the builder may set. To protect another element, add it
	// here and write it with CTaskWriter::WriteOwned.
	enum EOwned
	{
		eFileFrom = 0,          // file x2t reads
		eFileTo,                // file x2t writes
		eTempDir,               // folder x2t writes its temporary files to
		eFontDir,               // folder x2t reads fonts from
		eAllFontsPath,          // font list x2t reads
		eThemeDir,              // folder x2t reads presentation themes from
		eCmapDir,               // folder x2t reads PDF cmaps from, not written by the builder
		eSigningKeyStorePath,   // key x2t signs PDF forms with, not written by the builder
		eOptions,               // network options from --options (allowNetworkRequest, allowPrivateIP, proxy)
		eOwnedCount
	};

	inline const wchar_t* GetOwnedName(const int nOwned)
	{
		static const wchar_t* const c_arNames[eOwnedCount] = {
			L"m_sFileFrom",
			L"m_sFileTo",
			L"m_sTempDir",
			L"m_sFontDir",
			L"m_sAllFontsPath",
			L"m_sThemeDir",
			L"m_sCmapDir",
			L"m_sSigningKeyStorePath",
			L"options"
		};
		return (nOwned >= 0 && nOwned < eOwnedCount) ? c_arNames[nOwned] : L"";
	}

	inline int FindOwned(const std::wstring& sName)
	{
		for (int i = 0; i < eOwnedCount; ++i)
		{
			if (sName == GetOwnedName(i))
				return i;
		}
		return -1;
	}

	// The value of an element as x2t sees it. A plain element counts only with
	// non-empty text, like in x2t. <options> always counts, and its value is the
	// list of name and text pairs that NSProcessEnv::Load reads from it.
	inline bool GetX2tValue(XmlUtils::CXmlNode& oNode, const int nOwned, std::wstring& sValue)
	{
		sValue = L"";
		if (eOptions != nOwned)
			return oNode.GetTextIfExist(sValue);

		std::vector<XmlUtils::CXmlNode> arChilds;
		if (oNode.GetChilds(arChilds))
		{
			for (size_t i = 0; i < arChilds.size(); ++i)
			{
				sValue += arChilds[i].GetName();
				sValue += L'\n';
				sValue += arChilds[i].GetText();
				sValue += L'\n';
			}
		}
		return true;
	}

	// Checks the task the way x2t reads it: each owned element is there exactly
	// once with the value the builder wrote, and the ones the builder did not
	// write are not there at all. A task that does not parse fails, as it does
	// in x2t. On failure sError names the element (or says the task is invalid).
	inline bool CheckTask(const std::wstring& sXml, const std::wstring* arExpected, const bool* arWritten, std::wstring& sError)
	{
		sError = L"";

		XmlUtils::CXmlNode oRoot;
		if (!oRoot.FromXmlString(sXml))
		{
			sError = L"the task is not valid XML";
			return false;
		}

		int arCount[eOwnedCount] = {0};
		std::vector<XmlUtils::CXmlNode> arNodes;
		if (oRoot.GetChilds(arNodes))
		{
			for (size_t i = 0; i < arNodes.size(); ++i)
			{
				XmlUtils::CXmlNode& oNode = arNodes[i];
				if (!oNode.IsValid())
					continue;

				const int nOwned = FindOwned(oNode.GetName());
				if (nOwned < 0)
					continue;

				std::wstring sValue;
				if (!GetX2tValue(oNode, nOwned, sValue))
					continue;

				if (!arWritten[nOwned] || sValue != arExpected[nOwned] || ++arCount[nOwned] > 1)
				{
					sError = GetOwnedName(nOwned);
					return false;
				}
			}
		}

		for (int i = 0; i < eOwnedCount; ++i)
		{
			if (arWritten[i] && 1 != arCount[i])
			{
				sError = GetOwnedName(i);
				return false;
			}
		}

		return true;
	}

	// Writes a task and remembers what it wrote for the owned elements, so the
	// check compares against exactly the values that went into the file.
	class CTaskWriter
	{
	private:
		NSStringUtils::CStringBuilder m_oBuilder;
		std::wstring m_arExpected[eOwnedCount];
		bool m_arWritten[eOwnedCount];

	public:
		CTaskWriter()
		{
			for (int i = 0; i < eOwnedCount; ++i)
				m_arWritten[i] = false;
			m_oBuilder.WriteString(L"<?xml version=\"1.0\" encoding=\"utf-8\"?><TaskQueueDataConvert>");
		}

		void WriteOwned(const EOwned eOwned, const std::wstring& sValue)
		{
			const std::wstring sName = GetOwnedName(eOwned);
			m_oBuilder.WriteString(L"<" + sName + L">");
			m_oBuilder.WriteEncodeXmlString(sValue);
			m_oBuilder.WriteString(L"</" + sName + L">");

			// x2t skips an empty element, so with an empty value there must be
			// no other value for it in the task either
			m_arWritten[eOwned] = !sValue.empty();
			m_arExpected[eOwned] = sValue;
		}

		// sOptions is the <options> block from NSProcessEnv::Save(), or empty.
		void WriteOptions(const std::wstring& sOptions)
		{
			if (sOptions.empty())
				return;

			m_oBuilder.WriteString(sOptions);

			XmlUtils::CXmlNode oNode;
			m_arWritten[eOptions] = true;
			if (oNode.FromXmlString(sOptions))
				GetX2tValue(oNode, eOptions, m_arExpected[eOptions]);
		}

		// Builder elements that scripts may override, and the script parameters.
		void WriteRaw(const std::wstring& sXml)
		{
			m_oBuilder.WriteString(sXml);
		}

		// Closes the task and checks it, see CheckTask.
		bool Finish(std::wstring& sXml, std::wstring& sError)
		{
			m_oBuilder.WriteString(L"</TaskQueueDataConvert>");
			sXml = m_oBuilder.GetData();
			return CheckTask(sXml, m_arExpected, m_arWritten, sError);
		}
	};

	// True when sPath lies below sDirectory: the directory itself, a separator,
	// then a name, with no path component equal to "..". The compare is exact,
	// so a sibling such as "output2" or "OUTPUT" next to "output" is outside.
	inline bool IsPathInside(const std::wstring& sPath, const std::wstring& sDirectory)
	{
		std::wstring sDir = sDirectory;
		while (!sDir.empty() && (L'/' == sDir[sDir.length() - 1] || L'\\' == sDir[sDir.length() - 1]))
			sDir = sDir.substr(0, sDir.length() - 1);

		if (sDir.empty() || sPath.length() <= sDir.length() + 1 || 0 != sPath.compare(0, sDir.length(), sDir))
			return false;

		const wchar_t chSeparator = sPath[sDir.length()];
		if (L'/' != chSeparator && L'\\' != chSeparator)
			return false;

		size_t nStart = sDir.length() + 1;
		while (nStart <= sPath.length())
		{
			size_t nEnd = sPath.find_first_of(L"/\\", nStart);
			if (std::wstring::npos == nEnd)
				nEnd = sPath.length();
			if (0 == sPath.compare(nStart, nEnd - nStart, L".."))
				return false;
			nStart = nEnd + 1;
		}

		return true;
	}

	// The task ConvertToInternalFormat runs to open sFileFrom into sFolder/Editor.bin.
	inline bool MakeConvertTask(const std::wstring& sFileFrom, const std::wstring& sFolder, const std::wstring& sAllFonts,
								const std::wstring& sParams, const std::wstring& sOptions,
								std::wstring& sXml, std::wstring& sError)
	{
		CTaskWriter oTask;
		oTask.WriteOwned(eFileFrom, sFileFrom);
		oTask.WriteOwned(eFileTo, sFolder + L"/Editor.bin");
		oTask.WriteRaw(L"<m_nFormatTo>8192</m_nFormatTo>");
		oTask.WriteOwned(eFontDir, NSFile::GetDirectoryName(sAllFonts));
		oTask.WriteOwned(eAllFontsPath, sAllFonts);
		oTask.WriteRaw(L"<m_bIsNoBase64>true</m_bIsNoBase64>");
		oTask.WriteOwned(eThemeDir, L"./sdkjs/slide/themes");
		oTask.WriteRaw(L"<m_bDontSaveAdditional>true</m_bDontSaveAdditional>");
		oTask.WriteRaw(sParams);
		oTask.WriteOptions(sOptions);
		return oTask.Finish(sXml, sError);
	}

	// What SaveFile puts into its task.
	struct CSaveTask
	{
		std::wstring m_sFileFrom;
		std::wstring m_sFileTo;
		int m_nFormatTo;
		bool m_bFromChanges;
		std::wstring m_sAllFonts;
		std::wstring m_sParams;     // script parameters
		std::wstring m_sTempDir;
		std::wstring m_sOptions;    // NSProcessEnv::Save()
		std::wstring m_sAddon;
		bool m_bServerMode;         // m_sFileTo then has to be below m_sOutputFolder
		std::wstring m_sOutputFolder;

		CSaveTask() : m_nFormatTo(0), m_bFromChanges(false), m_bServerMode(false) {}
	};

	// The task SaveFile runs. The CSV settings come before the script parameters
	// on purpose, scripts pick their own.
	inline bool MakeSaveTask(const CSaveTask& oSave, std::wstring& sXml, std::wstring& sError)
	{
		CTaskWriter oTask;
		oTask.WriteOwned(eFileFrom, oSave.m_sFileFrom);
		oTask.WriteOwned(eFileTo, oSave.m_sFileTo);
		oTask.WriteRaw(L"<m_nFormatTo>" + std::to_wstring(oSave.m_nFormatTo) + L"</m_nFormatTo>");
		oTask.WriteOwned(eThemeDir, L"./sdkjs/slide/themes");
		if (oSave.m_bFromChanges)
			oTask.WriteRaw(L"<m_bFromChanges>true</m_bFromChanges>");
		oTask.WriteRaw(L"<m_bDontSaveAdditional>true</m_bDontSaveAdditional>");
		oTask.WriteRaw(L"<m_nCsvTxtEncoding>46</m_nCsvTxtEncoding><m_nCsvDelimiter>4</m_nCsvDelimiter>");
		oTask.WriteOwned(eFontDir, NSFile::GetDirectoryName(oSave.m_sAllFonts));
		oTask.WriteOwned(eAllFontsPath, oSave.m_sAllFonts);
		oTask.WriteRaw(oSave.m_sParams);
		oTask.WriteOwned(eTempDir, oSave.m_sTempDir);
		oTask.WriteOptions(oSave.m_sOptions);
		oTask.WriteRaw(oSave.m_sAddon);

		if (!oTask.Finish(sXml, sError))
			return false;

		// the save path comes from the script, the server keeps it in its output folder
		if (oSave.m_bServerMode && !IsPathInside(oSave.m_sFileTo, oSave.m_sOutputFolder))
		{
			sError = L"the save path must stay inside the output folder";
			return false;
		}

		return true;
	}
}

#endif // DOCBUILDER_X2T_PARAMS_H
