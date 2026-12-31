// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: an empty paragraph is as high as its paragraph mark (w:pPr/w:rPr), so the mark's properties must win
// over those of the paragraph style in the paragraph's automatic style.

#include "gtest/gtest.h"

#include "common.h"

#include <string>
#include <vector>

namespace
{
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

	// The value of `attribute` in `element`, "-" if it has none.
	std::wstring attribute_value(const std::wstring& element, const std::wstring& attribute)
	{
		const std::wstring key = attribute + L"=\"";
		const size_t found = element.find(key);
		if (found == std::wstring::npos)
			return L"-";
		const size_t begin = found + key.size();
		return element.substr(begin, element.find(L'"', begin) - begin);
	}

	// The style elements of the body's paragraphs, in document order.
	std::vector<std::wstring> paragraph_styles(const std::wstring& content)
	{
		std::vector<std::wstring> styles;
		const size_t body = content.find(L"<office:text");
		for (size_t at = content.find(L"<text:p ", body); body != std::wstring::npos && at != std::wstring::npos;
			 at = content.find(L"<text:p ", at + 1))
		{
			const std::wstring tag = content.substr(at, content.find(L'>', at) - at);
			styles.push_back(style_element(content, attribute_value(tag, L"text:style-name")));
		}
		return styles;
	}
}

// Paragraph style Big is 22.5 pt and not bold. The first two paragraphs are empty (the second holds only a bookmark),
// their marks are 10 pt (the first also bold) and win over the style; the third has text, its mark does not size it.
TEST(DocxToOdt, EmptyParagraphKeepsItsMarkProperties)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/empty_paragraph_mark.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_TRUE(is_well_formed(content));

	const std::vector<std::wstring> styles = paragraph_styles(content);
	ASSERT_EQ(styles.size(), 3u);

	EXPECT_EQ(attribute_value(styles[0], L"fo:font-size"), L"10pt");
	EXPECT_EQ(attribute_value(styles[0], L"fo:font-weight"), L"bold");
	EXPECT_EQ(attribute_value(styles[1], L"fo:font-size"), L"10pt");
	EXPECT_NE(attribute_value(styles[2], L"fo:font-size"), L"10pt");
}

// A paragraph that holds only drawings has no text either: it is as high as its mark. Paragraph style Big is 22.5 pt
// and not bold. The first paragraph holds only an anchored DrawingML shape (mark bold, 10 pt), the second only a VML
// rectangle (mark 10 pt); the third holds a shape and text, its mark does not size it. The fourth holds only a run with
// run properties, the sixth only alternate content with a shape and a VML fallback: both take their 10 pt marks. The
// fifth holds only an emoji as Word writes it (alternate content with the text as the fallback): that is text, its
// mark does not size it.
TEST(DocxToOdt, DrawingOnlyParagraphKeepsItsMarkProperties)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/drawing_paragraph_mark.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_TRUE(is_well_formed(content));

	const std::vector<std::wstring> styles = paragraph_styles(content);
	ASSERT_EQ(styles.size(), 6u);

	EXPECT_EQ(attribute_value(styles[0], L"fo:font-size"), L"10pt");
	EXPECT_EQ(attribute_value(styles[0], L"fo:font-weight"), L"bold");
	EXPECT_EQ(attribute_value(styles[1], L"fo:font-size"), L"10pt");
	EXPECT_NE(attribute_value(styles[2], L"fo:font-size"), L"10pt");
	EXPECT_EQ(attribute_value(styles[3], L"fo:font-size"), L"10pt");
	EXPECT_NE(attribute_value(styles[4], L"fo:font-size"), L"10pt");
	EXPECT_EQ(attribute_value(styles[5], L"fo:font-size"), L"10pt");
}
