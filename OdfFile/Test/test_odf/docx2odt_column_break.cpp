// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: a column or page break (w:br) becomes fo:break-before of the paragraph that starts after it.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// Value of `attribute` in the last `tag` start tag before the first `text`, or "" if there is none.
	std::wstring attribute_before(const std::wstring& content, const std::wstring& tag, const std::wstring& attribute,
		const std::wstring& text)
	{
		const size_t at = content.find(text);
		if (at == std::wstring::npos)
			return L"";
		const size_t begin = content.rfind(tag, at);
		if (begin == std::wstring::npos)
			return L"";
		const size_t end = content.find(L'>', begin);
		const size_t value = content.find(attribute + L"=\"", begin);
		if (value == std::wstring::npos || value > end)
			return L"";
		const size_t value_begin = value + attribute.size() + 2;
		return content.substr(value_begin, content.find(L'"', value_begin) - value_begin);
	}

	// The automatic style element called `name`, or "" if there is none.
	std::wstring style_element(const std::wstring& content, const std::wstring& name)
	{
		if (name.empty())
			return L"";
		const size_t at = content.find(L"style:name=\"" + name + L"\"");
		if (at == std::wstring::npos)
			return L"";
		const size_t begin = content.rfind(L"<style:style ", at);
		const size_t start_tag_end = content.find(L'>', at);
		if (begin == std::wstring::npos || start_tag_end == std::wstring::npos)
			return L"";
		if (content[start_tag_end - 1] == L'/')
			return content.substr(begin, start_tag_end + 1 - begin);
		const size_t end = content.find(L"</style:style>", start_tag_end);
		return end == std::wstring::npos ? L"" : content.substr(begin, end - begin);
	}

	// Style of the paragraph that holds `text`; "" for a paragraph without a style.
	std::wstring paragraph_style(const std::wstring& content, const std::wstring& text)
	{
		return style_element(content, attribute_before(content, L"<text:p", L"text:style-name", text));
	}

	bool breaks_before(const std::wstring& style, const std::wstring& kind)
	{
		return style.find(L"fo:break-before=\"" + kind + L"\"") != std::wstring::npos;
	}

	std::wstring convert_content(const std::wstring& fixture)
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(fixture);
		if (dir.empty())
			return L"";
		return read_part(dir, L"content.xml");
	}
}

// <w:r><w:br w:type="column"/><w:t>SECOND</w:t></w:r>: the paragraph SECOND starts in the next column.
TEST(DocxToOdtColumnBreak, BreakBeforeTextStartsTheParagraphInTheNextColumn)
{
	const std::wstring content = convert_content(L"ExampleFiles/column_breaks.docx");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(content));
	EXPECT_TRUE(breaks_before(paragraph_style(content, L"SECOND"), L"column"));
	EXPECT_FALSE(breaks_before(paragraph_style(content, L"FIRST"), L"column"));
	EXPECT_EQ(content.find(L"<text:line-break"), std::wstring::npos);
}

// <w:r><w:t>THIRD</w:t><w:br w:type="column"/></w:r>: the next paragraph (FOURTH, with paragraph properties) starts in
// the next column, THIRD does not; the same for FIFTH and SIXTH, a paragraph without paragraph properties.
TEST(DocxToOdtColumnBreak, BreakAfterTextStartsTheNextParagraphInTheNextColumn)
{
	const std::wstring content = convert_content(L"ExampleFiles/column_breaks.docx");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_FALSE(breaks_before(paragraph_style(content, L"THIRD"), L"column"));
	const std::wstring fourth = paragraph_style(content, L"FOURTH");
	EXPECT_TRUE(breaks_before(fourth, L"column"));
	EXPECT_NE(fourth.find(L"fo:text-align=\"center\""), std::wstring::npos);
	EXPECT_FALSE(breaks_before(paragraph_style(content, L"FIFTH"), L"column"));
	EXPECT_TRUE(breaks_before(paragraph_style(content, L"SIXTH"), L"column"));
}

// <w:r><w:t>BEFORE</w:t><w:br w:type="page"/></w:r>: the next paragraph AFTER starts on a new page.
TEST(DocxToOdtColumnBreak, PageBreakAfterTextStartsTheNextParagraphOnANewPage)
{
	const std::wstring content = convert_content(L"ExampleFiles/page_break_after_text.docx");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_FALSE(breaks_before(paragraph_style(content, L"BEFORE"), L"page"));
	EXPECT_TRUE(breaks_before(paragraph_style(content, L"AFTER"), L"page"));
}
