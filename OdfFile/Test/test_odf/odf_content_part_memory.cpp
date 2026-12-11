// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODF writer: content.xml is written as UTF-8 without holding the whole part several times as wide
// characters, so a large spreadsheet still saves under the converter's memory limit.

#include "gtest/gtest.h"

#include "common.h"
#include "DesktopEditor/common/Directory.h"
#include "DesktopEditor/common/File.h"

#include <sstream>
#include <string>

#include "Writer/Format/object_package.h"

#ifndef _WIN32
#include <fstream>
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace
{
	using cpdoccore::odf_writer::package::content_content;
	using cpdoccore::odf_writer::package::content_content_ptr;
	using cpdoccore::odf_writer::package::content_file;

	// Writes content.xml with the given office:body content into a new folder and returns the folder.
	std::wstring write_content_part(const std::wstring& body)
	{
		const std::wstring dir = NSDirectory::CreateDirectoryWithUniqueName(NSDirectory::GetTempPath());
		content_content_ptr content = content_content::create();
		content->content() << body;
		content_file file;
		file.set_content(content);
		file.write(dir);
		return dir;
	}

	std::string read_bytes(const std::wstring& path)
	{
		std::string bytes;
		NSFile::CFileBinary::ReadAllTextUtf8A(path, bytes);
		return bytes;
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

	// Runs in the death-test child: builds a body of about 12 million characters, then allows 48 MB more
	// private data and writes content.xml. Returns 0 when the part was written whole.
	int write_large_body_under_data_limit()
	{
		alarm(60);
		const std::wstring dir = NSDirectory::CreateDirectoryWithUniqueName(NSDirectory::GetTempPath());
		content_content_ptr content = content_content::create();
		const std::wstring paragraph = L"<text:p>" + std::wstring(1000, L'x') + L"</text:p>";
		for (int i = 0; i < 12000; ++i)
			content->content() << paragraph;
		content_file file;
		file.set_content(content);

		const unsigned long long limit = data_size() + 48ULL * 1024 * 1024;
		const struct rlimit rl = { (rlim_t)limit, (rlim_t)limit };
		setrlimit(RLIMIT_DATA, &rl);

		int rc = 0;
		try
		{
			file.write(dir);
			NSFile::CFileBinary part;
			if (!part.OpenFile(dir + FILE_SEPARATOR_STR + L"content.xml")
				|| (unsigned long long)part.GetFileSize() < 12000ULL * paragraph.size())
				rc = 1;
		}
		catch (...)
		{
			rc = 2;
		}
		NSDirectory::DeleteDirectory(dir);
		return rc;
	}
#endif
}

// Non-ASCII and astral characters come out as their UTF-8 bytes, also where the part is long enough
// to be converted in several pieces.
TEST(OdfContentPart, WritesUtf8)
{
	std::wstring body;
	for (int i = 0; i < 300; ++i)
		body += L"<text:p>" + std::wstring(997, L'a') + L"ä€\U0001F600</text:p>";

	const std::wstring dir = write_content_part(body);
	const std::string bytes = read_bytes(dir + FILE_SEPARATOR_STR + L"content.xml");
	NSDirectory::DeleteDirectory(dir);

	const std::string declaration = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>";
	ASSERT_EQ(bytes.compare(0, declaration.size(), declaration), 0) << "missing XML declaration";

	std::string expected_body;
	for (int i = 0; i < 300; ++i)
		expected_body += "<text:p>" + std::string(997, 'a') + "\xC3\xA4\xE2\x82\xAC\xF0\x9F\x98\x80</text:p>";
	const std::string expected_end = "<office:body>" + expected_body + "</office:body></office:document-content>";
	ASSERT_GE(bytes.size(), expected_end.size());
	EXPECT_EQ(bytes.compare(bytes.size() - expected_end.size(), expected_end.size(), expected_end), 0)
		<< "office:body is not the UTF-8 of the written body";

	const std::wstring text = NSFile::CUtf8Converter::GetUnicodeStringFromUTF8(
		(BYTE*)bytes.c_str() + declaration.size(), (LONG)(bytes.size() - declaration.size()));
	EXPECT_TRUE(is_well_formed(text));
}

// A body of about 12 million characters is written with 48 MB of private memory to spare. Holding it
// as wide-character copies needs several times its size (4 bytes per character each).
TEST(OdfContentPart, LargeBodyUnderDataLimit)
{
#if GTEST_HAS_DEATH_TEST && defined(__linux__)
	ASSERT_EXIT(_exit(write_large_body_under_data_limit()), ::testing::ExitedWithCode(0), "");
#else
	GTEST_SKIP() << "needs death tests and Linux (/proc/self/status, RLIMIT_DATA)";
#endif
}
