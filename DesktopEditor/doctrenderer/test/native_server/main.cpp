/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// The native object of a docbuilder context on a server (--save-use-only-names):
// a script reads only files below the job folder and only fonts of the font
// list, and SetFilePath from a script does nothing. The suite drives the object
// through the public CDocBuilder API, so it runs the library code docbuilder runs.
// Graphics objects of a script (CGraphicsEmbed) and GetImageOriginalSize use only
// images of the job's media folder there.

#include "gtest/gtest.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <unistd.h>

#include "docbuilder.h"
#include "nativecontrol.h"

using namespace NSDoctRenderer;
namespace fs = std::filesystem;

namespace
{
	// A stored zip archive with one entry, "entry.txt".
	const std::string c_sArchive(
		"\x50\x4b\x03\x04\x14\x00\x00\x00\x00\x00\x00\x00\x21\x5c\x88\x0d\x8d\x4b\x14\x00\x00\x00\x14\x00"
		"\x00\x00\x09\x00\x00\x00\x65\x6e\x74\x72\x79\x2e\x74\x78\x74\x65\x6e\x74\x72\x79\x20\x6f\x66\x20"
		"\x74\x68\x65\x20\x61\x72\x63\x68\x69\x76\x65\x50\x4b\x01\x02\x14\x03\x14\x00\x00\x00\x00\x00\x00"
		"\x00\x21\x5c\x88\x0d\x8d\x4b\x14\x00\x00\x00\x14\x00\x00\x00\x09\x00\x00\x00\x00\x00\x00\x00\x00"
		"\x00\x00\x00\x80\x01\x00\x00\x00\x00\x65\x6e\x74\x72\x79\x2e\x74\x78\x74\x50\x4b\x05\x06\x00\x00"
		"\x00\x00\x01\x00\x01\x00\x37\x00\x00\x00\x3b\x00\x00\x00\x00\x00",
		136);
	const std::string c_sEntry = "entry of the archive";

	const std::string c_sJobFile = "a file of the job";
	// starts like a TrueType font: version, 17 tables, then the first table tag
	const std::string c_sFontLikeFile(std::string("\x00\x01\x00\x00\x00\x11", 6) + std::string(6, '\0') + "DSIG and more");
	const std::string c_sOtherFile = "a file outside the job folder";

	// a red PNG of 4x4 pixels, as a file and as a data: URL
	const std::string c_sPng(
		"\x89\x50\x4e\x47\x0d\x0a\x1a\x0a\x00\x00\x00\x0d\x49\x48\x44\x52\x00\x00\x00\x04\x00\x00\x00\x04"
		"\x08\x06\x00\x00\x00\xa9\xf1\x9e\x7e\x00\x00\x00\x12\x49\x44\x41\x54\x78\xda\x63\xf8\xcf\xc0\xf0\x1f"
		"\x19\x33\x90\x2e\x00\x00\x3c\x40\x1f\xe1\x1a\xf3\xa5\x48\x00\x00\x00\x00\x49\x45\x4e\x44\xae\x42\x60\x82",
		75);
	const std::wstring c_sPngDataUrl =
		L"data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAQAAAAECAYAAACp8Z5+AAAAEklEQVR42mP4z8DwHxkzkC4AADxAH+Ea86VIAAAAAElFTkSuQmCC";

	// The ways a graphics object draws an image.
	enum DrawMethod
	{
		MethodDrawImage,
		MethodDrawImage2,
		MethodBrushTexture
	};
	const DrawMethod c_arDrawMethods[] = { MethodDrawImage, MethodDrawImage2, MethodBrushTexture };
	const char* const c_arDrawMethodNames[] = { "drawImage", "drawImage2", "put_brushTexture" };

	// A URL whose download fails at once (nothing listens on port 1). After
	// the failed download the name is looked for below the media folder, where
	// the folders http:/127.0.0.1:1 exist: there it names other/image.png.
	const std::wstring c_sFailedDownload = L"http://127.0.0.1:1/../../../../other/image.png";

	// a red square as svg, which the metafile reader also opens under the
	// name of a wmf or emf file
	const std::string c_sSvg =
		"<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"4\" height=\"4\">"
		"<rect width=\"4\" height=\"4\" fill=\"#ff0000\"/></svg>";

