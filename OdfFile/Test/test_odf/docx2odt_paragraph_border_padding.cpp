// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: the distance between a paragraph border and the text (w:space, in points) is kept
// as fo:padding on the same side, in paragraph styles and on paragraphs. A side without a border
// line gets no padding.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	struct Converted
	{
		std::wstring content;
		std::wstring styles;
	};

	Converted convert_fixture()
	{
		Converted converted;
		const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/paragraph_border_padding.docx");
		if (dir.empty())
			return converted;
		const std::wstring content = read_part(dir, L"content.xml");
		const std::wstring styles = read_part(dir, L"styles.xml");
		if (is_well_formed(content) && is_well_formed(styles))
		{
			converted.content = content;
			converted.styles = styles;
		}
		return converted;
	}

	// All tests read the same conversion; it runs once.
	const Converted& fixture()
	{
		static const Converted converted = convert_fixture();
		return converted;
	}

	// The element that starts with the first "<tag" whose start tag contains needle, or "".
	std::wstring element_with(const std::wstring& xml, const std::wstring& tag, const std::wstring& needle)
	{
		const std::wstring open = L"<" + tag + L" ";
		const std::wstring close = L"</" + tag + L">";
		for (size_t begin = xml.find(open); begin != std::wstring::npos; begin = xml.find(open, begin + 1))
		{
			const size_t tag_end = xml.find(L'>', begin);
			if (tag_end == std::wstring::npos)
				return L"";
			if (xml.substr(begin, tag_end - begin).find(needle) == std::wstring::npos)
				continue;
			if (xml[tag_end - 1] == L'/')
				return xml.substr(begin, tag_end + 1 - begin);
			const size_t end = xml.find(close, tag_end);
			return end == std::wstring::npos ? L"" : xml.substr(begin, end + close.size() - begin);
		}
		return L"";
	}

	// The automatic paragraph style of the paragraph that holds text, or "".
	std::wstring paragraph_style(const std::wstring& content, const std::wstring& text)
	{
		const size_t at = content.find(text);
		if (at == std::wstring::npos)
			return L"";
		const size_t p = content.rfind(L"<text:p ", at);
		const std::wstring attr = L"text:style-name=\"";
		const size_t name = p == std::wstring::npos ? std::wstring::npos : content.find(attr, p);
		if (name == std::wstring::npos || name > at)
			return L"";
		const size_t name_end = content.find(L'"', name + attr.size());
		const std::wstring style_name = content.substr(name + attr.size(), name_end - name - attr.size());
		return element_with(content, L"style:style", L"style:name=\"" + style_name + L"\"");
	}

	bool has(const std::wstring& xml, const std::wstring& attribute)
	{
		return xml.find(attribute) != std::wstring::npos;
	}
}

TEST(DocxToOdt, ParagraphBorderSpaceBecomesPaddingOnEverySide)
{
	const Converted& odt = fixture();
	ASSERT_FALSE(odt.content.empty()) << "conversion failed";

	const std::wstring style = paragraph_style(odt.content, L">BOXED<");
	ASSERT_FALSE(style.empty()) << "style of paragraph BOXED not found";
	// 4 pt
	EXPECT_TRUE(has(style, L"fo:padding-top=\"0.1411cm\"")) << style;
	EXPECT_TRUE(has(style, L"fo:padding-bottom=\"0.1411cm\"")) << style;
	EXPECT_TRUE(has(style, L"fo:padding-left=\"0.1411cm\"")) << style;
	EXPECT_TRUE(has(style, L"fo:padding-right=\"0.1411cm\"")) << style;
}

TEST(DocxToOdt, ParagraphStyleBorderSpaceBecomesPadding)
{
	const Converted& odt = fixture();
	ASSERT_FALSE(odt.styles.empty()) << "conversion failed";

	const std::wstring style = element_with(odt.styles, L"style:style", L"style:display-name=\"Rule Below\"");
	ASSERT_FALSE(style.empty()) << "style Rule Below not found";
	EXPECT_TRUE(has(style, L"fo:padding-bottom=\"0.1411cm\"")) << style;
	EXPECT_FALSE(has(style, L"fo:padding-top")) << style;
}

TEST(DocxToOdt, ParagraphBorderSpaceWithoutLineGivesNoPadding)
{
	const Converted& odt = fixture();
	ASSERT_FALSE(odt.content.empty()) << "conversion failed";

	const std::wstring style = paragraph_style(odt.content, L">NO-LINE<");
	ASSERT_FALSE(style.empty()) << "style of paragraph NO-LINE not found";
	// 1 pt
	EXPECT_TRUE(has(style, L"fo:padding-bottom=\"0.03528cm\"")) << style;
	EXPECT_FALSE(has(style, L"fo:padding-top")) << style;
}

TEST(DocxToOdt, ParagraphWithoutBorderGetsNoPadding)
{
	const Converted& odt = fixture();
	ASSERT_FALSE(odt.content.empty()) << "conversion failed";

	EXPECT_FALSE(has(paragraph_style(odt.content, L">PLAIN<"), L"fo:padding"));
}
