// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODF -> OOXML: text:s stands for text:c spaces. The count was used as it was read, so a count of
// 4294967295 (or "-1", which is read as that) asked for a string of 4294967295 characters. As in
// LibreOffice, counts are now cut at 65535, and a count above 2147483647 gives one space.

#include "gtest/gtest.h"

#include "common.h"
#include "DesktopEditor/common/Directory.h"

#include <string>
#include <vector>

#if GTEST_HAS_DEATH_TEST && defined(__linux__)
#include <fstream>
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace
{
	// Per w:p of the body: the text of its w:t elements.
	std::vector<std::wstring> paragraphs(const std::wstring& document)
	{
		std::vector<std::wstring> result;
		size_t at = 0;
		while ((at = document.find(L"<w:p", at)) != std::wstring::npos)
		{
			const wchar_t next = at + 4 < document.size() ? document[at + 4] : L'\0';
			if (next != L'>' && next != L' ')
			{
				at += 4;
				continue;
			}
			size_t end = document.find(L"</w:p>", at);
			if (end == std::wstring::npos)
				end = document.size();
			const std::wstring para = document.substr(at, end - at);
			std::wstring text;
			size_t pos = 0;
			while ((pos = para.find(L"<w:t", pos)) != std::wstring::npos)
			{
				const wchar_t after = pos + 4 < para.size() ? para[pos + 4] : L'\0';
				const size_t open_end = para.find(L'>', pos);
				if ((after != L'>' && after != L' ') || open_end == std::wstring::npos)
				{
					pos += 4;
					continue;
				}
				if (para[open_end - 1] == L'/')
				{
					pos = open_end + 1;
					continue;
				}
				const size_t close = para.find(L'<', open_end + 1);
				text += para.substr(open_end + 1, close - open_end - 1);
				pos = close == std::wstring::npos ? para.size() : close;
			}
			result.push_back(text);
			at = end;
		}
		return result;
	}

#if GTEST_HAS_DEATH_TEST && defined(__linux__)
	// Private data the process has mapped now, in bytes (what RLIMIT_DATA is checked against).
	unsigned long long data_size()
	{
		std::ifstream status("/proc/self/status");
		std::string key;
		unsigned long long kb = 0;
		while (status >> key)
		{
			if (key == "VmData:")
			{
				status >> kb;
				break;
			}
		}
		return kb * 1024;
	}

	// Runs in the death-test child: converts the file with 512 MB more private data allowed.
	// Returns 0 when both huge counts came out as one space.
	int convert_huge_counts_under_data_limit()
	{
		alarm(60);
		const unsigned long long limit = data_size() + 512ULL * 1024 * 1024;
		const struct rlimit rl = { (rlim_t)limit, (rlim_t)limit };
		setrlimit(RLIMIT_DATA, &rl);

		std::wstring dir;
		try
		{
			dir = convert_odf_to_ooxml_dir(L"ExampleFiles/space_count_huge.odt");
		}
		catch (...)
		{
			return 2;
		}
		if (dir.empty())
			return 1;
		const std::vector<std::wstring> text = paragraphs(read_part(dir, L"word/document.xml"));
		NSDirectory::DeleteDirectory(dir);
		const std::vector<std::wstring> expected = {
			L"Alpha beta",
			L"Gamma delta",
			L"Last paragraph."
		};
		return text == expected ? 0 : 3;
	}
#endif
}

TEST(OdfToOoxmlSpaceCount, CountsAboveTheLimitAreCut)
{
	const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/space_count.odt");
	ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";
	const std::wstring document = read_part(dir, L"word/document.xml");
	NSDirectory::DeleteDirectory(dir);
	EXPECT_TRUE(is_well_formed(document));

	const std::vector<std::wstring> text = paragraphs(document);
	ASSERT_EQ(text.size(), 3u);
	EXPECT_EQ(text[0].size(), std::wstring(L"Alphabeta").size() + 65535);
	EXPECT_EQ(text[0], L"Alpha" + std::wstring(65535, L' ') + L"beta");
	EXPECT_EQ(text[1], L"Gamma   delta");
	EXPECT_EQ(text[2], L"Epsilon" + std::wstring(65535, L' ') + L"zeta");
}

// Before the fix the child asked for 16 GiB (4294967295 wide characters) and the conversion failed.
TEST(OdfToOoxmlSpaceCount, HugeCountsStayBounded)
{
#if GTEST_HAS_DEATH_TEST && defined(__linux__)
	ASSERT_EXIT(_exit(convert_huge_counts_under_data_limit()), ::testing::ExitedWithCode(0), "");
#else
	GTEST_SKIP() << "needs death tests and Linux (/proc/self/status, RLIMIT_DATA)";
#endif
}
