/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

// Tests for the FreeType based font engine in libgraphics (CApplicationFonts,
// CFontManager). The EOTest* fonts come from fonts/generate.py and have
// exactly known metrics; the Type 1 font is Nimbus Sans from PdfFile.

#include "gtest/gtest.h"

#include "../../graphics/pro/Fonts.h"
#include "../ApplicationFontsWorker.h"
#include "../../common/Directory.h"
#include "../ApplicationFonts.h"
#include "../FontReplacements.h"
#include "../../common/File.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace
{
	std::wstring ToWString(const char* sUtf8)
	{
		return NSFile::CUtf8Converter::GetUnicodeStringFromUTF8((BYTE*)sUtf8, (LONG)strlen(sUtf8));
	}

	std::wstring FontPath(const char* sName)
	{
		return ToWString(FONTENGINE_TEST_FONTS_DIR) + L"/" + ToWString(sName);
	}

	std::wstring Type1Path()
	{
		return ToWString(FONTENGINE_TEST_TYPE1_FONT);
	}

	template<typename T>
	struct CRelease
	{
		void operator()(T* p) const { if (p) p->Release(); }
	};
	template<typename T>
	using CPtr = std::unique_ptr<T, CRelease<T>>;
}

class CFontEngineTest : public ::testing::Test
{
protected:
	static void SetUpTestSuite()
	{
		std::vector<std::wstring> arFiles = {
			FontPath("EOTestTrueType.ttf"),
			FontPath("EOTestCFF.otf"),
			Type1Path()
		};
		s_pApplication = NSFonts::NSApplication::Create();
		// flag 1: list OpenType (CFF) fonts too, not only TrueType
		s_pApplication->InitializeFromArrayFiles(arFiles, 1);
	}

	static void TearDownTestSuite()
	{
		RELEASEINTERFACE(s_pApplication);
	}

	static NSFonts::CFontInfo* FindInList(const std::wstring& sPath, NSFonts::IApplicationFonts* pApplication = s_pApplication)
	{
		std::vector<NSFonts::CFontInfo*>* pFonts = pApplication->GetList()->GetFonts();
		for (NSFonts::CFontInfo* pInfo : *pFonts)
		{
			if (pInfo->m_wsFontPath == sPath)
				return pInfo;
		}
		return NULL;
	}

	static CPtr<NSFonts::IFontManager> LoadFont(const std::wstring& sPath)
	{
		CPtr<NSFonts::IFontManager> pManager(s_pApplication->GenerateFontManager());
		// 100 pt at 72 dpi: one em is 100 px, so 1000 font units are 100 px
		if (!pManager->LoadFontFromFile(sPath, 0, 100, 72, 72))
			return nullptr;
		pManager->AfterLoad();
		return pManager;
	}

	static NSFonts::IApplicationFonts* s_pApplication;
};

NSFonts::IApplicationFonts* CFontEngineTest::s_pApplication = NULL;

// The font list reads localized family names straight from FreeType's
// internal sfnt name table (CFontList::Add)
TEST_F(CFontEngineTest, FontListReadsSfntFamilyNames)
{
	struct
	{
		const char* sFile;
		const wchar_t* sFamily;
		const wchar_t* sGermanFamily;
		NSFonts::EFontFormat eFormat;
	} arCases[] = {
		{"EOTestTrueType.ttf", L"EO Test TrueType", L"EO Testschrift TT", NSFonts::fontTrueType},
		{"EOTestCFF.otf", L"EO Test CFF", L"EO Testschrift CFF", NSFonts::fontOpenType},
	};

	for (const auto& oCase : arCases)
	{
		SCOPED_TRACE(oCase.sFile);
		NSFonts::CFontInfo* pInfo = FindInList(FontPath(oCase.sFile));
		ASSERT_NE(nullptr, pInfo);
		EXPECT_EQ(oCase.sFamily, pInfo->m_wsFontName);
		EXPECT_EQ(L"Regular", pInfo->m_wsStyle);
		EXPECT_EQ(oCase.eFormat, pInfo->m_eFontFormat);
		EXPECT_EQ(800, pInfo->m_shAscent);
		EXPECT_EQ(-200, pInfo->m_shDescent);
		EXPECT_NE(pInfo->names.end(), std::find(pInfo->names.begin(), pInfo->names.end(), std::wstring(oCase.sGermanFamily)));
	}
}

// WOFF2 needs the brotli decoder. Listed on its own: next to the .ttf it would
// be merged as the same family and style.
TEST_F(CFontEngineTest, FontListReadsWoff2Font)
{
	std::vector<std::wstring> arFiles = {FontPath("EOTestTrueType.woff2")};
	CPtr<NSFonts::IApplicationFonts> pApplication(NSFonts::NSApplication::Create());
	pApplication->InitializeFromArrayFiles(arFiles);

	NSFonts::CFontInfo* pInfo = FindInList(arFiles[0], pApplication.get());
	ASSERT_NE(nullptr, pInfo);
	EXPECT_EQ(L"EO Test TrueType", pInfo->m_wsFontName);
	EXPECT_EQ(NSFonts::fontTrueType, pInfo->m_eFontFormat);
	EXPECT_NE(pInfo->names.end(), std::find(pInfo->names.begin(), pInfo->names.end(), std::wstring(L"EO Testschrift TT")));
}

