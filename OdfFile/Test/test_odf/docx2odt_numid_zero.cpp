// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: w:numId 0 means no numbering and removes the numbering of the style
// (ISO/IEC 29500-1 17.9.18). The ODT import writes it for heading styles without a list.

#include "gtest/gtest.h"

#include "common.h"

#include <string>
#include <vector>

namespace
{
	// The start tag of the text:list that holds the paragraph with exactly `text`,
	// "" if it is in no list, "?" if there is no such paragraph.
	std::wstring enclosing_list(const std::wstring& content, const std::wstring& text)
	{
		const size_t end = content.find(L">" + text + L"</");
		if (end == std::wstring::npos)
			return L"?";
		std::vector<std::wstring> open;
		for (size_t pos = content.find(L'<'); pos < end; pos = content.find(L'<', pos + 1))
		{
			if (content.compare(pos, 11, L"<text:list ") == 0 || content.compare(pos, 11, L"<text:list>") == 0)
				open.push_back(content.substr(pos, content.find(L'>', pos) + 1 - pos));
			else if (content.compare(pos, 12, L"</text:list>") == 0 && !open.empty())
				open.pop_back();
		}
		return open.empty() ? L"" : open.back();
	}

	// The start tag of the text:p or text:h that holds `text`.
	std::wstring paragraph_tag(const std::wstring& content, const std::wstring& text)
	{
		const size_t pos = content.find(L">" + text + L"</");
		if (pos == std::wstring::npos)
			return L"";
		const size_t h = content.rfind(L"<text:h", pos);
		const size_t p = content.rfind(L"<text:p", pos);
		const size_t start = (h == std::wstring::npos || (p != std::wstring::npos && p > h)) ? p : h;
		return start == std::wstring::npos ? L"" : content.substr(start, content.find(L'>', start) + 1 - start);
	}
}

TEST(DocxToOdt, NumIdZeroIsNoList)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/numid_zero_no_list.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_FALSE(content.empty()) << "content.xml is missing";
	EXPECT_TRUE(is_well_formed(content));

	EXPECT_EQ(content.find(L"<text:list>"), std::wstring::npos) << "a list without a list style";

	// Heading 1 style: w:outlineLvl 0 and w:numId 0
	const std::wstring heading = paragraph_tag(content, L"Heading no list");
	EXPECT_EQ(heading.rfind(L"<text:h", 0), 0u) << heading;
	EXPECT_NE(heading.find(L"text:outline-level=\"1\""), std::wstring::npos) << heading;
	EXPECT_EQ(enclosing_list(content, L"Heading no list"), L"");

	// Own w:numId 0 under a numbered paragraph style
	EXPECT_EQ(enclosing_list(content, L"Numbered style off"), L"");
	EXPECT_EQ(enclosing_list(content, L"Plain last"), L"");

	const std::wstring list = enclosing_list(content, L"Real item one");
	EXPECT_NE(list.find(L"text:style-name=\""), std::wstring::npos) << list;
	EXPECT_EQ(enclosing_list(content, L"Real item two"), list);
	EXPECT_EQ(enclosing_list(content, L"Numbered style on"), list);
	// the numId 0 paragraph closes the list; the next item goes on with its numbering
	EXPECT_NE(enclosing_list(content, L"Numbered style on").find(L"text:continue-numbering=\"true\""), std::wstring::npos);
}
