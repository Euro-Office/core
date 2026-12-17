/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
#include "gtest/gtest.h"

#include "../../embed/server_file_access.h"

using namespace NSServerFileAccess;

namespace
{
	const bool Posix = false;
	const bool Windows = true;
}

TEST(ServerFileAccessNormalize, ResolvesDotsOnPosix)
{
	EXPECT_EQ(L"/tmp/job/a.bin", Normalize(L"/tmp/job/a.bin", Posix));
	EXPECT_EQ(L"/tmp/job/a.bin", Normalize(L"/tmp//job/./x/../a.bin", Posix));
	EXPECT_EQ(L"/srv/other.bin", Normalize(L"/tmp/job/../../srv/other.bin", Posix));
	EXPECT_EQ(L"/", Normalize(L"/", Posix));
	// a backslash is part of the name there
	EXPECT_EQ(L"/tmp/job/a\\b.png", Normalize(L"/tmp/job/a\\b.png", Posix));
	EXPECT_EQ(L"/tmp/job/..\\x", Normalize(L"/tmp/job/..\\x", Posix));
}

TEST(ServerFileAccessNormalize, ResolvesDotsOnWindows)
{
	EXPECT_EQ(L"C:/job/a.bin", Normalize(L"C:\\job\\x\\..\\a.bin", Windows));
	EXPECT_EQ(L"C:/job/a.bin", Normalize(L"C:/job/./a.bin", Windows));
	EXPECT_EQ(L"C:/", Normalize(L"C:\\", Windows));
}

TEST(ServerFileAccessNormalize, RefusesWhatItCannotPlace)
{
	EXPECT_EQ(L"", Normalize(L"", Posix));
	EXPECT_EQ(L"", Normalize(L"job/a.bin", Posix));
	EXPECT_EQ(L"", Normalize(L"../a.bin", Posix));
	EXPECT_EQ(L"", Normalize(L"/..", Posix));
	EXPECT_EQ(L"", Normalize(L"/tmp/../../srv", Posix));
	EXPECT_EQ(L"", Normalize(L"C:\\job\\a.bin", Posix));
	EXPECT_EQ(L"", Normalize(std::wstring(L"/tmp/job/a\0b", 12), Posix));

	EXPECT_EQ(L"", Normalize(L"/tmp/job/a.bin", Windows));
	EXPECT_EQ(L"", Normalize(L"C:", Windows));
	EXPECT_EQ(L"", Normalize(L"C:job\\a.bin", Windows));
	EXPECT_EQ(L"", Normalize(L"C:\\..\\a.bin", Windows));
	EXPECT_EQ(L"", Normalize(L"\\\\server\\share\\job\\a.bin", Windows));
	EXPECT_EQ(L"", Normalize(L"\\\\?\\C:\\job\\a.bin", Windows));
}

TEST(ServerFileAccessIsInside, AcceptsFilesOfTheFolder)
{
	EXPECT_TRUE(IsInside(L"/tmp/job", L"/tmp/job/Editor.bin", Posix));
	EXPECT_TRUE(IsInside(L"/tmp/job/", L"/tmp/job/media/image1.png", Posix));
	EXPECT_TRUE(IsInside(L"/tmp/job", L"/tmp/job/media/../Editor.bin", Posix));
	EXPECT_TRUE(IsInside(L"/tmp/job", L"/tmp/job/a\\b.png", Posix));
	EXPECT_TRUE(IsInside(L"C:\\job", L"C:\\job\\media\\image1.png", Windows));
	EXPECT_TRUE(IsInside(L"C:\\job", L"C:/job/media/image1.png", Windows));
}

TEST(ServerFileAccessIsInside, RefusesEverythingElse)
{
	// a path that leads out of the folder, and names that start like it
	EXPECT_FALSE(IsInside(L"/tmp/job", L"/tmp/job/../../srv/other.bin", Posix));
	EXPECT_FALSE(IsInside(L"/tmp/job", L"/tmp/job-other/Editor.bin", Posix));
	EXPECT_FALSE(IsInside(L"/tmp/job", L"/tmp/jobs", Posix));

	// the system resolves this one to /tmp/x: "a\b\c" is a single name on Linux
	EXPECT_FALSE(IsInside(L"/tmp/job", L"/tmp/job/a\\b\\c/../../x", Posix));

	EXPECT_FALSE(IsInside(L"/tmp/job", L"/tmp/job", Posix));
	EXPECT_FALSE(IsInside(L"/tmp/job", L"/tmp/job/", Posix));
	EXPECT_FALSE(IsInside(L"/tmp/job", L"/srv/other.bin", Posix));
	EXPECT_FALSE(IsInside(L"/tmp/job", L"Editor.bin", Posix));
	EXPECT_FALSE(IsInside(L"", L"/tmp/job/Editor.bin", Posix));
	EXPECT_FALSE(IsInside(L"job", L"job/Editor.bin", Posix));
	// no job folder is the root
	EXPECT_FALSE(IsInside(L"/", L"/srv/other.bin", Posix));
	EXPECT_FALSE(IsInside(L"C:\\", L"C:\\srv\\other.bin", Windows));

	EXPECT_FALSE(IsInside(L"C:\\job", L"C:\\job\\..\\srv\\other.bin", Windows));
	EXPECT_FALSE(IsInside(L"C:\\job", L"D:\\job\\a.bin", Windows));
	EXPECT_FALSE(IsInside(L"\\\\server\\share\\job", L"\\\\server\\share\\job\\a.bin", Windows));
}
