// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: a complex field nested in a field that writes no ODF element (ADDIN, IF) keeps the rest of its
// paragraph.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	const wchar_t* fixture = L"ExampleFiles/nested_fields.docx";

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

	std::wstring converted_content()
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(fixture);
		if (dir.empty())
			return L"";
		return read_part(dir, L"content.xml");
	}
}

// Paragraph 1: 'Cite ' { ADDIN EN.CITE { ADDIN EN.CITE.DATA } } '(Smith 2001)' ' TAILWORD end.'
// (the inner field sits in the outer field's instruction, as Word writes citations).
TEST(DocxToOdt, NestedFieldInInstructionKeepsTextAfterIt)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(content));
	EXPECT_EQ(paragraph_text(content, L"TAILWORD"), L"Cite (Smith 2001) TAILWORD end.");
}

// Paragraph 2: the inner ADDIN field sits in the outer field's result.
TEST(DocxToOdt, NestedFieldInResultKeepsTextAfterIt)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_EQ(paragraph_text(content, L"TAILRESULT"), L"Cite (Smith 2001) TAILRESULT end.");
}

// Paragraphs 3 and 4 pin the text the converter writes today: the result of the field nested in the instruction
// ('Mr', '1') still shows up before the outer result, where Word shows only the outer result. These tests guard the
// text after the field; a later fix of that older behaviour is expected to change these strings.
// Paragraph 3: 'Dear ' { IF { MERGEFIELD Title } = "Mr" "Sir" "Madam" } 'Sir' ' TAILMERGE end.'
TEST(DocxToOdt, NestedFieldMergeFieldInIfKeepsTextAfterIt)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_EQ(paragraph_text(content, L"TAILMERGE"), L"Dear MrSir TAILMERGE end.");
}

// Paragraph 4: bookmark bmPage around 'Page ' { IF { PAGE } = 1 "first" "other" } 'first' ' TAILPAGE end.'
TEST(DocxToOdt, NestedFieldPageInIfKeepsTextAndBookmarkEnd)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_EQ(paragraph_text(content, L"TAILPAGE"), L"Page 1first TAILPAGE end.");
	EXPECT_NE(content.find(L"<text:bookmark-end text:name=\"bmPage\"/>"), std::wstring::npos);
}

// Paragraph 5: { REF bmRef \h } with 'Tar' { ADDIN X } 'get' in its result, then ' TAILREF end.'
TEST(DocxToOdt, NestedFieldInReferenceResultKeepsTextAfterIt)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_EQ(paragraph_text(content, L"TAILREF"), L"Target See Tarxget TAILREF end.");
}

// Paragraph 6 (one unknown field, not nested) and the last paragraph stay as they were.
TEST(DocxToOdt, NestedFieldControlFlatFieldAndNextParagraph)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_EQ(paragraph_text(content, L"TAILFLAT"), L"Cite (Smith 2001) TAILFLAT end.");
	EXPECT_EQ(paragraph_text(content, L"NEXTPARA"), L"NEXTPARA last paragraph.");
}