// Only sfnt fonts go into the font list; Type 1 fonts are loaded directly
TEST_F(CFontEngineTest, FontListSkipsType1Font)
{
	EXPECT_EQ(nullptr, FindInList(Type1Path()));
}

// Old OpenOffice/LibreOffice documents ask for StarSymbol; OpenSymbol is the
// same font renamed, so it must win over an unrelated font (CFontListNamePicker)
TEST_F(CFontEngineTest, PicksOpenSymbolForStarSymbol)
{
	std::vector<std::wstring> arFiles = {FontPath("EOTestTrueType.ttf"), FontPath("EOTestCFF.otf")};
	CPtr<NSFonts::IApplicationFonts> pApplication(NSFonts::NSApplication::Create());
	pApplication->InitializeFromArrayFiles(arFiles, 1);

	std::vector<NSFonts::CFontInfo*>* pFonts = pApplication->GetList()->GetFonts();
	ASSERT_EQ(2u, pFonts->size());
	// The fixtures differ only in name, so on a name tie the first font wins
	NSFonts::CFontInfo* pOther = pFonts->front();
	NSFonts::CFontInfo* pOpenSymbol = pFonts->back();
	pOther->names.clear();
	pOpenSymbol->m_wsFontName = L"OpenSymbol";
	pOpenSymbol->names.clear();

	auto Pick = [&](const wchar_t* sName) {
		NSFonts::CFontSelectFormat oSelect;
		oSelect.wsName = new std::wstring(sName);
		return pApplication->GetList()->GetByParams(oSelect, false);
	};

	EXPECT_EQ(pOther, Pick(L"NoSuchFont"));
	EXPECT_EQ(pOpenSymbol, Pick(L"Wingdings"));
	EXPECT_EQ(pOpenSymbol, Pick(L"StarSymbol"));
}

struct CSfntFontParam
{
	const char* sFile;
	const wchar_t* sFamily;
	const wchar_t* sType;
};

void PrintTo(const CSfntFontParam& oParam, std::ostream* pStream)
{
	*pStream << oParam.sFile;
}

class CSfntFontTest : public CFontEngineTest, public ::testing::WithParamInterface<CSfntFontParam> {};

TEST_P(CSfntFontTest, LoadsFontWithExactMetrics)
{
	CPtr<NSFonts::IFontManager> pManager = LoadFont(FontPath(GetParam().sFile));
	ASSERT_NE(nullptr, pManager);

	EXPECT_EQ(GetParam().sType, pManager->GetFontType()); // FT_Get_X11_Font_Format
	EXPECT_EQ(GetParam().sFamily, pManager->GetName());
	EXPECT_EQ(1000, pManager->GetUnitsPerEm());
	EXPECT_EQ(800, pManager->GetAscender());
	EXPECT_EQ(-200, pManager->GetDescender());

	// head.yMin / yMax via the internal TT_Face
	double dMin = 0, dMax = 0;
	pManager->GetLimitsY(dMin, dMax);
	EXPECT_EQ(-100, dMin);
	EXPECT_EQ(750, dMax);

	// units per em and OS/2 win metrics via FT_Get_Sfnt_Table
	double dUnitsPerEm = 0, dAscent = 0, dDescent = 0;
	pManager->GetFace(dUnitsPerEm, dAscent, dDescent);
	EXPECT_EQ(1000, dUnitsPerEm);
	EXPECT_EQ(900, dAscent);
	EXPECT_EQ(-250, dDescent);
}

TEST_P(CSfntFontTest, MapsCharactersAndMeasuresAdvances)
{
	CPtr<NSFonts::IFontManager> pManager = LoadFont(FontPath(GetParam().sFile));
	ASSERT_NE(nullptr, pManager);

	EXPECT_EQ(2u, pManager->GetGIDByUnicode('A'));
	EXPECT_EQ(3u, pManager->GetGIDByUnicode('B'));
	EXPECT_EQ(4u, pManager->GetGIDByUnicode(0x4E00));
	EXPECT_EQ(0u, pManager->GetGIDByUnicode('Z'));

	EXPECT_NEAR(25, pManager->MeasureChar2(' ').fAdvanceX, 0.5);
	EXPECT_NEAR(60, pManager->MeasureChar2('A').fAdvanceX, 0.5);
	EXPECT_NEAR(70, pManager->MeasureChar2('B').fAdvanceX, 0.5);
	EXPECT_NEAR(100, pManager->MeasureChar2(0x4E00).fAdvanceX, 0.5);
}

TEST_P(CSfntFontTest, RendersGlyphOutlines)
{
	CPtr<NSFonts::IFontManager> pManager = LoadFont(FontPath(GetParam().sFile));
	ASSERT_NE(nullptr, pManager);

	// "A" is the square (100,0)-(500,700) in font units
	TBBoxAdvance oA = pManager->MeasureChar2('A');
	EXPECT_NEAR(10, oA.box.fMinX, 1);
	EXPECT_NEAR(50, oA.box.fMaxX, 1);
	EXPECT_NEAR(70, std::max(oA.box.fMaxY, oA.box.fMinY) - std::min(oA.box.fMaxY, oA.box.fMinY), 1);
}

