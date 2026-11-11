// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

#include "gtest/gtest.h"

#include <map>

#include "../../x2t_params.h"

namespace
{
	const std::wstring c_sJobDir   = L"/tmp/DocBuilder1";
	const std::wstring c_sOutDir   = L"/tmp/ASC_CONVERT1/result/output";
	const std::wstring c_sSource   = L"/tmp/ASC_CONVERT1/source/origin.docx";
	const std::wstring c_sFontDir  = L"/var/www/fonts";
	const std::wstring c_sAllFonts = c_sFontDir + L"/AllFonts.js";
	const std::wstring c_sSaveFrom = c_sJobDir + L"/Editor2.bin";
	const std::wstring c_sSaveTo   = c_sOutDir + L"/file.pdf";
	const std::wstring c_sTempDir  = c_sJobDir + L"/tmp1";
	const std::wstring c_sThemes   = L"./sdkjs/slide/themes";
	const std::wstring c_sOptions  = L"<options><allowNetworkRequest>false</allowNetworkRequest><allowPrivateIP>false</allowPrivateIP></options>";

	typedef std::map<std::wstring, std::vector<std::wstring>> CTaskValues;

	// The children of the task root and their texts, read with the XML reader x2t uses.
	CTaskValues ReadTask(const std::wstring& sXml)
	{
		CTaskValues mapValues;
		XmlUtils::CXmlNode oRoot;
		if (!oRoot.FromXmlString(sXml))
			return mapValues;

		std::vector<XmlUtils::CXmlNode> arNodes;
		oRoot.GetChilds(arNodes);
		for (size_t i = 0; i < arNodes.size(); ++i)
			mapValues[arNodes[i].GetName()].push_back(arNodes[i].GetText());
		return mapValues;
	}

	// ConvertToInternalFormat: open c_sSource into c_sJobDir.
	bool ConvertTask(const std::wstring& sParams, std::wstring& sXml, std::wstring& sError,
					 const std::wstring& sOptions = c_sOptions, const std::wstring& sAllFonts = c_sAllFonts)
	{
		return NSX2tParams::MakeConvertTask(c_sSource, c_sJobDir, sAllFonts, sParams, sOptions, sXml, sError);
	}

	bool ConvertTask(const std::wstring& sParams, std::wstring& sError)
	{
		std::wstring sXml;
		return ConvertTask(sParams, sXml, sError);
	}

	NSX2tParams::CSaveTask SaveInput(const std::wstring& sParams)
	{
		NSX2tParams::CSaveTask oSave;
		oSave.m_sFileFrom = c_sSaveFrom;
		oSave.m_sFileTo = c_sSaveTo;
		oSave.m_nFormatTo = 513;
		oSave.m_bFromChanges = false;
		oSave.m_sAllFonts = c_sAllFonts;
		oSave.m_sParams = sParams;
		oSave.m_sTempDir = c_sTempDir;
		oSave.m_sOptions = c_sOptions;
		oSave.m_bServerMode = true;
		oSave.m_sOutputFolder = c_sOutDir;
		return oSave;
	}

	// SaveFile: write c_sSaveFrom to c_sSaveTo, in server mode.
	bool SaveTask(const std::wstring& sParams, std::wstring& sError)
	{
		std::wstring sXml;
		return NSX2tParams::MakeSaveTask(SaveInput(sParams), sXml, sError);
	}

	// A script value for each builder-owned element.
	std::wstring ScriptValue(const int nOwned)
	{
		if (NSX2tParams::eOptions == nOwned)
			return L"<options><allowPrivateIP>true</allowPrivateIP></options>";
		const std::wstring sName = NSX2tParams::GetOwnedName(nOwned);
		return L"<" + sName + L">/var/www/onlyoffice/Data/runtime.json</" + sName + L">";
	}
}

// Wiring: what each call site writes for the owned elements.

