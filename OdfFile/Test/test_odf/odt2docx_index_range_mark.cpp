// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX: alphabetical index marks that span text (text:alphabetical-index-mark-start/-end) become XE fields.
// The text inside an open mark used to be held back and written at the mark's end, for one mark only: nested marks
// moved text out of order and gave the outer mark an empty entry, a mark ending in the next paragraph moved text
// into that paragraph, and a mark without an end dropped the rest of the document.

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