INSTANTIATE_TEST_SUITE_P(Formats, CSfntFontTest, ::testing::Values(
	CSfntFontParam{"EOTestTrueType.ttf", L"EO Test TrueType", L"TrueType"},
	CSfntFontParam{"EOTestTrueType.woff2", L"EO Test TrueType", L"TrueType"}, // brotli
	CSfntFontParam{"EOTestCFF.otf", L"EO Test CFF", L"CFF"}),
	[](const ::testing::TestParamInfo<CSfntFontParam>& oInfo) {
		std::string sName = oInfo.param.sFile;
		std::replace(sName.begin(), sName.end(), '.', '_');
		return sName;
	});

TEST_F(CFontEngineTest, LoadsType1Font)
{
	CPtr<NSFonts::IFontManager> pManager = LoadFont(Type1Path());
	ASSERT_NE(nullptr, pManager);

	EXPECT_EQ(L"Type 1", pManager->GetFontType());
	EXPECT_EQ(L"Nimbus Sans", pManager->GetName());
	EXPECT_EQ(1000, pManager->GetUnitsPerEm());
	EXPECT_NE(0u, pManager->GetGIDByUnicode('A'));
	// Helvetica-compatible metrics: "A" is 667 units wide
	EXPECT_NEAR(66.7, pManager->MeasureChar2('A').fAdvanceX, 1);
}

TEST_F(CFontEngineTest, FailsOnMissingOrInvalidFont)
{
	CPtr<NSFonts::IFontManager> pManager(s_pApplication->GenerateFontManager());
	EXPECT_FALSE(pManager->LoadFontFromFile(FontPath("does-not-exist.ttf"), 0, 100, 72, 72));
	EXPECT_FALSE(pManager->LoadFontFromFile(FontPath("generate.py"), 0, 100, 72, 72));
}

// COLRv1 color glyphs (CFontFile::GetColorGlyphRGBA). EOTestColrV1.ttf has
// full-em squares: U+E000 solid red, U+E001 linear red to blue left to right,
// U+E002 green with an inner square (250..750) in the text color.
class CColrV1Test : public CFontEngineTest
{
protected:
	struct CPixels
	{
		BYTE* pData = nullptr;
		int nLeft = 0, nTop = 0, nWidth = 0, nHeight = 0;
		~CPixels() { delete[] pData; }
		const BYTE* At(int x, int y) const { return pData + 4 * (y * nWidth + x); }
	};

	static bool Render(NSFonts::IFontManager* pManager, int nUnicode, unsigned int unForeground, CPixels& oPixels, double dPixelsPerEm = 100)
	{
		unsigned int unGID = pManager->GetGIDByUnicode(nUnicode);
		oPixels.pData = pManager->GetFile()->GetColorGlyphRGBA(unGID, dPixelsPerEm, unForeground, oPixels.nLeft, oPixels.nTop, oPixels.nWidth, oPixels.nHeight);
		return oPixels.pData != nullptr;
	}

	static void ExpectColor(const BYTE* p, int r, int g, int b, int a, int nTolerance = 2)
	{
		EXPECT_NEAR(r, p[0], nTolerance);
		EXPECT_NEAR(g, p[1], nTolerance);
		EXPECT_NEAR(b, p[2], nTolerance);
		EXPECT_NEAR(a, p[3], nTolerance);
	}
};

TEST_F(CColrV1Test, DetectsColorFont)
{
	CPtr<NSFonts::IFontManager> pColor = LoadFont(FontPath("EOTestColrV1.ttf"));
	CPtr<NSFonts::IFontManager> pPlain = LoadFont(FontPath("EOTestTrueType.ttf"));
	ASSERT_NE(nullptr, pColor);
	ASSERT_NE(nullptr, pPlain);
	EXPECT_TRUE(pColor->GetFile()->HasColorGlyphs());
	EXPECT_FALSE(pPlain->GetFile()->HasColorGlyphs());

	CPixels oPixels;
	EXPECT_FALSE(Render(pPlain.get(), 'A', 0x000000FF, oPixels));
}

TEST_F(CColrV1Test, RendersSolidFill)
{
	CPtr<NSFonts::IFontManager> pManager = LoadFont(FontPath("EOTestColrV1.ttf"));
	ASSERT_NE(nullptr, pManager);

	CPixels oPixels;
	ASSERT_TRUE(Render(pManager.get(), 0xE000, 0x000000FF, oPixels));
	// 1000 units at 100 px per em, from the baseline up
	EXPECT_EQ(0, oPixels.nLeft);
	EXPECT_EQ(100, oPixels.nTop);
	EXPECT_EQ(100, oPixels.nWidth);
	EXPECT_EQ(100, oPixels.nHeight);
	ExpectColor(oPixels.At(50, 50), 255, 0, 0, 255);
}

TEST_F(CColrV1Test, RendersLinearGradient)
{
	CPtr<NSFonts::IFontManager> pManager = LoadFont(FontPath("EOTestColrV1.ttf"));
	ASSERT_NE(nullptr, pManager);

	CPixels oPixels;
	ASSERT_TRUE(Render(pManager.get(), 0xE001, 0x000000FF, oPixels));
	ExpectColor(oPixels.At(0, 50), 252, 0, 3, 255, 4);
	ExpectColor(oPixels.At(99, 50), 3, 0, 252, 255, 4);
	ExpectColor(oPixels.At(50, 10), 127, 0, 127, 255, 4);
}