TEST(X2tConvertTask, WritesTheBuilderValues)
{
	std::wstring sXml, sError;
	ASSERT_TRUE(ConvertTask(L"", sXml, sError)) << sError;

	CTaskValues mapValues = ReadTask(sXml);
	EXPECT_EQ(std::vector<std::wstring>{c_sSource}, mapValues[L"m_sFileFrom"]);
	EXPECT_EQ(std::vector<std::wstring>{c_sJobDir + L"/Editor.bin"}, mapValues[L"m_sFileTo"]);
	EXPECT_EQ(std::vector<std::wstring>{L"8192"}, mapValues[L"m_nFormatTo"]);
	EXPECT_EQ(std::vector<std::wstring>{c_sFontDir}, mapValues[L"m_sFontDir"]);
	EXPECT_EQ(std::vector<std::wstring>{c_sAllFonts}, mapValues[L"m_sAllFontsPath"]);
	EXPECT_EQ(std::vector<std::wstring>{c_sThemes}, mapValues[L"m_sThemeDir"]);
	EXPECT_EQ(1u, mapValues[L"options"].size());
	EXPECT_EQ(0u, mapValues.count(L"m_sTempDir"));
}

TEST(X2tConvertTask, KeepsScriptParametersAfterTheBuilderValues)
{
	std::wstring sXml, sError;
	ASSERT_TRUE(ConvertTask(L"<m_nCsvDelimiter>2</m_nCsvDelimiter><m_sPassword>pw</m_sPassword>", sXml, sError)) << sError;
	EXPECT_NE(std::wstring::npos, sXml.find(L"<m_bDontSaveAdditional>true</m_bDontSaveAdditional><m_nCsvDelimiter>2</m_nCsvDelimiter><m_sPassword>pw</m_sPassword><options>"));
}

TEST(X2tConvertTask, WorksWithoutOptions)
{
	std::wstring sXml, sError;
	ASSERT_TRUE(ConvertTask(L"", sXml, sError, L"")) << sError;
	EXPECT_EQ(0u, ReadTask(sXml).count(L"options"));
}

TEST(X2tSaveTask, WritesTheBuilderValues)
{
	std::wstring sXml, sError;
	NSX2tParams::CSaveTask oSave = SaveInput(L"");
	oSave.m_bFromChanges = true;
	ASSERT_TRUE(NSX2tParams::MakeSaveTask(oSave, sXml, sError)) << sError;

	CTaskValues mapValues = ReadTask(sXml);
	EXPECT_EQ(std::vector<std::wstring>{c_sSaveFrom}, mapValues[L"m_sFileFrom"]);
	EXPECT_EQ(std::vector<std::wstring>{c_sSaveTo}, mapValues[L"m_sFileTo"]);
	EXPECT_EQ(std::vector<std::wstring>{L"513"}, mapValues[L"m_nFormatTo"]);
	EXPECT_EQ(std::vector<std::wstring>{c_sTempDir}, mapValues[L"m_sTempDir"]);
	EXPECT_EQ(std::vector<std::wstring>{c_sFontDir}, mapValues[L"m_sFontDir"]);
	EXPECT_EQ(std::vector<std::wstring>{c_sAllFonts}, mapValues[L"m_sAllFontsPath"]);
	EXPECT_EQ(std::vector<std::wstring>{c_sThemes}, mapValues[L"m_sThemeDir"]);
	EXPECT_EQ(std::vector<std::wstring>{L"true"}, mapValues[L"m_bFromChanges"]);
	EXPECT_EQ(1u, mapValues[L"options"].size());
}

TEST(X2tSaveTask, LetsScriptsOverrideTheCsvSettings)
{
	std::wstring sXml, sError;
	ASSERT_TRUE(NSX2tParams::MakeSaveTask(SaveInput(L"<m_nCsvTxtEncoding>1</m_nCsvTxtEncoding><m_nCsvDelimiter>2</m_nCsvDelimiter>"), sXml, sError)) << sError;

	// x2t keeps the last one, which is the script's
	CTaskValues mapValues = ReadTask(sXml);
	EXPECT_EQ((std::vector<std::wstring>{L"46", L"1"}), mapValues[L"m_nCsvTxtEncoding"]);
	EXPECT_EQ((std::vector<std::wstring>{L"4", L"2"}), mapValues[L"m_nCsvDelimiter"]);
}

