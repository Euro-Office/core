/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// The x2t task of each docbuilder call site: OpenFile, builderJS.OpenTmpFile
// of a script and SaveFile. The suite drives a CDocBuilder through its public
// API with an in-process converter (CDocBuilder::SetX2tConverter) that records
// each task instead of converting. Per call site it checks that convert
// parameters which set a builder-owned element stop the call before x2t runs,
// and that other parameters reach x2t, so a stopped call comes from the check.

#include "gtest/gtest.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include <unistd.h>

#include "docbuilder.h"

using namespace NSDoctRenderer;
namespace fs = std::filesystem;

namespace
{
	struct CTask
	{
		fs::path m_oParamsPath;
		std::string m_sXml;
	};

	// the tasks the converter received
	std::vector<CTask> g_arTasks;

	// Stands in for x2t: records the task and reports success.
	int RecordTask(const wchar_t* sParamsPath)
	{
		CTask oTask;
		oTask.m_oParamsPath = fs::path(std::wstring(sParamsPath));
		std::ifstream oFile(oTask.m_oParamsPath, std::ios::binary);
		oTask.m_sXml.assign(std::istreambuf_iterator<char>(oFile), std::istreambuf_iterator<char>());
		g_arTasks.push_back(oTask);
		return 0;
	}

	class CBuilderEnvironment : public testing::Environment
	{
	public:
		void SetUp() override
		{
			CDocBuilder::Initialize();
			CDocBuilder::SetX2tConverter(&RecordTask);
		}
		void TearDown() override
		{
			CDocBuilder::SetX2tConverter(nullptr);
			CDocBuilder::Dispose();
		}
	};

	testing::Environment* const g_pEnvironment = testing::AddGlobalTestEnvironment(new CBuilderEnvironment());

	// what a call site returns when it refuses the task, the x2t error code
	// for wrong convert parameters (AVS_FILEUTILS_ERROR_CONVERT_PARAMS)
	const int c_nRefused = 88;

	const std::wstring c_sCsvParams = L"<m_nCsvDelimiter>2</m_nCsvDelimiter>";
	const std::string c_sCsvParamsA = "<m_nCsvDelimiter>2</m_nCsvDelimiter>";

	void WriteFile(const fs::path& oPath, const std::string& sData)
	{
		std::ofstream oFile(oPath, std::ios::binary);
		oFile.write(sData.data(), (std::streamsize)sData.size());
	}

	std::wstring ToString(CDocBuilderValue oValue)
	{
		if (!oValue.IsString())
			return L"<no string>";
		CString oString = oValue.ToString();
		return std::wstring(oString.c_str());
	}

	std::vector<fs::path> Entries(const fs::path& oFolder)
	{
		std::vector<fs::path> arEntries;
		for (const fs::directory_entry& oEntry : fs::directory_iterator(oFolder))
			arEntries.push_back(oEntry.path());
		std::sort(arEntries.begin(), arEntries.end());
		return arEntries;
	}

	bool Has(const CTask& oTask, const std::string& sPart)
	{
		return std::string::npos != oTask.m_sXml.find(sPart);
	}
}

class X2tTaskCallSites : public testing::Test
{
protected:
	fs::path m_oRoot;
	CDocBuilder* m_pBuilder = nullptr;
	CDocBuilderContext* m_pContext = nullptr;

	fs::path Source() const { return m_oRoot / "source.rtf"; }
	fs::path Tmp() const { return m_oRoot / "tmp"; }
	fs::path SaveFolder() const { return m_oRoot / "save"; }

	// Convert parameters that set a builder-owned element. The builder removes
	// m_sFileFrom, m_sFileTo and m_sTempDir from the parameters before it
	// builds the task (RemoveUnsafeX2tParams), so these use the target format,
	// which it owns but leaves in the parameters for the check to find.
	static std::wstring OwnedParam() { return L"<m_nFormatTo>65</m_nFormatTo>"; }

	void SetUp() override
	{
		m_oRoot = fs::temp_directory_path() / ("doctrenderer_x2t_task_" + std::to_string(getpid()));
		fs::remove_all(m_oRoot);
		fs::create_directories(m_oRoot / "fonts");
		fs::create_directories(Tmp());
		fs::create_directories(SaveFolder());

		// a font list that exists, so the builder does not build one
		WriteFile(m_oRoot / "fonts" / "AllFonts.js", "");
		WriteFile(m_oRoot / "fonts" / "font_selection.bin", "");
		WriteFile(Source(), "{\\rtf1 text}");

		g_arTasks.clear();

		m_pBuilder = new CDocBuilder();
		m_pBuilder->SetProperty("--all-fonts-path", (m_oRoot / "fonts" / "AllFonts.js").wstring().c_str());
		m_pBuilder->SetTmpFolder(Tmp().wstring().c_str());
	}

	void TearDown() override
	{
		delete m_pContext;
		m_pContext = nullptr;
		delete m_pBuilder;
		m_pBuilder = nullptr;
		fs::remove_all(m_oRoot);
	}

