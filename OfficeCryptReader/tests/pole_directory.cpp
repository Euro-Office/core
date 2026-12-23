/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// The directory of an OLE file is a tree of links between entries. In a damaged file the links can form a cycle,
// which used to make pole run out of memory or stack while listing the streams.

#include "../../Common/3dParty/pole/pole.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace
{
	const uint32_t NONE = 0xFFFFFFFF;

	void Put(std::vector<unsigned char>& file, size_t pos, uint32_t value, int bytes = 4)
	{
		for (int i = 0; i < bytes; ++i)
			file[pos + i] = static_cast<unsigned char>(value >> (8 * i));
	}

	struct Entry
	{
		char name;
		int type; // 1 storage, 2 stream, 5 root
		uint32_t left, right, child;
	};

	// Header, one FAT sector and one directory sector with three entries.
	std::wstring WriteFile(const Entry (&entries)[3])
	{
		std::vector<unsigned char> file(3 * 512, 0);
		const unsigned char signature[] = { 0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1 };
		std::copy(signature, signature + 8, file.begin());
		Put(file, 24, 0x3E, 2);
		Put(file, 26, 3, 2);
		Put(file, 28, 0xFFFE, 2);
		Put(file, 30, 9, 2);          // sector size
		Put(file, 32, 6, 2);          // mini sector size
		Put(file, 44, 1);             // FAT sectors
		Put(file, 48, 1);             // first directory sector
		Put(file, 56, 4096);          // mini stream cutoff
		Put(file, 60, 0xFFFFFFFE);    // no mini FAT
		Put(file, 68, 0xFFFFFFFE);    // no DIFAT sectors
		for (size_t pos = 76; pos < 512; pos += 4)
			Put(file, pos, NONE);
		Put(file, 76, 0);             // the FAT is in sector 0

		for (size_t pos = 512; pos < 1024; pos += 4)
			Put(file, pos, NONE);
		Put(file, 512, 0xFFFFFFFD);
		Put(file, 516, 0xFFFFFFFE);

		for (int i = 0; i < 3; ++i)
		{
			const size_t pos = 1024 + 128 * i;
			Put(file, pos, entries[i].name, 2);
			Put(file, pos + 64, 4, 2); // name length in bytes, with the terminator
			file[pos + 66] = static_cast<unsigned char>(entries[i].type);
			Put(file, pos + 68, entries[i].left);
			Put(file, pos + 72, entries[i].right);
			Put(file, pos + 76, entries[i].child);
			Put(file, pos + 116, 0xFFFFFFFE);
		}

		const char* path = "pole_directory.tmp";
		FILE* out = std::fopen(path, "wb");
		std::fwrite(file.data(), 1, file.size(), out);
		std::fclose(out);
		return L"pole_directory.tmp";
	}

	size_t CountStreams(const Entry (&entries)[3])
	{
		const std::wstring path = WriteFile(entries);
		POLE::Storage storage(path.c_str());
		EXPECT_TRUE(storage.open());
		const size_t count = storage.GetAllStreams(L"/").size();
		EXPECT_FALSE(storage.exists(L"/C")); // the lookup by name has to stop too
		storage.close();
		std::remove("pole_directory.tmp");
		return count;
	}
}

TEST(PoleDirectory, ListsAnIntactDirectory)
{
	const Entry entries[3] = { { 'R', 5, NONE, NONE, 1 }, { 'A', 2, NONE, 2, NONE }, { 'B', 2, NONE, NONE, NONE } };
	EXPECT_EQ(2u, CountStreams(entries));
}

TEST(PoleDirectory, StopsAtAnEntryThatFollowsItself)
{
	const Entry entries[3] = { { 'R', 5, NONE, NONE, 1 }, { 'A', 2, NONE, 2, NONE }, { 'B', 2, NONE, 2, NONE } };
	EXPECT_EQ(2u, CountStreams(entries));
}

TEST(PoleDirectory, StopsAtACycleOfSiblings)
{
	const Entry entries[3] = { { 'R', 5, NONE, NONE, 1 }, { 'A', 2, NONE, 2, NONE }, { 'B', 2, NONE, 1, NONE } };
	EXPECT_EQ(2u, CountStreams(entries));
}

TEST(PoleDirectory, StopsAtAStorageThatContainsItsParent)
{
	const Entry entries[3] = { { 'R', 5, NONE, NONE, 1 }, { 'A', 1, NONE, 2, 0 }, { 'B', 2, NONE, NONE, NONE } };
	EXPECT_EQ(1u, CountStreams(entries));
}