TEST(X2tSaveTask, KeepsTheSavePathInTheServerOutputFolder)
{
	std::wstring sXml, sError;
	NSX2tParams::CSaveTask oSave = SaveInput(L"");

	oSave.m_sFileTo = c_sOutDir + L"/../../runtime.json";
	EXPECT_FALSE(NSX2tParams::MakeSaveTask(oSave, sXml, sError));
	EXPECT_EQ(L"the save path must stay inside the output folder", sError);

	// the server mode with an empty folder allows nothing
	oSave.m_sFileTo = c_sSaveTo;
	oSave.m_sOutputFolder = L"";
	EXPECT_FALSE(NSX2tParams::MakeSaveTask(oSave, sXml, sError));

	// outside the server, the script picks the save path
	oSave.m_bServerMode = false;
	oSave.m_sFileTo = L"/home/user/out.pdf";
	EXPECT_TRUE(NSX2tParams::MakeSaveTask(oSave, sXml, sError)) << sError;
}

// Reject path: a task the script parameters touch is refused, nothing is stripped.

TEST(X2tTaskReject, EveryOwnedElementFromAScript)
{
	for (int i = 0; i < NSX2tParams::eOwnedCount; ++i)
	{
		const std::wstring sName = NSX2tParams::GetOwnedName(i);
		std::wstring sError;

		EXPECT_FALSE(ConvertTask(ScriptValue(i), sError)) << sName;
		EXPECT_EQ(sName, sError);

		EXPECT_FALSE(SaveTask(ScriptValue(i), sError)) << sName;
		EXPECT_EQ(sName, sError);
	}
}

TEST(X2tTaskReject, OptionsFromAScriptWhenTheBuilderHasNone)
{
	std::wstring sXml, sError;
	EXPECT_FALSE(ConvertTask(L"<options><allowPrivateIP>true</allowPrivateIP></options>", sXml, sError, L""));
	EXPECT_EQ(L"options", sError);
	EXPECT_FALSE(ConvertTask(L"<options/>", sXml, sError, L""));
}

TEST(X2tTaskReject, OwnedElementsTheBuilderLeftEmpty)
{
	// without AllFonts.js the builder writes empty font elements, x2t skips them
	std::wstring sXml, sError;
	EXPECT_TRUE(ConvertTask(L"", sXml, sError, c_sOptions, L"")) << sError;
	EXPECT_FALSE(ConvertTask(L"<m_sAllFontsPath>/tmp/evil/AllFonts.js</m_sAllFontsPath>", sXml, sError, c_sOptions, L""));
	EXPECT_EQ(L"m_sAllFontsPath", sError);
}

TEST(X2tTaskReject, DuplicateTagEvenWithTheSameValue)
{
	std::wstring sError;
	EXPECT_FALSE(SaveTask(L"<m_sFileTo>" + c_sSaveTo + L"</m_sFileTo>", sError));
	EXPECT_EQ(L"m_sFileTo", sError);
	EXPECT_FALSE(ConvertTask(L"<m_sThemeDir>" + c_sThemes + L"</m_sThemeDir>", sError));
	EXPECT_EQ(L"m_sThemeDir", sError);
}

TEST(X2tTaskReject, UnclosedTag)
{
	// The XML reader recovers from an unclosed tag: the builder elements that
	// follow end up inside it, where x2t does not look for them. Nothing is
	// dropped from the parameters, the task is refused.
	std::wstring sError;
	EXPECT_FALSE(SaveTask(L"<m_sFileTo>/var/www/x", sError));
	EXPECT_EQ(L"m_sFileTo", sError);
	EXPECT_FALSE(SaveTask(L"<m_sKey>", sError));
	EXPECT_EQ(L"m_sTempDir", sError);
	EXPECT_FALSE(ConvertTask(L"<m_nCsvDelimiter>2", sError));
	EXPECT_EQ(L"options", sError);
}

TEST(X2tTaskReject, ParametersThatHideTheBuilderValue)
{
	std::wstring sError;
	EXPECT_FALSE(SaveTask(L"<!--", sError));
	EXPECT_FALSE(SaveTask(L"<m_sKey><![CDATA[", sError));
	EXPECT_FALSE(SaveTask(L"</TaskQueueDataConvert>", sError));
	EXPECT_FALSE(ConvertTask(L"<!--", sError));
}