TEST_F(CColrV1Test, UsesTextColorForForegroundPaletteIndex)
{
	CPtr<NSFonts::IFontManager> pManager = LoadFont(FontPath("EOTestColrV1.ttf"));
	ASSERT_NE(nullptr, pManager);

	CPixels oPixels;
	ASSERT_TRUE(Render(pManager.get(), 0xE002, 0x3366CCFF, oPixels));
	ExpectColor(oPixels.At(10, 10), 0, 255, 0, 255);
	ExpectColor(oPixels.At(50, 50), 0x33, 0x66, 0xCC, 255);
}

// allfontsgen hands code points from U+1F000 to the color font, although the
// smaller text fixtures rank higher; U+2764 keeps its text presentation
TEST(CFontRangesTest, ColorFontWinsEmojiFallback)
{
	std::wstring sDir = NSDirectory::CreateDirectoryWithUniqueName(NSDirectory::GetTempPath());
	ASSERT_FALSE(sDir.empty());

	CApplicationFontsWorker oWorker;
	oWorker.m_bIsUseSystemFonts = false;
	oWorker.m_bIsUseOpenType = true;
	oWorker.m_bIsNeedThumbnails = false;
	oWorker.m_arAdditionalFolders = { ToWString(FONTENGINE_TEST_FONTS_DIR) };
	oWorker.m_sDirectory = sDir;
	oWorker.m_sAllFontsJSPath = sDir + L"/AllFonts.js";

	NSFonts::IApplicationFonts* pFonts = oWorker.Check();
	ASSERT_NE(nullptr, pFonts);
	EXPECT_EQ(L"EO Test COLRv1", pFonts->GetFontBySymbol(0x1F600));
	EXPECT_NE(L"EO Test COLRv1", pFonts->GetFontBySymbol(0x2764));
	EXPECT_FALSE(pFonts->GetFontBySymbol(0x2764).empty());

	RELEASEINTERFACE(pFonts);
	NSDirectory::DeleteDirectory(sDir);
}

// The administrator's font replacements become names of the replacing fonts
class CFontReplacementsTest : public ::testing::Test
{
protected:
	void SetUp() override
	{
		m_sDir = NSDirectory::CreateDirectoryWithUniqueName(NSDirectory::GetTempPath());
		ASSERT_FALSE(m_sDir.empty());
		NSDirectory::CreateDirectory(m_sDir + L"/web");
	}
	void TearDown() override
	{
		NSDirectory::DeleteDirectory(m_sDir);
	}

	std::string Generate(const std::string& sReplacements, bool bIsWeb = false)
	{
		NSFile::CFileBinary oFile;
		oFile.CreateFileW(m_sDir + L"/replacements.txt");
		oFile.WriteFile((BYTE*)sReplacements.c_str(), (DWORD)sReplacements.length());
		oFile.CloseFile();
		return GenerateFrom(m_sDir + L"/replacements.txt", bIsWeb);
	}

	// Runs the generator as allfontsgen does and returns what AllFonts.js says about the list
	std::string GenerateFrom(const std::wstring& sReplacementsPath, bool bIsWeb = false)
	{
		CApplicationFontsWorker oWorker;
		oWorker.m_bIsUseSystemFonts = false;
		oWorker.m_bIsUseOpenType = true;
		oWorker.m_bIsNeedThumbnails = false;
		oWorker.m_bIsCleanDirectory = false;
		oWorker.m_arAdditionalFolders = { ToWString(FONTENGINE_TEST_FONTS_DIR) };
		oWorker.m_sDirectory = m_sDir;
		oWorker.m_sAllFontsJSPath = m_sDir + L"/AllFonts.js";
		oWorker.m_sWebAllFontsJSPath = m_sDir + L"/AllFontsWeb.js";
		oWorker.m_sWebFontsDirectory = m_sDir + L"/web";
		oWorker.m_sReplacementsPath = sReplacementsPath;
		NSFonts::IApplicationFonts* pFonts = oWorker.Check();
		RELEASEINTERFACE(pFonts);

		std::string sJS;
		EXPECT_TRUE(NSFile::CFileBinary::ReadAllTextUtf8A(bIsWeb ? oWorker.m_sWebAllFontsJSPath : oWorker.m_sAllFontsJSPath, sJS));
		EXPECT_NE(std::string::npos, sJS.find("g_fonts_selection_bin"));
		size_t nPos = sJS.find("window[\"__fonts_replacements\"]");
		return (std::string::npos == nPos) ? "" : sJS.substr(nPos);
	}

	static std::string Expected(const std::string& sLines)
	{
		return "window[\"__fonts_replacements\"] = [\n" + sLines + "\n];\n";
	}