	int OpenFile(const std::wstring& sParams)
	{
		return m_pBuilder->OpenFile(Source().wstring().c_str(), sParams.c_str());
	}

	// builderJS.OpenTmpFile(path, params), as a script calls it
	CDocBuilderValue OpenTmpFile(const std::wstring& sParams)
	{
		if (!m_pContext)
			m_pContext = new CDocBuilderContext(m_pBuilder->GetContext());
		return m_pContext->GetGlobal()["builderJS"].Call("OpenTmpFile",
			CDocBuilderValue(Source().wstring().c_str()), CDocBuilderValue(sParams.c_str()));
	}

	int SaveFile(const std::wstring& sPath, const wchar_t* sParams)
	{
		return m_pBuilder->SaveFile(L"pdf", sPath.c_str(), sParams);
	}

	// the folder of the first task, the job folder of an opened file
	fs::path JobFolder() const
	{
		return g_arTasks.empty() ? fs::path() : g_arTasks[0].m_oParamsPath.parent_path();
	}
};

TEST_F(X2tTaskCallSites, OpenFilePassesScriptParametersToX2t)
{
	ASSERT_EQ(0, OpenFile(c_sCsvParams));
	ASSERT_EQ(1u, g_arTasks.size());
	EXPECT_TRUE(Has(g_arTasks[0], c_sCsvParamsA));
}

TEST_F(X2tTaskCallSites, OpenFileRefusesParametersThatSetABuilderElement)
{
	EXPECT_EQ(c_nRefused, OpenFile(OwnedParam()));
	EXPECT_TRUE(g_arTasks.empty());

	// the job folder is removed
	EXPECT_TRUE(fs::is_empty(Tmp()));
}

TEST_F(X2tTaskCallSites, OpenTmpFilePassesScriptParametersToX2t)
{
	CDocBuilderValue oDocument = OpenTmpFile(c_sCsvParams);
	ASSERT_TRUE(oDocument.IsObject());
	EXPECT_TRUE(oDocument.Call("IsValid").ToBool());

	ASSERT_EQ(1u, g_arTasks.size());
	EXPECT_TRUE(Has(g_arTasks[0], c_sCsvParamsA));
	EXPECT_EQ(JobFolder().wstring(), ToString(oDocument.Call("GetFolder")));

	oDocument.Call("Close");
}

TEST_F(X2tTaskCallSites, OpenTmpFileRefusesParametersThatSetABuilderElement)
{
	CDocBuilderValue oDocument = OpenTmpFile(OwnedParam());
	ASSERT_TRUE(oDocument.IsObject());
	EXPECT_FALSE(oDocument.Call("IsValid").ToBool());
	EXPECT_TRUE(g_arTasks.empty());

	oDocument.Call("Close");
}

TEST_F(X2tTaskCallSites, SaveFilePassesScriptParametersToX2t)
{
	ASSERT_EQ(0, OpenFile(L""));

	const fs::path oTarget = SaveFolder() / "file.pdf";
	ASSERT_EQ(0, SaveFile(oTarget.wstring(), c_sCsvParams.c_str()));
	ASSERT_EQ(2u, g_arTasks.size());
	EXPECT_TRUE(Has(g_arTasks[1], c_sCsvParamsA));
	EXPECT_TRUE(Has(g_arTasks[1], "<m_sFileTo>" + oTarget.string() + "</m_sFileTo>"));
}

TEST_F(X2tTaskCallSites, SaveFileRefusesParametersThatSetABuilderElement)
{
	ASSERT_EQ(0, OpenFile(L""));
	ASSERT_EQ(1u, g_arTasks.size());
	const std::vector<fs::path> arJobBefore = Entries(JobFolder());

	const std::wstring sParams = OwnedParam();
	EXPECT_EQ(c_nRefused, SaveFile((SaveFolder() / "file.pdf").wstring(), sParams.c_str()));
	EXPECT_EQ(1u, g_arTasks.size());

	// the temporary folder of the save is removed
	EXPECT_EQ(arJobBefore, Entries(JobFolder()));
}

TEST_F(X2tTaskCallSites, SaveFileKeepsTheSavePathInTheServerFolder)
{
	ASSERT_EQ(0, OpenFile(L""));

	// What docbuilder does for --save-use-only-names on a server: the save
	// path is the folder and the file name of the script's path.
	// This also turns on the process-wide server mode (CServerInstance), and
	// the builder offers no call to turn it off again, so it stays on for the
	// tests that run after this one.
	m_pBuilder->SetProperty("--save-use-only-names", SaveFolder().wstring().c_str());

	EXPECT_EQ(c_nRefused, SaveFile(L"folder/..", nullptr));
	EXPECT_EQ(1u, g_arTasks.size());

	ASSERT_EQ(0, SaveFile(L"/elsewhere/file.pdf", nullptr));
	ASSERT_EQ(2u, g_arTasks.size());
	EXPECT_TRUE(Has(g_arTasks[1], "<m_sFileTo>" + (SaveFolder() / "file.pdf").string() + "</m_sFileTo>"));
}
