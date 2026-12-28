// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: a simple SEQ field (w:fldSimple), the form a caption number takes, keeps the rest of its paragraph.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// True if `first` and `second` both occur and no paragraph ends between them.
	bool in_same_paragraph(const std::wstring& content, const std::wstring& first, const std::wstring& second)
	{
		const size_t a = content.find(first);
		if (a == std::wstring::npos)
			return false;
		const size_t b = content.find(second, a + first.size());
		if (b == std::wstring::npos)
			return false;
		const size_t end = content.find(L"</text:p>", a + first.size());
		return end != std::wstring::npos && b < end;
	}

	// Text of the paragraph that holds `marker`, without tags (empty if not found).
	std::wstring paragraph_text(const std::wstring& content, const std::wstring& marker)
	{
		const size_t at = content.find(marker);
		if (at == std::wstring::npos)
			return L"";
		// The last "<text:p " or "<text:p>" before the marker, not "<text:page..." or "<text:placeholder...".
		const size_t open_attrs = content.rfind(L"<text:p ", at);
		const size_t open_plain = content.rfind(L"<text:p>", at);
		size_t start = open_attrs;
		if (start == std::wstring::npos || (open_plain != std::wstring::npos && open_plain > start))
			start = open_plain;
		const size_t end = content.find(L"</text:p>", at);
		if (start == std::wstring::npos || end == std::wstring::npos)
			return L"";
		std::wstring text;
		bool in_tag = false;
		for (size_t i = start; i < end; ++i)
		{
			if (content[i] == L'<')
				in_tag = true;
			else if (content[i] == L'>')
				in_tag = false;
			else if (!in_tag)
				text += content[i];
		}
		return text;
	}
}

// 'Table ' + bookmark refTable0 around <w:fldSimple w:instr=" SEQ Table \* ARABIC "> '1' + ': TAILONE'.
TEST(DocxToOdt, SimpleSequenceFieldKeepsTextAfterIt)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/simple_sequence_field.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";

	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_FALSE(content.empty()) << "content.xml is missing";
	EXPECT_TRUE(is_well_formed(content));
	EXPECT_TRUE(in_same_paragraph(content, L"Table ", L"TAILONE"));
	EXPECT_EQ(paragraph_text(content, L"Table "), L"Table 1: TAILONE");
	EXPECT_TRUE(in_same_paragraph(content, L"<text:bookmark-start text:name=\"refTable0\"/>",
								  L"<text:bookmark-end text:name=\"refTable0\"/>"));
}

// 'Figure ' + <w:fldSimple w:instr=" SEQ Figure \* ARABIC "> '2' + ' TAILTWO', no bookmark;
// the next paragraph stays a paragraph of its own.
TEST(DocxToOdt, SimpleSequenceFieldWithoutBookmarkKeepsTextAfterIt)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/simple_sequence_field.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";

	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_FALSE(content.empty()) << "content.xml is missing";
	EXPECT_TRUE(in_same_paragraph(content, L"Figure ", L"TAILTWO"));
	EXPECT_EQ(paragraph_text(content, L"Figure "), L"Figure 2 TAILTWO");
	EXPECT_FALSE(in_same_paragraph(content, L"TAILTWO", L"NEXTPARA"));
	EXPECT_NE(content.find(L"NEXTPARA"), std::wstring::npos);
}