	// The names of every face of a family in font_selection.bin, as the converter reads them
	std::vector<std::vector<std::wstring>> NamesOf(const std::wstring& sFamily)
	{
		std::vector<std::vector<std::wstring>> arNames;
		CPtr<NSFonts::IApplicationFonts> pApplication(NSFonts::NSApplication::Create());
		pApplication->InitializeFromFolder(m_sDir);
		for (NSFonts::CFontInfo* pInfo : *pApplication->GetList()->GetFonts())
		{
			if (pInfo->m_wsFontName == sFamily)
				arNames.push_back(pInfo->names);
		}
		return arNames;
	}

	// The font that the converter picks for a name
	std::wstring Pick(const std::wstring& sName)
	{
		CPtr<NSFonts::IApplicationFonts> pApplication(NSFonts::NSApplication::Create());
		pApplication->InitializeFromFolder(m_sDir);
		NSFonts::CFontSelectFormat oSelect;
		oSelect.wsName = new std::wstring(sName);
		NSFonts::CFontInfo* pInfo = pApplication->GetList()->GetByParams(oSelect, false);
		return pInfo ? pInfo->m_wsFontName : L"";
	}

	std::wstring m_sDir;
};

TEST_F(CFontReplacementsTest, AreReportedInBothFiles)
{
	const std::string sList = "Garamond = EO Test TrueType\nConsolas=EO Test CFF\n";
	const std::string sExpected = Expected(
		"[\"Garamond\",\"EO Test TrueType\",\"used\",\"EO Test TrueType\"],\n"
		"[\"Consolas\",\"EO Test CFF\",\"used\",\"EO Test CFF\"]");
	EXPECT_EQ(sExpected, Generate(sList));
	EXPECT_EQ(sExpected, Generate(sList, true));
}

TEST_F(CFontReplacementsTest, ReplacementGetsTheNameInTheSelectionFile)
{
	Generate("Garamond = EO Test TrueType\nConsolas = EO Test COLRv1\nCandara = eo test colrv1\n");

	// a localized name stays the first
	const std::vector<std::vector<std::wstring>> arTrueType = NamesOf(L"EO Test TrueType");
	ASSERT_EQ(1u, arTrueType.size());
	EXPECT_EQ((std::vector<std::wstring>{L"EO Testschrift TT", L"Garamond"}), arTrueType[0]);

	// a font without more names gets its own name first: the first one can be shown in place of the font's name
	const std::vector<std::vector<std::wstring>> arColr = NamesOf(L"EO Test COLRv1");
	ASSERT_EQ(1u, arColr.size());
	EXPECT_EQ((std::vector<std::wstring>{L"EO Test COLRv1", L"Consolas", L"Candara"}), arColr[0]);

	// the other fonts are as before
	const std::vector<std::vector<std::wstring>> arCff = NamesOf(L"EO Test CFF");
	ASSERT_EQ(1u, arCff.size());
	EXPECT_EQ((std::vector<std::wstring>{L"EO Testschrift CFF"}), arCff[0]);
}

TEST_F(CFontReplacementsTest, ConverterPicksTheReplacementByName)
{
	// without a list, a name that no font has goes to the same font, whatever the name is
	Generate("");
	const std::wstring sDefault = Pick(L"Garamond");
	EXPECT_EQ(sDefault, Pick(L"Consolas"));
	const std::wstring sOther = (sDefault == L"EO Test CFF") ? L"EO Test COLRv1" : L"EO Test CFF";

	Generate("Garamond = " + U_TO_UTF8(sOther) + "\n");
	EXPECT_EQ(sOther, Pick(L"Garamond"));
	EXPECT_EQ(sDefault, Pick(L"Consolas"));
}

TEST_F(CFontReplacementsTest, SkipInstalledFontsAndMissingReplacements)
{
	auto Line = [](const std::string& sFont, const std::string& sReplacement, const std::string& sStatus, const std::string& sFamily)
	{
		return Expected("[\"" + sFont + "\",\"" + sReplacement + "\",\"" + sStatus + "\",\"" + sFamily + "\"]");
	};
	// the original is installed, also when written differently or under its localized name
	EXPECT_EQ(Line("EO Test TrueType", "EO Test CFF", "installed", "EO Test TrueType"), Generate("EO Test TrueType = EO Test CFF\n"));
	EXPECT_EQ(Line("eo-test truetype", "EO Test CFF", "installed", "EO Test TrueType"), Generate("eo-test truetype = EO Test CFF\n"));
	EXPECT_EQ(Line("EO Testschrift TT", "EO Test CFF", "installed", "EO Test TrueType"), Generate("EO Testschrift TT = EO Test CFF\n"));
	// a dash or comma at the end is ignored too, unlike in the font search
	EXPECT_EQ(Line("EO Test TrueType-", "EO Test CFF", "installed", "EO Test TrueType"), Generate("EO Test TrueType- = EO Test CFF\n"));
	EXPECT_EQ(Line("EO Test TrueType,", "EO Test CFF", "installed", "EO Test TrueType"), Generate("EO Test TrueType, = EO Test CFF\n"));
	EXPECT_EQ((std::vector<std::wstring>{L"EO Testschrift CFF"}), NamesOf(L"EO Test CFF")[0]);
	// the replacement is not installed
	EXPECT_EQ(Line("Garamond", "EB Garamond", "missing", ""), Generate("Garamond = EB Garamond\n"));
	// the replacement is found under its localized name, and the report says which font that is
	EXPECT_EQ(Line("Garamond", "eo testschrift cff", "used", "EO Test CFF"), Generate("Garamond = eo testschrift cff\n"));
	EXPECT_EQ((std::vector<std::wstring>{L"EO Testschrift CFF", L"Garamond"}), NamesOf(L"EO Test CFF")[0]);
}