	// size of the canvas, in pixels and in millimetres
	const int c_nCanvas = 8;

	void WriteFile(const fs::path& oPath, const std::string& sData)
	{
		std::ofstream oFile(oPath, std::ios::binary);
		oFile.write(sData.data(), (std::streamsize)sData.size());
	}

	std::string ReadFileContent(const fs::path& oPath)
	{
		std::ifstream oFile(oPath, std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(oFile), std::istreambuf_iterator<char>());
	}

	// The length of a typed array, -1 for null and anything else.
	int Length(CDocBuilderValue oValue)
	{
		if (!oValue.IsTypedArray())
			return -1;
		return (int)oValue.GetLength();
	}

	std::wstring ToString(CDocBuilderValue oValue)
	{
		if (!oValue.IsString())
			return L"<no string>";
		CString oString = oValue.ToString();
		return std::wstring(oString.c_str());
	}
}

class NativeServerAccess : public testing::Test
{
protected:
	static fs::path s_root;
	static CDocBuilder* s_builder;
	static CDocBuilderContext* s_context;

	// what the native object returned before server mode was on
	static int s_nOtherFileBefore;
	static int s_nOtherFontBefore;
	static int s_nFontLikeBefore;
	static bool s_bOtherArchiveBefore;
	static std::wstring s_sEntryOutsideBefore;
	static bool s_arOtherImageDrawnBefore[3];
	static bool s_bOtherImageMeasuredBefore;
	static bool s_bScriptFolderWrittenBefore;
	static bool s_bSiblingDrawnBefore;
	static bool s_bNextToFolderDrawnBefore;
	static bool s_arFailedDownloadDrawnBefore[3];
	static bool s_bWmfDrawnBefore;
	static bool s_bEmfDrawnBefore;
	static bool s_bLinkedFolderWrittenBefore;

	static fs::path Job() { return s_root / "job"; }
	static fs::path Other() { return s_root / "other"; }
	static fs::path Media() { return Job() / "media"; }
	static fs::path Fonts() { return s_root / "fonts"; }
	static fs::path Script() { return s_root / "script"; }
	// a media folder with a '.' in its path, and a folder next to it
	static fs::path DottedMedia() { return s_root / "x.y" / "media"; }
	static fs::path NextToDotted() { return s_root / "x.other"; }
	// a folder of the media folder that is a link to the folder outside the job
	static fs::path LinkedFolder() { return Media() / "folder-link"; }

	static CDocBuilderValue Native()
	{
		return s_context->GetGlobal()["native"];
	}
	static CDocBuilderValue Call(const char* sName, const fs::path& oArgument)
	{
		return Native().Call(sName, CDocBuilderValue(oArgument.wstring().c_str()));
	}
	static CDocBuilderValue Call(const char* sName, const wchar_t* sArgument)
	{
		return Native().Call(sName, CDocBuilderValue(sArgument));
	}

	// The native object of the context, to set it up the way the host does.
	static NSNativeControl::CNativeControl* NativeControl()
	{
		JSSmart<NSJSBase::CJSContext> oContext = NSJSBase::CJSContext::GetCurrent();
		JSSmart<NSJSBase::CJSObject> oNative = oContext->GetGlobal()->get("native")->toObject();
		return (NSNativeControl::CNativeControl*)oNative->getNative()->getObject();
	}

	// An object of the script that names the folders of a graphics object.
	static CDocBuilderValue ScriptFolders(const fs::path& oImages)
	{
		CDocBuilderValue oObject = s_context->CreateObject();
		oObject.Set(L"isResourcesObject", CDocBuilderValue(true));
		oObject.Set(L"fontsDirectory", CDocBuilderValue(Fonts().wstring().c_str()));
		oObject.Set(L"imagesDirectory", CDocBuilderValue(oImages.wstring().c_str()));
		return oObject;
	}

	static void Create(CDocBuilderValue oGraphics, CDocBuilderValue oResources)
	{
		CDocBuilderValue oSize(c_nCanvas);
		oGraphics.Call("create", oResources, oSize, oSize, oSize, oSize);
	}