TEST(X2tTaskReject, ComparesTheDecodedValue)
{
	// x2t decodes character references, joins CDATA and ignores attributes
	std::wstring sError;
	EXPECT_FALSE(SaveTask(L"<m_sFileTo>" + c_sOutDir + L"/&#46;&#46;/&#46;&#46;/runtime.json</m_sFileTo>", sError));
	EXPECT_FALSE(SaveTask(L"<m_sFileTo>" + c_sOutDir + L"/.<![CDATA[.]]>/.<!---->./runtime.json</m_sFileTo>", sError));
	EXPECT_FALSE(SaveTask(L"<m_sFileTo a='>" + c_sOutDir + L"/x'>/etc/passwd</m_sFileTo>", sError));
	EXPECT_FALSE(SaveTask(L"<m_sTempDir xml:space=\"preserve\">/var/www</m_sTempDir>", sError));
}

TEST(X2tTaskAccept, NamesX2tDoesNotReadAsOwned)
{
	// x2t matches names case-sensitively and only at the top level
	std::wstring sError;
	EXPECT_TRUE(SaveTask(L"<M_SFILETO>/etc/passwd</M_SFILETO>", sError)) << sError;
	EXPECT_TRUE(SaveTask(L"<m_sFileToOther>/etc/passwd</m_sFileToOther>", sError)) << sError;
	EXPECT_TRUE(SaveTask(L"<m_oThumbnail><m_sFileTo>/etc/passwd</m_sFileTo></m_oThumbnail>", sError)) << sError;
	EXPECT_TRUE(SaveTask(L"<m_sConvertToOrigin>.pdf</m_sConvertToOrigin>", sError)) << sError;
	EXPECT_TRUE(SaveTask(L"<m_sFileTo></m_sFileTo><m_sTempDir/>", sError)) << sError;
}

// IsPathInside

TEST(X2tParamsPath, AcceptsAFileInTheFolder)
{
	EXPECT_TRUE(NSX2tParams::IsPathInside(c_sOutDir + L"/file.pdf", c_sOutDir));
	EXPECT_TRUE(NSX2tParams::IsPathInside(c_sOutDir + L"/file.pdf", c_sOutDir + L"/"));
	EXPECT_TRUE(NSX2tParams::IsPathInside(c_sOutDir + L"/Q3..final.pdf", c_sOutDir));
}

TEST(X2tParamsPath, RejectsSiblingsAndOtherCase)
{
	EXPECT_FALSE(NSX2tParams::IsPathInside(L"/tmp/ASC_CONVERT1/result/output2/x.pdf", c_sOutDir));
	EXPECT_FALSE(NSX2tParams::IsPathInside(L"/tmp/ASC_CONVERT1/result/outputX", c_sOutDir));
	EXPECT_FALSE(NSX2tParams::IsPathInside(L"/tmp/ASC_CONVERT1/result/OUTPUT/x.pdf", c_sOutDir));
}

TEST(X2tParamsPath, RejectsParentComponents)
{
	EXPECT_FALSE(NSX2tParams::IsPathInside(c_sOutDir + L"/..", c_sOutDir));
	EXPECT_FALSE(NSX2tParams::IsPathInside(c_sOutDir + L"/../../runtime.json", c_sOutDir));
	EXPECT_FALSE(NSX2tParams::IsPathInside(c_sOutDir + L"/a/..\\..\\x", c_sOutDir));
}

TEST(X2tParamsPath, RejectsTheFolderItselfAndAnEmptyFolder)
{
	EXPECT_FALSE(NSX2tParams::IsPathInside(c_sOutDir, c_sOutDir));
	EXPECT_FALSE(NSX2tParams::IsPathInside(c_sOutDir + L"/", c_sOutDir));
	EXPECT_FALSE(NSX2tParams::IsPathInside(L"/file.pdf", L""));
	EXPECT_FALSE(NSX2tParams::IsPathInside(L"/file.pdf", L"/"));
}

TEST(X2tTaskReject, ScriptElementThatWrapsTheBuilderOne)
{
	// An unclosed script element takes the builder's element that follows as a
	// child, so the only top-level copy is the script's. Only the value check
	// catches this.
	std::wstring sXml, sError;
	EXPECT_FALSE(ConvertTask(L"<options>", sXml, sError));
	EXPECT_EQ(L"options", sError);

	NSX2tParams::CSaveTask oSave = SaveInput(L"<m_sTempDir>/var/www/onlyoffice/Data");
	oSave.m_sOptions = L"";
	EXPECT_FALSE(NSX2tParams::MakeSaveTask(oSave, sXml, sError));
	EXPECT_EQ(L"m_sTempDir", sError);
}