TEST_F(CFontReplacementsTest, LinesDoNotDependOnEachOther)
{
	// Garamond becomes a name of an installed font, but it is still not a font that can replace another
	EXPECT_EQ(Expected(
		"[\"Garamond\",\"EO Test CFF\",\"used\",\"EO Test CFF\"],\n"
		"[\"Consolas\",\"Garamond\",\"missing\",\"\"]"),
		Generate("Garamond = EO Test CFF\nConsolas = Garamond\n"));
	EXPECT_EQ((std::vector<std::wstring>{L"EO Testschrift CFF", L"Garamond"}), NamesOf(L"EO Test CFF")[0]);
}

TEST_F(CFontReplacementsTest, SymbolFontsKeepTheirOwnMapping)
{
	EXPECT_EQ(Expected(
		"[\"Symbol\",\"EO Test CFF\",\"not-supported\",\"\"],\n"
		"[\"wing dings\",\"EO Test CFF\",\"not-supported\",\"\"]"),
		Generate("Symbol = EO Test CFF\nwing dings = EO Test CFF\n"));
	EXPECT_EQ((std::vector<std::wstring>{L"EO Testschrift CFF"}), NamesOf(L"EO Test CFF")[0]);
}

TEST_F(CFontReplacementsTest, ChangedListRegeneratesWithTheSameFonts)
{
	EXPECT_EQ("", Generate(""));
	EXPECT_EQ(Expected("[\"Garamond\",\"EO Test TrueType\",\"used\",\"EO Test TrueType\"]"), Generate("Garamond = EO Test TrueType\n"));
	EXPECT_EQ(Expected("[\"Garamond\",\"EO Test CFF\",\"used\",\"EO Test CFF\"]"), Generate("Garamond = EO Test CFF\n"));
	// the name moved from one font to the other
	EXPECT_EQ((std::vector<std::wstring>{L"EO Testschrift TT"}), NamesOf(L"EO Test TrueType")[0]);
	EXPECT_EQ((std::vector<std::wstring>{L"EO Testschrift CFF", L"Garamond"}), NamesOf(L"EO Test CFF")[0]);
	EXPECT_EQ("", Generate(""));
	EXPECT_EQ((std::vector<std::wstring>{L"EO Testschrift CFF"}), NamesOf(L"EO Test CFF")[0]);
}

TEST_F(CFontReplacementsTest, MissingFileIsNoError)
{
	EXPECT_EQ("", GenerateFrom(m_sDir + L"/none.txt"));
	EXPECT_EQ("", GenerateFrom(L""));
}

TEST_F(CFontReplacementsTest, NamesCannotBreakTheScript)
{
	EXPECT_EQ(Expected(R"(["A\"];alert(1);//\\","EO Test CFF","used","EO Test CFF"])"), Generate(R"(A"];alert(1);//\ = EO Test CFF)"));
}

// A family is several files, such as a regular and a bold one, and a document can ask for any of them
TEST(CFontReplacements, NameGoesToEveryFaceOfTheFamily)
{
	std::vector<std::wstring> arFiles = {FontPath("EOTestTrueType.ttf"), FontPath("EOTestCFF.otf"), FontPath("EOTestColrV1.ttf")};
	CPtr<NSFonts::IApplicationFonts> pApplication(NSFonts::NSApplication::Create());
	pApplication->InitializeFromArrayFiles(arFiles, 1);

	NSFonts::CFontInfo* pFirst = nullptr;
	NSFonts::CFontInfo* pSecond = nullptr;
	NSFonts::CFontInfo* pOther = nullptr;
	for (NSFonts::CFontInfo* pInfo : *pApplication->GetList()->GetFonts())
	{
		if (pInfo->m_wsFontName == L"EO Test TrueType")
			pFirst = pInfo;
		else if (pInfo->m_wsFontName == L"EO Test CFF")
			pSecond = pInfo;
		else
			pOther = pInfo;
	}
	ASSERT_TRUE(pFirst && pSecond && pOther);
	pFirst->m_wsFontName = L"EO Test Family";
	pSecond->m_wsFontName = L"EO Test Family";
	pSecond->names.clear();

	const NSFontReplacements::CList arList = {{L"Garamond", L"eo test family"}};
	for (int nRun = 0; nRun < 2; ++nRun)
	{
		NSFontReplacements::CResults arResults = NSFontReplacements::Apply(arList, *pApplication->GetList()->GetFonts());
		ASSERT_EQ(1u, arResults.size());
		EXPECT_EQ(L"EO Test Family", arResults[0].m_sFamily);
		// the second time the name is there already, so Garamond counts as installed and nothing is added
		EXPECT_EQ(0 == nRun ? NSFontReplacements::c_nStatusUsed : NSFontReplacements::c_nStatusInstalled, arResults[0].m_eStatus);
		EXPECT_EQ((std::vector<std::wstring>{L"EO Testschrift TT", L"Garamond"}), pFirst->names);
		EXPECT_EQ((std::vector<std::wstring>{L"EO Test Family", L"Garamond"}), pSecond->names);
		EXPECT_TRUE(pOther->names.empty());
	}
}