	// A graphics object a script creates with CreateEmbedObject("CGraphicsEmbed")
	// and create(native, ...). With pScriptImages the script then calls create
	// again with an object that names its own images folder.
	static CDocBuilderValue NewGraphics(const fs::path* pScriptImages = nullptr)
	{
		CDocBuilderValue oGraphics = s_context->GetGlobal().Call("CreateEmbedObject", CDocBuilderValue("CGraphicsEmbed"));
		Create(oGraphics, Native());
		if (pScriptImages)
			Create(oGraphics, ScriptFolders(*pScriptImages));
		return oGraphics;
	}

	// The picture after drawing sName with eMethod (nothing for nullptr).
	// MethodBrushTexture fills the canvas with sName as texture, without an
	// image the fill uses the default brush.
	static std::wstring Picture(CDocBuilderValue oGraphics, DrawMethod eMethod, const wchar_t* sName)
	{
		CDocBuilderValue oZero(0);
		CDocBuilderValue oSize(c_nCanvas);
		if (MethodBrushTexture == eMethod)
		{
			if (sName)
				oGraphics.Call("put_brushTexture", CDocBuilderValue(sName), oZero);
			oGraphics.Call("_s");
			oGraphics.Call("_m", oZero, oZero);
			oGraphics.Call("_l", oSize, oZero);
			oGraphics.Call("_l", oSize, oSize);
			oGraphics.Call("_l", oZero, oSize);
			oGraphics.Call("_z");
			oGraphics.Call("df");
		}
		else if (sName)
		{
			oGraphics.Call(c_arDrawMethodNames[eMethod], CDocBuilderValue(sName), oZero, oZero, oSize, oSize, CDocBuilderValue(255));
		}
		return ToString(oGraphics.Call("toDataURL", CDocBuilderValue("image/png")));
	}

	// Whether drawing sName changes the picture of a new graphics object.
	static bool Drawn(DrawMethod eMethod, const std::wstring& sName, const fs::path* pScriptImages = nullptr)
	{
		std::wstring sWith = Picture(NewGraphics(pScriptImages), eMethod, sName.c_str());
		std::wstring sWithout = Picture(NewGraphics(pScriptImages), eMethod, nullptr);
		EXPECT_EQ(0u, sWithout.find(L"data:image/png;base64,"));
		return sWith != sWithout;
	}

	// The two files a graphics object writes into its images folder:
	// put_brushTexture with a data: URL decodes it into texture.png, save()
	// writes the canvas into img.png.
	static void WriteImagesFile(const std::string& sFile)
	{
		CDocBuilderValue oGraphics = NewGraphics();
		if ("texture.png" == sFile)
			oGraphics.Call("put_brushTexture", CDocBuilderValue(c_sPngDataUrl.c_str()), CDocBuilderValue(0));
		else
			oGraphics.Call("save");
	}

	// Whether put_brushTexture draws sName when the host set the images
	// folder to oImages.
	static bool DrawnWithImagesFolder(const fs::path& oImages, const std::wstring& sName)
	{
		NSNativeControl::CNativeControl* pNative = NativeControl();
		pNative->m_strImagesDirectory = oImages.wstring();
		bool bDrawn = Drawn(MethodBrushTexture, sName);
		pNative->m_strImagesDirectory = Media().wstring();
		return bDrawn;
	}

	// Whether put_brushTexture draws the svg sName, whose raster it writes
	// next to it as <name>.texture.png; that file is removed again.
	static bool SvgDrawn(const std::wstring& sName, const fs::path& oRaster)
	{
		fs::remove(oRaster);
		bool bDrawn = Drawn(MethodBrushTexture, sName);
		fs::remove(oRaster);
		return bDrawn;
	}

	// Whether put_brushTexture with an svg of the linked folder writes its
	// raster into the folder outside the job; that file is removed again.
	static bool WrittenThroughLinkedFolder()
	{
		fs::remove(Other() / "linked.texture.png");
		CDocBuilderValue oGraphics = NewGraphics();
		oGraphics.Call("put_brushTexture", CDocBuilderValue(L"folder-link/linked.svg"), CDocBuilderValue(0));
		bool bWritten = fs::exists(Other() / "linked.texture.png");
		fs::remove(Other() / "linked.texture.png");
		return bWritten;
	}

	// Whether GetImageOriginalSize returns the size of the red image.
	static bool Measured(const std::wstring& sName)
	{
		CDocBuilderValue oSize = Call("GetImageOriginalSize", sName.c_str());
		return oSize.IsObject() && 4 == oSize["W"].ToInt() && 4 == oSize["H"].ToInt();
	}

