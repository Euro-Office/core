// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: a threaded comment keeps its date (dT) as dc:date of the cell
// annotation. A legacy comment has no date, so its annotation gets none.

#include "gtest/gtest.h"

#include "common.h"

#include <string>
#include <vector>

namespace
{
	// The office:annotation elements of content.xml, in document order.
	std::vector<std::wstring> annotations(const std::wstring& xml)
	{
		std::vector<std::wstring> result;
		const std::wstring open = L"<office:annotation";
		const std::wstring close = L"</office:annotation>";
		size_t pos = 0;
		while ((pos = xml.find(open, pos)) != std::wstring::npos)
		{
			const size_t end = xml.find(close, pos);
			if (end == std::wstring::npos)
				break;
			result.push_back(xml.substr(pos, end + close.size() - pos));
			pos = end + close.size();
		}
		return result;
	}
} // namespace

TEST(XlsxToOdsCommentDate, ThreadedCommentWritesItsDate)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/comment_threaded_date.xlsx");
	ASSERT_FALSE(dir.empty()) << "conversion failed";
	const std::wstring xml = read_part(dir, L"content.xml");
	ASSERT_FALSE(xml.empty()) << "content.xml is missing";

	const std::vector<std::wstring> notes = annotations(xml);
	ASSERT_EQ(notes.size(), 2u);

	// A1: threaded comment, dT="2024-03-05T14:07:09.12".
	EXPECT_NE(notes[0].find(L"Threaded note"), std::wstring::npos);
	EXPECT_NE(notes[0].find(L"<dc:date>2024-03-05T14:07:09.12</dc:date>"), std::wstring::npos)
		<< std::string(notes[0].begin(), notes[0].end());

	// B1: legacy comment without a date.
	EXPECT_NE(notes[1].find(L"Legacy note"), std::wstring::npos);
	EXPECT_EQ(notes[1].find(L"<dc:date>"), std::wstring::npos)
		<< std::string(notes[1].begin(), notes[1].end());
}