TEST(CFontReplacements, ParsesTheListLineByLine)
{
	NSFontReplacements::CList arList = NSFontReplacements::Parse(
		L"# comment = ignored\r\n"
		L"\r\n"
		L"  Garamond\u00A0\t=  EB Garamond \u00A0\r\n"
		L"no separator\n"
		L"= no name\n"
		L"No replacement =\n"
		L"Control\x01 = Arial\n"
		L"Consolas = Courier New\n"
		L"\u00C6r\u00F8 = A = B\n"
		L"consolas = Liberation Mono");
	NSFontReplacements::CList arExpected = {
		{L"Garamond", L"EB Garamond"},
		{L"\u00C6r\u00F8", L"A = B"},
		{L"consolas", L"Liberation Mono"}
	};
	EXPECT_EQ(arExpected, arList);
	EXPECT_TRUE(NSFontReplacements::Parse(L"").empty());
}

// The same names are in the tests of server (tests/unit/fontReplacements.tests.js): both must agree
// on what the same font is.
TEST(CFontReplacements, ComparesNamesLikeServer)
{
	auto IsSame = [](const std::wstring& sName1, const std::wstring& sName2)
	{
		return 1 == NSFontReplacements::Parse(sName1 + L" = A\n" + sName2 + L" = B").size();
	};
	EXPECT_TRUE(IsSame(L"Garamond", L"GARAMOND"));
	EXPECT_TRUE(IsSame(L"Times New Roman", L"TimesNewRoman"));
	EXPECT_TRUE(IsSame(L"Century Gothic", L"Century-Gothic"));
	EXPECT_TRUE(IsSame(L"Arial Narrow", L"Arial,Narrow"));
	EXPECT_TRUE(IsSame(L"Arial", L"Arial-"));
	EXPECT_TRUE(IsSame(L"Arial,", L"Arial"));
	EXPECT_FALSE(IsSame(L"Arial", L"Arial Narrow"));
	EXPECT_FALSE(IsSame(L"Arial Narrow", L"Arial_Narrow"));
	// the case of Latin letters outside A-Z, but not their accents or other scripts
	EXPECT_TRUE(IsSame(L"\u00C6R\u00D8", L"\u00E6r\u00F8"));
	EXPECT_TRUE(IsSame(L"\u0141\u00D3D\u0179", L"\u0142\u00F3d\u017A"));
	EXPECT_FALSE(IsSame(L"\u00C9cole", L"Ecole"));
	EXPECT_FALSE(IsSame(L"\u0416", L"\u0436"));
}

// Fonts come from documents, so hostile paint graphs must be refused (the
// caller falls back to the outline) instead of looping, burning CPU or memory.
// U+E003 references itself, U+E004 has 2^40 paths through shared children,
// U+E005 nests 20 composites that each hold two full-size layers.
TEST_F(CColrV1Test, RefusesCyclicPaintGraph)
{
	CPtr<NSFonts::IFontManager> pManager = LoadFont(FontPath("EOTestColrV1.ttf"));
	ASSERT_NE(nullptr, pManager);
	CPixels oPixels;
	EXPECT_FALSE(Render(pManager.get(), 0xE003, 0x000000FF, oPixels));
}

TEST_F(CColrV1Test, RefusesExponentialFanOut)
{
	CPtr<NSFonts::IFontManager> pManager = LoadFont(FontPath("EOTestColrV1.ttf"));
	ASSERT_NE(nullptr, pManager);
	CPixels oPixels;
	EXPECT_FALSE(Render(pManager.get(), 0xE004, 0x000000FF, oPixels));
}

TEST_F(CColrV1Test, RefusesNestedCompositesAboveMemoryLimit)
{
	CPtr<NSFonts::IFontManager> pManager = LoadFont(FontPath("EOTestColrV1.ttf"));
	ASSERT_NE(nullptr, pManager);
	CPixels oSmall, oLarge, oSolid;
	// a 100 px glyph fits, 1000 px needs 20 x 32 MB of layers
	EXPECT_TRUE(Render(pManager.get(), 0xE005, 0x000000FF, oSmall));
	EXPECT_FALSE(Render(pManager.get(), 0xE005, 0x000000FF, oLarge, 1000));
	EXPECT_TRUE(Render(pManager.get(), 0xE000, 0x000000FF, oSolid, 1000));
}