	static void SetUpTestSuite()
	{
		s_root = fs::temp_directory_path() / ("doctrenderer_native_server_" + std::to_string(getpid()));
		fs::remove_all(s_root);
		fs::create_directories(Job() / "media");
		fs::create_directories(Other());
		fs::create_directories(s_root / "job-other");
		fs::create_directories(s_root / "save");
		fs::create_directories(Fonts());
		fs::create_directories(Script());

		// The download of c_sFailedDownload fails at once: on Linux it runs curl
		// or wget with a fixed environment (no proxy variables), and the test sets
		// no "proxy" property, so the connection to port 1 is refused.
		fs::create_directories(Media() / "http:" / "127.0.0.1:1");

		WriteFile(Job() / "Editor.bin", c_sJobFile);
		WriteFile(Job() / "media" / "image1.png", c_sJobFile);
		WriteFile(Job() / "archive.zip", c_sArchive);
		WriteFile(Other() / "file.bin", c_sOtherFile);
		WriteFile(Other() / "archive.zip", c_sArchive);
		WriteFile(Other() / "font.ttf", c_sFontLikeFile);
		WriteFile(s_root / "job-other" / "file.bin", c_sOtherFile);

		// links in the job folder to files and a folder outside of it
		fs::create_symlink(Other() / "file.bin", Job() / "link.bin");
		fs::create_symlink(Other() / "archive.zip", Job() / "link.zip");
		fs::create_directory_symlink(Other(), Job() / "link-folder");

		// the image of the job, the same image outside of it and a link to that
		WriteFile(Media() / "image.png", c_sPng);
		WriteFile(Other() / "image.png", c_sPng);
		fs::create_symlink(Other() / "image.png", Media() / "link.png");

		// put_brushTexture draws an svg from the raster next to it,
		// <name>.texture.png, here a link to the image outside the job
		fs::create_symlink(Other() / "image.png", Media() / "sibling.texture.png");

		// For a name without '.' put_brushTexture opens the file of the
		// images folder up to its last '.' plus the name: with the images
		// folder x.y/media the name "other/image" opens x.other/image.
		fs::create_directories(DottedMedia());
		fs::create_directories(NextToDotted());
		WriteFile(DottedMedia() / "image.png", c_sPng);
		WriteFile(NextToDotted() / "image", c_sPng);

		// For a missing svg whose name starts with "display" put_brushTexture
		// reads <name>.wmf, else <name>.emf: here links to an svg outside the
		// job (the reader goes by the content, not the extension).
		WriteFile(Other() / "metafile.svg", c_sSvg);
		fs::create_symlink(Other() / "metafile.svg", Media() / "display.wmf");
		fs::create_symlink(Other() / "metafile.svg", Media() / "display-emf.emf");

		// An svg read through a linked folder whose file is a link back to an
		// svg of the job: its raster would be written into the folder outside.
		WriteFile(Media() / "linked-target.svg", c_sSvg);
		fs::create_directory_symlink(Other(), LinkedFolder());
		fs::create_symlink(Media() / "linked-target.svg", Other() / "linked.svg");

		CDocBuilder::Initialize();
		s_builder = new CDocBuilder();
		s_context = new CDocBuilderContext(s_builder->GetContext());

		// The host names the job folder and sets the images folder to the
		// media folder of the job (the fonts folder is an empty one here).
		Call("SetFilePath", Job() / "Editor.bin");
		NSNativeControl::CNativeControl* pNative = NativeControl();
		pNative->m_strImagesDirectory = Media().wstring();
		pNative->m_strFontsDirectory = Fonts().wstring();

		// Without server mode the object reads every path, so each path used
		// below names a file that can be read.
		s_nOtherFileBefore = Length(Call("GetFileBinary", Other() / "file.bin"));
		s_nOtherFontBefore = Length(Call("GetFontBinary", Other() / "file.bin"));
		s_nFontLikeBefore = Length(Call("GetFontBinary", Other() / "font.ttf"));
		s_bOtherArchiveBefore = Call("ZipOpen", Other() / "archive.zip").IsObject();
		s_sEntryOutsideBefore = ToString(Call("ZipFileAsString", L"../../other/file.bin"));
		Native().Call("ZipClose");

		// Graphics draw every image, GetImageOriginalSize measures every image,
		// and graphics write into the folder the script names.
		for (DrawMethod eMethod : c_arDrawMethods)
			s_arOtherImageDrawnBefore[eMethod] = Drawn(eMethod, (Other() / "image.png").wstring());
		s_bOtherImageMeasuredBefore = Measured(L"media/../../other/image.png");
		s_bSiblingDrawnBefore = Drawn(MethodBrushTexture, L"sibling.svg");
		s_bNextToFolderDrawnBefore = DrawnWithImagesFolder(DottedMedia(), L"other/image");
		for (DrawMethod eMethod : c_arDrawMethods)
			s_arFailedDownloadDrawnBefore[eMethod] = Drawn(eMethod, c_sFailedDownload);
		s_bWmfDrawnBefore = SvgDrawn(L"display.svg", Media() / "display.texture.png");
		s_bEmfDrawnBefore = SvgDrawn(L"display-emf.svg", Media() / "display-emf.texture.png");
		s_bLinkedFolderWrittenBefore = WrittenThroughLinkedFolder();
		{
			CDocBuilderValue oGraphics = s_context->GetGlobal().Call("CreateEmbedObject", CDocBuilderValue("CGraphicsEmbed"));
			Create(oGraphics, ScriptFolders(Script()));
			oGraphics.Call("put_brushTexture", CDocBuilderValue(c_sPngDataUrl.c_str()), CDocBuilderValue(0));
			oGraphics.Call("save");
			s_bScriptFolderWrittenBefore = fs::exists(Script() / "texture.png") && fs::exists(Script() / "img.png");
			fs::remove(Script() / "texture.png");
			fs::remove(Script() / "img.png");
		}

		// What docbuilder does for --save-use-only-names on a server.
		s_builder->SetProperty("--save-use-only-names", (s_root / "save").wstring().c_str());
	}

