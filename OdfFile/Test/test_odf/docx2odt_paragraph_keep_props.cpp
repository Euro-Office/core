// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: the pagination settings of paragraphs and paragraph styles are kept.
// w:keepNext becomes fo:keep-with-next, w:keepLines fo:keep-together and w:widowControl
// fo:widows and fo:orphans (2 lines, or 0 when it is off), in styles, in the document
// defaults, in tables and on every paragraph of a section, not only on its first one. A drop
// cap paragraph is merged into the next paragraph and does not pass its settings on to it.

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
		const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/paragraph_keep_props.docx");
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

TEST(DocxToOdt, ParagraphStyleKeepsKeepWithNextAndKeepTogether)
{
	const Converted& odt = fixture();
	ASSERT_FALSE(odt.styles.empty()) << "conversion failed";

	const std::wstring style = element_with(odt.styles, L"style:style", L"style:display-name=\"Keep Heading\"");
	ASSERT_FALSE(style.empty()) << "style Keep Heading not found";
	EXPECT_TRUE(has(style, L"fo:keep-with-next=\"always\"")) << "style lost w:keepNext";
	EXPECT_TRUE(has(style, L"fo:keep-together=\"always\"")) << "style lost w:keepLines";
}

TEST(DocxToOdt, DefaultParagraphStyleKeepsWidowControl)
{
	const Converted& odt = fixture();
	ASSERT_FALSE(odt.styles.empty()) << "conversion failed";

	const std::wstring defaults = element_with(odt.styles, L"style:default-style", L"style:family=\"paragraph\"");
	ASSERT_FALSE(defaults.empty()) << "no default paragraph style";
	EXPECT_TRUE(has(defaults, L"fo:widows=\"2\"")) << "document defaults lost w:widowControl";
	EXPECT_TRUE(has(defaults, L"fo:orphans=\"2\"")) << "document defaults lost w:widowControl";
}

TEST(DocxToOdt, WidowControlOffGivesZeroWidowsAndOrphans)
{
	const Converted& odt = fixture();
	ASSERT_FALSE(odt.styles.empty()) << "conversion failed";

	const std::wstring style = element_with(odt.styles, L"style:style", L"style:display-name=\"No Widows\"");
	ASSERT_FALSE(style.empty()) << "style No Widows not found";
	EXPECT_TRUE(has(style, L"fo:widows=\"0\""));
	EXPECT_TRUE(has(style, L"fo:orphans=\"0\""));
}

// The second paragraph of the section: before, only a section's first paragraph kept w:keepNext.
TEST(DocxToOdt, ParagraphKeepsItsOwnKeepSettings)
{
	const Converted& odt = fixture();
	ASSERT_FALSE(odt.content.empty()) << "conversion failed";

	const std::wstring style = paragraph_style(odt.content, L"KEEP-DIRECT");
	ASSERT_FALSE(style.empty()) << "no paragraph style for KEEP-DIRECT";
	EXPECT_TRUE(has(style, L"fo:keep-with-next=\"always\""));
	EXPECT_TRUE(has(style, L"fo:keep-together=\"always\""));
}

TEST(DocxToOdt, ExplicitKeepOffOverridesTheStyle)
{
	const Converted& odt = fixture();
	ASSERT_FALSE(odt.content.empty()) << "conversion failed";

	const std::wstring style = paragraph_style(odt.content, L"KEEP-OFF");
	ASSERT_FALSE(style.empty()) << "no paragraph style for KEEP-OFF";
	EXPECT_TRUE(has(style, L"fo:keep-with-next=\"auto\""));
	EXPECT_TRUE(has(style, L"fo:keep-together=\"auto\""));
}

TEST(DocxToOdt, ParagraphInTableKeepsKeepWithNext)
{
	const Converted& odt = fixture();
	ASSERT_FALSE(odt.content.empty()) << "conversion failed";

	const std::wstring style = paragraph_style(odt.content, L"KEEP-CELL");
	ASSERT_FALSE(style.empty()) << "no paragraph style for KEEP-CELL";
	EXPECT_TRUE(has(style, L"fo:keep-with-next=\"always\""));
}

// Before, this was the only paragraph that kept w:keepNext.
TEST(DocxToOdt, FirstParagraphOfSectionKeepsKeepWithNext)
{
	const Converted& odt = fixture();
	ASSERT_FALSE(odt.content.empty()) << "conversion failed";

	const std::wstring style = paragraph_style(odt.content, L"KEEP-FIRST");
	ASSERT_FALSE(style.empty()) << "no paragraph style for KEEP-FIRST";
	EXPECT_TRUE(has(style, L"fo:keep-with-next=\"always\""));
}

TEST(DocxToOdt, ParagraphWidowControlOffGivesZeroWidowsAndOrphans)
{
	const Converted& odt = fixture();
	ASSERT_FALSE(odt.content.empty()) << "conversion failed";

	const std::wstring style = paragraph_style(odt.content, L"WIDOWS-OFF");
	ASSERT_FALSE(style.empty()) << "no paragraph style for WIDOWS-OFF";
	EXPECT_TRUE(has(style, L"fo:widows=\"0\""));
	EXPECT_TRUE(has(style, L"fo:orphans=\"0\""));
}

TEST(DocxToOdt, ParagraphInTableKeepsKeepTogether)
{
	const Converted& odt = fixture();
	ASSERT_FALSE(odt.content.empty()) << "conversion failed";

	const std::wstring style = paragraph_style(odt.content, L"KEEP-LINES-CELL");
	ASSERT_FALSE(style.empty()) << "no paragraph style for KEEP-LINES-CELL";
	EXPECT_TRUE(has(style, L"fo:keep-together=\"always\""));
}

// The drop cap paragraph "D" has w:keepNext; the paragraph it is merged into has no properties
// and must not keep with the table that follows.
TEST(DocxToOdt, DropCapKeepWithNextStaysOffTheMergedParagraph)
{
	const Converted& odt = fixture();
	ASSERT_FALSE(odt.content.empty()) << "conversion failed";

	const std::wstring style = paragraph_style(odt.content, L"ROPCAP-BODY");
	ASSERT_FALSE(style.empty()) << "no paragraph style for ROPCAP-BODY";
	ASSERT_TRUE(has(style, L"<style:drop-cap")) << "the drop cap was not merged into ROPCAP-BODY";
	EXPECT_FALSE(has(style, L"fo:keep-with-next=\"always\""));
}
