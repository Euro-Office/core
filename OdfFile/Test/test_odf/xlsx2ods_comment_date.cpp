// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: a threaded comment keeps its date (dT) as dc:date of the cell
// annotation, and its author is the displayName of its person instead of the
// legacy placeholder "tc={id}". A legacy comment keeps its own author and gets
// no date.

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

	// The text of dc:creator in one annotation, or an empty string.
	std::wstring creator(const std::wstring& note)
	{
		const std::wstring open = L"<dc:creator>";
		const std::wstring close = L"</dc:creator>";
		const size_t pos = note.find(open);
		if (pos == std::wstring::npos)
			return L"";
		const size_t end = note.find(close, pos);
		if (end == std::wstring::npos)
			return L"";
		return note.substr(pos + open.size(), end - pos - open.size());
	}

	std::string narrow(const std::wstring& s)
	{
		return std::string(s.begin(), s.end());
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

TEST(XlsxToOdsCommentAuthor, ThreadedCommentWritesItsPersonName)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/comment_threaded_date.xlsx");
	ASSERT_FALSE(dir.empty()) << "conversion failed";
	const std::vector<std::wstring> notes = annotations(read_part(dir, L"content.xml"));
	ASSERT_EQ(notes.size(), 2u);

	// A1: threaded comment, legacy author "tc={6B2C1F10-...}", person "Test Person".
	EXPECT_EQ(creator(notes[0]), L"Test Person") << narrow(notes[0]);
	// B1: legacy comment keeps its own author.
	EXPECT_EQ(creator(notes[1]), L"Plain Author") << narrow(notes[1]);
}

TEST(XlsxToOdsCommentAuthor, PersonIdMatchesIgnoringCaseAndFallsBack)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/comment_threaded_author.xlsx");
	ASSERT_FALSE(dir.empty()) << "conversion failed";
	const std::vector<std::wstring> notes = annotations(read_part(dir, L"content.xml"));
	ASSERT_EQ(notes.size(), 2u);

	// A1: personId in upper case, the person's id in lower case: same GUID.
	EXPECT_EQ(creator(notes[0]), L"Lower Case Id") << narrow(notes[0]);
	// B1: personId without a person entry keeps the legacy author.
	EXPECT_EQ(creator(notes[1]), L"tc={9E8D7C6B-5A49-4382-9170-6F5E4D3C2B1A}") << narrow(notes[1]);
}