	static void TearDownTestSuite()
	{
		delete s_context;
		s_context = nullptr;
		delete s_builder;
		s_builder = nullptr;
		CDocBuilder::Dispose();
		fs::remove_all(s_root);
	}

	void SetUp() override
	{
		// Each test starts from the job folder, also when a test moved it.
		// With server mode on this call does nothing.
		Call("SetFilePath", Job() / "Editor.bin");
	}

	void TearDown() override
	{
		Native().Call("ZipClose");
	}
};

fs::path NativeServerAccess::s_root;
CDocBuilder* NativeServerAccess::s_builder = nullptr;
CDocBuilderContext* NativeServerAccess::s_context = nullptr;
int NativeServerAccess::s_nOtherFileBefore = -1;
int NativeServerAccess::s_nOtherFontBefore = -1;
int NativeServerAccess::s_nFontLikeBefore = -1;
bool NativeServerAccess::s_bOtherArchiveBefore = false;
std::wstring NativeServerAccess::s_sEntryOutsideBefore;
bool NativeServerAccess::s_arOtherImageDrawnBefore[3] = { false, false, false };
bool NativeServerAccess::s_bOtherImageMeasuredBefore = false;
bool NativeServerAccess::s_bScriptFolderWrittenBefore = false;
bool NativeServerAccess::s_bSiblingDrawnBefore = false;
bool NativeServerAccess::s_bNextToFolderDrawnBefore = false;
bool NativeServerAccess::s_arFailedDownloadDrawnBefore[3] = { false, false, false };
bool NativeServerAccess::s_bWmfDrawnBefore = false;
bool NativeServerAccess::s_bEmfDrawnBefore = false;
bool NativeServerAccess::s_bLinkedFolderWrittenBefore = false;

TEST_F(NativeServerAccess, ReadsEveryPathWithoutServerMode)
{
	EXPECT_EQ((int)c_sOtherFile.size(), s_nOtherFileBefore);
	EXPECT_EQ((int)c_sOtherFile.size(), s_nOtherFontBefore);
	EXPECT_EQ((int)c_sFontLikeFile.size(), s_nFontLikeBefore);
	EXPECT_TRUE(s_bOtherArchiveBefore);
	EXPECT_EQ(std::wstring(c_sOtherFile.begin(), c_sOtherFile.end()), s_sEntryOutsideBefore);
}

