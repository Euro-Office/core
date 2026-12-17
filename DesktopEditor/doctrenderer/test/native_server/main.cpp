/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// The native object of a docbuilder context on a server (--save-use-only-names):
// a script reads only files below the job folder and only fonts of the font
// list, and SetFilePath from a script does nothing. The suite drives the object
// through the public CDocBuilder API, so it runs the library code docbuilder runs.

#include "gtest/gtest.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

#include "docbuilder.h"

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

	void WriteFile(const fs::path& oPath, const std::string& sData)
	{
		std::ofstream oFile(oPath, std::ios::binary);
		oFile.write(sData.data(), (std::streamsize)sData.size());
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

	static fs::path Job() { return s_root / "job"; }
	static fs::path Other() { return s_root / "other"; }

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

	static void SetUpTestSuite()
	{
		s_root = fs::temp_directory_path() / ("doctrenderer_native_server_" + std::to_string(getpid()));
		fs::remove_all(s_root);
		fs::create_directories(Job() / "media");
		fs::create_directories(Other());
		fs::create_directories(s_root / "job-other");
		fs::create_directories(s_root / "save");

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

		CDocBuilder::Initialize();
		s_builder = new CDocBuilder();
		s_context = new CDocBuilderContext(s_builder->GetContext());

		// The host names the job folder.
		Call("SetFilePath", Job() / "Editor.bin");

		// Without server mode the object reads every path, so each path used
		// below names a file that can be read.
		s_nOtherFileBefore = Length(Call("GetFileBinary", Other() / "file.bin"));
		s_nOtherFontBefore = Length(Call("GetFontBinary", Other() / "file.bin"));
		s_nFontLikeBefore = Length(Call("GetFontBinary", Other() / "font.ttf"));
		s_bOtherArchiveBefore = Call("ZipOpen", Other() / "archive.zip").IsObject();
		s_sEntryOutsideBefore = ToString(Call("ZipFileAsString", L"../../other/file.bin"));
		Native().Call("ZipClose");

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
