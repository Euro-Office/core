// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX: alphabetical index marks that span text (text:alphabetical-index-mark-start/-end) become XE fields.
// The text inside an open mark used to be held back and written at the mark's end, for one mark only: nested marks
// moved text out of order and gave the outer mark an empty entry, a mark ending in the next paragraph moved text
// into that paragraph, and a mark without an end emptied every paragraph after it.

#include "gtest/gtest.h"

#include "common.h"
#include "DesktopEditor/common/Directory.h"

#include <string>
#include <vector>

namespace
{
	// Per w:p of the body: its text runs, with each XE field instruction as {XE "..."}.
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
			while (pos < para.size())
			{
				const size_t t = para.find(L"<w:t", pos);
				const size_t instr = para.find(L"<w:instrText", pos);
				const size_t first = t < instr ? t : instr;
				if (first == std::wstring::npos)
					break;
				const size_t open_end = para.find(L'>', first);
				if (open_end == std::wstring::npos)
					break;
				const bool is_instr = first == instr;
				if (!is_instr && para[first + 4] != L'>' && para[first + 4] != L' ')
				{
					pos = first + 4;
					continue;
				}
				const size_t close = para.find(L'<', open_end + 1);
				const std::wstring value = para.substr(open_end + 1, close - open_end - 1);
				if (para[open_end - 1] != L'/')
					text += is_instr ? L"{" + value + L"}" : value;
				pos = close == std::wstring::npos ? para.size() : close;
			}
			result.push_back(text);
			at = end;
		}
		return result;
	}
}

TEST(OdtToDocxIndexRangeMark, NestedEndlessAndCrossParagraphMarksKeepTheText)
{
	const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/index_range_mark.odt");
	ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";
	const std::wstring document = read_part(dir, L"word/document.xml");
	EXPECT_TRUE(is_well_formed(document));

	const std::vector<std::wstring> expected = {
		L"Alpha free software{XE \"software\"} foundation{XE \"free software foundation\"} omega.",
		L"Beta space{XE \"space\"}{XE \"space\"} end.",
		L"One two three.",
		L"Four five six.",
		L"Seven eight nine.",
		L"Last paragraph.",
	};
	const std::vector<std::wstring> actual = paragraphs(document);
	ASSERT_GE(actual.size(), expected.size()) << document;
	for (size_t i = 0; i < expected.size(); ++i)
		EXPECT_EQ(actual[i], expected[i]) << "paragraph " << i;

	NSDirectory::DeleteDirectory(dir);
}

// A mark in front of the first text of a drop-cap paragraph is converted before that text. It belongs to its paragraph
// too: its XE field comes after the marked text, and its id stays free for later marks (the mark was left open for the
// rest of the document). An id whose mark did not end in its paragraph can be used again as well.
TEST(OdtToDocxIndexRangeMark, DropCapMarksAndReusedIdsGetTheirEntries)
{
	const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/index_range_mark.odt");
	ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";
	const std::wstring document = read_part(dir, L"word/document.xml");
	EXPECT_TRUE(is_well_formed(document));

	const std::vector<std::wstring> actual = paragraphs(document);
	ASSERT_GE(actual.size(), 10u) << document;
	// the drop cap letter has a paragraph of its own; the drop cap code takes the letter out of the text, entry included
	EXPECT_EQ(actual[6], L"D");
	const std::wstring marked = L"rop cap{XE \"";
	EXPECT_EQ(actual[7].compare(0, marked.size(), marked), 0) << actual[7];
	const std::wstring tail = L"\"} tail.";
	EXPECT_TRUE(actual[7].size() >= tail.size() && actual[7].compare(actual[7].size() - tail.size(), tail.size(), tail) == 0) << actual[7];
	EXPECT_EQ(actual[8], L"Reuse again{XE \"again\"} end.");
	EXPECT_EQ(actual[9], L"Gee twice{XE \"twice\"}.");

	NSDirectory::DeleteDirectory(dir);
}

// Every mark writes the text it covers as its entry, so nested marks would write that text once per mark: an entry is
// cut after 1024 characters. The cut is made before the entry is XML-encoded, so it never splits an entity.
TEST(OdtToDocxIndexRangeMark, LongEntriesAreCut)
{
	const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/index_range_mark.odt");
	ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";
	const std::wstring document = read_part(dir, L"word/document.xml");
	EXPECT_TRUE(is_well_formed(document));

	const std::vector<std::wstring> actual = paragraphs(document);
	ASSERT_GE(actual.size(), 11u) << document;
	const std::wstring covered = std::wstring(1023, L'y') + L"&amp;";
	EXPECT_EQ(actual[10], L"Long " + covered + std::wstring(100, L'z') + L"{XE \"" + covered + L"\"} end.");

	NSDirectory::DeleteDirectory(dir);
}