TEST_F(NativeServerAccess, SetFilePathDoesNothing)
{
	Call("SetFilePath", Other() / "Editor.bin");
	EXPECT_EQ((Job() / "Editor.bin").wstring(), ToString(Native().Call("GetFilePath")));

	EXPECT_EQ(-1, Length(Call("GetFileBinary", Other() / "file.bin")));
}

TEST_F(NativeServerAccess, GetFileBinaryReadsFilesOfTheJob)
{
	EXPECT_EQ((int)c_sJobFile.size(), Length(Call("GetFileBinary", Job() / "Editor.bin")));
	EXPECT_EQ((int)c_sJobFile.size(), Length(Call("GetFileBinary", Job() / "media" / "image1.png")));
	EXPECT_EQ((int)c_sJobFile.size(), Length(Call("GetFileBinary", Job() / "media" / ".." / "Editor.bin")));
}

TEST_F(NativeServerAccess, GetFileBinaryReturnsNullOutsideTheJobFolder)
{
	EXPECT_TRUE(Call("GetFileBinary", Other() / "file.bin").IsNull());
	EXPECT_TRUE(Call("GetFileBinary", Job() / ".." / "other" / "file.bin").IsNull());
	EXPECT_TRUE(Call("GetFileBinary", s_root / "job-other" / "file.bin").IsNull());
	EXPECT_TRUE(Call("GetFileBinary", Job() / "link.bin").IsNull());
	EXPECT_TRUE(Call("GetFileBinary", Job() / "link-folder" / "file.bin").IsNull());
}

TEST_F(NativeServerAccess, GetFontBinaryDoesNotReadAPathOutsideTheFontList)
{
	// A path outside the font list gives the list's font of that name or the
	// default font. This context has neither, so the result is null.
	EXPECT_TRUE(Call("GetFontBinary", Other() / "file.bin").IsNull());
	EXPECT_TRUE(Call("GetFontBinary", Other() / "font.ttf").IsNull());
	EXPECT_TRUE(Call("GetFontBinary", Job() / "Editor.bin").IsNull());
}

TEST_F(NativeServerAccess, ZipOpenUnpacksOnlyArchivesOfTheJob)
{
	EXPECT_TRUE(Call("ZipOpen", Other() / "archive.zip").IsNull());
	EXPECT_TRUE(Call("ZipOpen", Job() / ".." / "other" / "archive.zip").IsNull());
	EXPECT_TRUE(Call("ZipOpen", Job() / "link.zip").IsNull());

	EXPECT_TRUE(Call("ZipOpen", Job() / "archive.zip").IsObject());
	EXPECT_EQ(std::wstring(c_sEntry.begin(), c_sEntry.end()), ToString(Call("ZipFileAsString", L"entry.txt")));
	EXPECT_EQ((int)c_sEntry.size(), Length(Call("ZipFileAsBinary", L"entry.txt")));
}

TEST_F(NativeServerAccess, ZipFileAsReadsOnlyFilesOfTheArchive)
{
	ASSERT_TRUE(Call("ZipOpen", Job() / "archive.zip").IsObject());

	EXPECT_TRUE(Call("ZipFileAsString", L"../../other/file.bin").IsUndefined());
	EXPECT_TRUE(Call("ZipFileAsBinary", L"../../other/file.bin").IsUndefined());
	EXPECT_TRUE(Call("ZipFileAsString", L"../Editor.bin").IsUndefined());
	EXPECT_TRUE(Call("ZipFileAsBinary", L"../link.bin").IsUndefined());
}

TEST_F(NativeServerAccess, ImagesAnywhereWithoutServerMode)
{
	for (DrawMethod eMethod : c_arDrawMethods)
	{
		SCOPED_TRACE(c_arDrawMethodNames[eMethod]);
		EXPECT_TRUE(s_arOtherImageDrawnBefore[eMethod]);
		EXPECT_TRUE(s_arFailedDownloadDrawnBefore[eMethod]);
	}
	EXPECT_TRUE(s_bOtherImageMeasuredBefore);
	EXPECT_TRUE(s_bScriptFolderWrittenBefore);
	EXPECT_TRUE(s_bSiblingDrawnBefore);
	EXPECT_TRUE(s_bNextToFolderDrawnBefore);
	EXPECT_TRUE(s_bWmfDrawnBefore);
	EXPECT_TRUE(s_bEmfDrawnBefore);
	EXPECT_TRUE(s_bLinkedFolderWrittenBefore);
}

