// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

#include "gtest/gtest.h"

#include "../Path.h"

#if !defined(_WIN32)

TEST(PathInDirectory, FileBelowTheFolder)
{
	EXPECT_TRUE(NSSystemPath::IsPathInDirectory(L"/job/src", L"/job/src/a.png"));
	EXPECT_TRUE(NSSystemPath::IsPathInDirectory(L"/job/src", L"/job/src/./x/../a.png"));
}

TEST(PathInDirectory, ParentFolderIsOutside)
{
	EXPECT_FALSE(NSSystemPath::IsPathInDirectory(L"/job/src", L"/job/src/../a.png"));
	EXPECT_FALSE(NSSystemPath::IsPathInDirectory(L"/job/src", L"/job/src/x/../../../etc/passwd"));
}

TEST(PathInDirectory, SiblingWithTheSamePrefixIsOutside)
{
	EXPECT_FALSE(NSSystemPath::IsPathInDirectory(L"/job/src", L"/job/src-old/a.png"));
}

TEST(PathInDirectory, EmptyOrRelativeIsOutside)
{
	EXPECT_FALSE(NSSystemPath::IsPathInDirectory(L"", L"/job/src/a.png"));
	EXPECT_FALSE(NSSystemPath::IsPathInDirectory(L"/job/src", L"job/src/a.png"));
}

TEST(ResolveInDirectory, RelativeNameInsideTheBoundary)
{
	EXPECT_EQ(L"/job/src/sub/a.png", NSSystemPath::ResolveInDirectory(L"/job/src", L"/job/src/sub", L"a.png"));
	EXPECT_EQ(L"/job/src/a.png", NSSystemPath::ResolveInDirectory(L"/job/src", L"/job/src/sub", L"../a.png"));
}

TEST(ResolveInDirectory, NameLeavingTheBoundaryGivesEmpty)
{
	EXPECT_TRUE(NSSystemPath::ResolveInDirectory(L"/job/src", L"/job/src/sub", L"../../a.png").empty());
	EXPECT_TRUE(NSSystemPath::ResolveInDirectory(L"/job/src", L"/job/src", L"../../../etc/passwd").empty());
}

TEST(ResolveInDirectory, LeadingSeparatorStaysInsideTheBase)
{
	const std::wstring wsPath = NSSystemPath::ResolveInDirectory(L"/job/src", L"/job/src", L"/etc/passwd");
	EXPECT_EQ(L"/job/src/etc/passwd", wsPath);
}

TEST(ResolveInDirectory, DriveOrEmptyNameGivesEmpty)
{
	EXPECT_TRUE(NSSystemPath::ResolveInDirectory(L"/job/src", L"/job/src", L"C:/x.png").empty());
	EXPECT_TRUE(NSSystemPath::ResolveInDirectory(L"/job/src", L"/job/src", L"").empty());
	EXPECT_TRUE(NSSystemPath::ResolveInDirectory(L"", L"/job/src", L"a.png").empty());
}

#endif