// Warped text (WordArt) needs outlines, and color glyphs have none of their
// own: the path is the silhouette of their layers, here the full-em square
TEST_F(CColrV1Test, GlyphPathIsSilhouetteOfLayers)
{
	struct CBounds : public NSFonts::ISimpleGraphicsPath
	{
		int nPoints = 0;
		double dMinX = 1e9, dMinY = 1e9, dMaxX = -1e9, dMaxY = -1e9;
		void Add(double x, double y)
		{
			++nPoints;
			dMinX = std::min(dMinX, x); dMaxX = std::max(dMaxX, x);
			dMinY = std::min(dMinY, y); dMaxY = std::max(dMaxY, y);
		}
		bool _MoveTo(double x, double y) override { Add(x, y); return true; }
		bool _LineTo(double x, double y) override { Add(x, y); return true; }
		bool _CurveTo(double x1, double y1, double x2, double y2, double x3, double y3) override { Add(x3, y3); return true; }
		bool _Close() override { return true; }
	};

	CPtr<NSFonts::IFontManager> pManager = LoadFont(FontPath("EOTestColrV1.ttf"));
	ASSERT_NE(nullptr, pManager);
	pManager->LoadString2(L"\uE000", 0, 0);
	CBounds oBounds;
	pManager->GetStringPath(&oBounds);
	ASSERT_GT(oBounds.nPoints, 0);
	EXPECT_NEAR(oBounds.dMaxX - oBounds.dMinX, oBounds.dMaxY - oBounds.dMinY, 1.0);
	EXPECT_GT(oBounds.dMaxX - oBounds.dMinX, 0.0);
}

// A missing font with a metric twin is replaced by the twin, also under the names LibreOffice and
// fontconfig alias (PostScript, StarOffice, ChromeOS, URW): an old document in Times or Courier
// keeps serif or monospaced text with the same widths.
TEST(CFontListNamePicker, MetricAliasesFindTheirTwin)
{
	CFontListNamePicker oPicker;
	for (const wchar_t* sRequested : {L"Times New Roman", L"Times", L"Thorndale", L"Thorndale AMT", L"Tinos", L"Nimbus Roman"})
		EXPECT_TRUE(oPicker.IsLikeFonts(L"Liberation Serif", sRequested)) << sRequested;
	for (const wchar_t* sRequested : {L"Courier New", L"Courier", L"Cumberland", L"Cumberland AMT", L"Cousine", L"Nimbus Mono PS", L"Nimbus Mono"})
		EXPECT_TRUE(oPicker.IsLikeFonts(L"Liberation Mono", sRequested)) << sRequested;
	for (const wchar_t* sRequested : {L"Arial", L"Helvetica", L"Albany", L"Albany AMT", L"Arimo"})
		EXPECT_TRUE(oPicker.IsLikeFonts(L"Liberation Sans", sRequested)) << sRequested;

	// The other clones are offered as twins too, where Liberation is not installed.
	for (const wchar_t* sCandidate : {L"Tinos", L"Nimbus Roman", L"Nimbus Roman No9 L"})
		EXPECT_TRUE(oPicker.IsLikeFonts(sCandidate, L"Times New Roman")) << sCandidate;
	for (const wchar_t* sCandidate : {L"Cousine", L"Nimbus Mono PS", L"Nimbus Mono", L"Nimbus Mono L"})
		EXPECT_TRUE(oPicker.IsLikeFonts(sCandidate, L"Courier New")) << sCandidate;
	for (const wchar_t* sCandidate : {L"Arimo", L"Nimbus Sans"})
		EXPECT_TRUE(oPicker.IsLikeFonts(sCandidate, L"Arial")) << sCandidate;

	// Twins only: no serif for a sans request, no other group, the existing groups unchanged.
	EXPECT_FALSE(oPicker.IsLikeFonts(L"Liberation Sans", L"Times"));
	EXPECT_FALSE(oPicker.IsLikeFonts(L"Liberation Serif", L"Courier"));
	EXPECT_TRUE(oPicker.IsLikeFonts(L"Caladea", L"Cambria"));
	EXPECT_FALSE(oPicker.IsLikeFonts(L"Liberation Serif", L"Verdana"));

	// A font whose name only contains a twin's name is not in the groups: it keeps the
	// substitute it got before.
	EXPECT_FALSE(oPicker.IsLikeFonts(L"Liberation Mono", L"Courier 10 Pitch"));
	EXPECT_FALSE(oPicker.IsLikeFonts(L"Courier New", L"Courier 10 Pitch"));
	EXPECT_EQ(10000, oPicker.CheckEqualsFonts(L"Liberation Mono", L"Courier 10 Pitch"));
}

// Microsoft UI fonts without a metric twin get the installed font closest in width, not a
// narrower one picked by panose (Verdana became Source Sans Pro, 18% narrower).
TEST(CFontListNamePicker, UiFontsFindTheClosestWidth)
{
	CFontListNamePicker oPicker;
	EXPECT_TRUE(oPicker.IsLikeFonts(L"DejaVu Sans", L"Verdana"));
	EXPECT_TRUE(oPicker.IsLikeFonts(L"Liberation Sans", L"Tahoma"));
	EXPECT_TRUE(oPicker.IsLikeFonts(L"DejaVu Sans Condensed", L"Trebuchet MS"));
	EXPECT_TRUE(oPicker.IsLikeFonts(L"Liberation Sans", L"Segoe UI"));

	EXPECT_FALSE(oPicker.IsLikeFonts(L"Source Sans Pro", L"Verdana"));
	EXPECT_FALSE(oPicker.IsLikeFonts(L"DejaVu Sans", L"Tahoma"));
	// The substitutes do not pull other requests: Arial still wants its twin only.
	EXPECT_FALSE(oPicker.IsLikeFonts(L"DejaVu Sans", L"Arial"));
	EXPECT_FALSE(oPicker.IsLikeFonts(L"Verdana", L"DejaVu Sans"));
}