TEST_F(NativeServerAccess, GraphicsDrawsImagesOfTheJob)
{
	for (DrawMethod eMethod : c_arDrawMethods)
	{
		SCOPED_TRACE(c_arDrawMethodNames[eMethod]);
		EXPECT_TRUE(Drawn(eMethod, L"image.png"));
		EXPECT_TRUE(Drawn(eMethod, (Media() / "image.png").wstring()));
	}
	EXPECT_TRUE(Drawn(MethodBrushTexture, c_sPngDataUrl));

	// A data: URL is decoded into the media folder of the job, also after the
	// script named a folder of its own.
	fs::remove(Media() / "texture.png");
	const fs::path oOther = Other();
	EXPECT_TRUE(Drawn(MethodBrushTexture, c_sPngDataUrl, &oOther));
	EXPECT_TRUE(fs::exists(Media() / "texture.png"));
	EXPECT_FALSE(fs::exists(Other() / "texture.png"));
	fs::remove(Media() / "texture.png");
	fs::remove(Other() / "texture.png");
}

TEST_F(NativeServerAccess, GraphicsDrawsNoImageOutsideTheJob)
{
	const fs::path oOther = Other();
	const fs::path oNoFolder;
	for (DrawMethod eMethod : c_arDrawMethods)
	{
		SCOPED_TRACE(c_arDrawMethodNames[eMethod]);
		EXPECT_FALSE(Drawn(eMethod, (Other() / "image.png").wstring()));
		EXPECT_FALSE(Drawn(eMethod, L"../../other/image.png"));
		EXPECT_FALSE(Drawn(eMethod, (Media() / ".." / ".." / "other" / "image.png").wstring()));
		EXPECT_FALSE(Drawn(eMethod, (Media() / "link.png").wstring()));
		EXPECT_FALSE(Drawn(eMethod, L"link.png"));

		// folders the script names do not count
		EXPECT_FALSE(Drawn(eMethod, (Other() / "image.png").wstring(), &oOther));
		EXPECT_FALSE(Drawn(eMethod, (Other() / "image.png").wstring(), &oNoFolder));
	}
}

TEST_F(NativeServerAccess, GraphicsChecksTheNameAfterAFailedDownload)
{
	// The download fails, then the name is looked for below the media folder
	// and names an image outside the job.
	for (DrawMethod eMethod : c_arDrawMethods)
	{
		SCOPED_TRACE(c_arDrawMethodNames[eMethod]);
		EXPECT_FALSE(Drawn(eMethod, c_sFailedDownload));
	}
}

TEST_F(NativeServerAccess, BrushTextureReadsNoMetafileNextToTheImageOutsideTheJob)
{
	// display.svg is missing, display.wmf (display-emf.emf) next to it is a
	// link to a file outside the job.
	EXPECT_FALSE(SvgDrawn(L"display.svg", Media() / "display.texture.png"));
	EXPECT_FALSE(SvgDrawn(L"display-emf.svg", Media() / "display-emf.texture.png"));
}

TEST_F(NativeServerAccess, BrushTextureWritesNoFileThroughALinkedFolder)
{
	// The svg read through media/folder-link is an svg of the job, but its
	// raster would go into the folder outside the job.
	EXPECT_FALSE(WrittenThroughLinkedFolder());
}

TEST_F(NativeServerAccess, BrushTextureUsesNoFileNextToTheImage)
{
	// the raster next to an svg is a link to an image outside the job
	EXPECT_FALSE(Drawn(MethodBrushTexture, L"sibling.svg"));

	// a name without '.' that opens a file next to the images folder
	EXPECT_FALSE(DrawnWithImagesFolder(DottedMedia(), L"other/image"));

	// images of such a folder are drawn
	EXPECT_TRUE(DrawnWithImagesFolder(DottedMedia(), L"image.png"));
}

TEST_F(NativeServerAccess, GraphicsWritesNothingIntoAFolderOfTheScript)
{
	const fs::path oScript = Script();
	CDocBuilderValue oGraphics = NewGraphics(&oScript);
	oGraphics.Call("put_brushTexture", CDocBuilderValue(c_sPngDataUrl.c_str()), CDocBuilderValue(0));
	oGraphics.Call("save");

	EXPECT_FALSE(fs::exists(Script() / "texture.png"));
	EXPECT_FALSE(fs::exists(Script() / "img.png"));
	fs::remove(Script() / "texture.png");
	fs::remove(Script() / "img.png");
}

TEST_F(NativeServerAccess, GraphicsWritesNoFileThroughALinkInTheMediaFolder)
{
	// texture.png and img.png of the media folder are links to files outside
	// of it: the files they point to stay as they are.
	for (const std::string sFile : { "texture.png", "img.png" })
	{
		SCOPED_TRACE(sFile);
		const fs::path oTarget = Other() / ("target-" + sFile);
		WriteFile(oTarget, c_sOtherFile);
		fs::remove(Media() / sFile);
		fs::create_symlink(oTarget, Media() / sFile);

		WriteImagesFile(sFile);

		EXPECT_EQ(c_sOtherFile, ReadFileContent(oTarget));
		fs::remove(Media() / sFile);
		fs::remove(oTarget);
	}
}

TEST_F(NativeServerAccess, GraphicsWritesNoFileThroughADanglingLinkInTheMediaFolder)
{
	// texture.png and img.png of the media folder are links to files outside
	// of it that do not exist: they are not created.
	for (const std::string sFile : { "texture.png", "img.png" })
	{
		SCOPED_TRACE(sFile);
		const fs::path oTarget = Other() / ("missing-" + sFile);
		fs::remove(oTarget);
		fs::remove(Media() / sFile);
		fs::create_symlink(oTarget, Media() / sFile);

		WriteImagesFile(sFile);

		EXPECT_FALSE(fs::exists(oTarget));
		fs::remove(Media() / sFile);
		fs::remove(oTarget);
	}
}

// The object a script passes to create() as the native object: only the
// host's native control names folders, so with anything else no image of the
// job is drawn (and nothing else is read as a native control).
TEST_F(NativeServerAccess, GraphicsTakesFoldersOnlyFromTheHostNativeControl)
{
	CDocBuilderValue oGlobal = s_context->GetGlobal();
	auto drawn = [&](CDocBuilderValue oNativeObject)
	{
		CDocBuilderValue oSize(c_nCanvas);
		CDocBuilderValue oZero(0);
		auto picture = [&](bool bImage)
		{
			CDocBuilderValue oGraphics = oGlobal.Call("CreateEmbedObject", CDocBuilderValue("CGraphicsEmbed"));
			oGraphics.Call("create", oNativeObject, oSize, oSize, oSize, oSize);
			if (bImage)
				oGraphics.Call("drawImage", CDocBuilderValue(L"image.png"), oZero, oZero, oSize, oSize, CDocBuilderValue(255));
			return ToString(oGraphics.Call("toDataURL", CDocBuilderValue("image/png")));
		};
		std::wstring sWithout = picture(false);
		EXPECT_EQ(0u, sWithout.find(L"data:image/png;base64,"));
		return picture(true) != sWithout;
	};

	// the host's native control
	CDocBuilderValue oHostNative = oGlobal["native"];
	EXPECT_TRUE(drawn(oHostNative));

	// other embed objects of the script
	EXPECT_FALSE(drawn(oGlobal.Call("CreateEmbedObject", CDocBuilderValue("CGraphicsEmbed"))));
	EXPECT_FALSE(drawn(oGlobal.Call("CreateEmbedObject", CDocBuilderValue("CZipEmbed"))));

	// the host's native control after the script put something else in its place
	oGlobal.Set(L"native", s_context->CreateObject());
	EXPECT_FALSE(drawn(oHostNative));
	oGlobal.Set(L"native", oHostNative);
	EXPECT_TRUE(drawn(oHostNative));
}

TEST_F(NativeServerAccess, GetImageOriginalSizeMeasuresOnlyImagesOfTheJob)
{
	EXPECT_TRUE(Measured(L"media/image.png"));
	EXPECT_TRUE(Measured(L"image.png"));
	EXPECT_TRUE(Measured(c_sPngDataUrl));

	EXPECT_FALSE(Measured(L"media/../../other/image.png"));
	EXPECT_FALSE(Measured((Other() / "image.png").wstring()));
	EXPECT_FALSE(Measured(L"media/link.png"));
}
