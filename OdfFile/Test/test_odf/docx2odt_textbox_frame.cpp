// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: a text box (here one holding a paragraph and a table, in a DOCX without a styles part; a second
// fixture adds a click hyperlink) is written as a draw:frame with a draw:text-box. Its automatic style must name the
// common graphic style "Frame" as parent, and styles.xml must define that style. LibreOffice reads a frame whose
// automatic style has no parent as a drawing object, and drawing text drops the table.
// A text box whose text has a gradient fill becomes WordArt (draw:custom-shape), a drawing object: its style must
// not name "Frame", or LibreOffice shows plain text instead of the Fontwork.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// The start tag of the first element that starts with the given text, or an empty string.
	std::wstring start_tag(const std::wstring& xml, const std::wstring& begin)
	{
		const size_t start = xml.find(begin);
		if (start == std::wstring::npos)
			return L"";
		const size_t end = xml.find(L'>', start);
		return end == std::wstring::npos ? L"" : xml.substr(start, end + 1 - start);
	}

	// The value of the given attribute in a start tag, or an empty string.
	std::wstring attribute(const std::wstring& tag, const std::wstring& name)
	{
		const std::wstring needle = L" " + name + L"=\"";
		const size_t value = tag.find(needle);
		if (value == std::wstring::npos)
			return L"";
		const size_t begin = value + needle.size();
		const size_t end = tag.find(L'"', begin);
		return end == std::wstring::npos ? L"" : tag.substr(begin, end - begin);
	}

	// The start tag of the graphic style with the given name, or an empty string.
	std::wstring graphic_style(const std::wstring& xml, const std::wstring& name)
	{
		const std::wstring needle = L" style:name=\"" + name + L"\"";
		for (size_t pos = xml.find(needle); pos != std::wstring::npos; pos = xml.find(needle, pos + 1))
		{
			const size_t start = xml.rfind(L"<style:style ", pos);
			if (start == std::wstring::npos || xml.find(L'>', start) < pos)
				continue;
			const std::wstring tag = start_tag(xml.substr(start), L"<style:style ");
			if (attribute(tag, L"style:family") == L"graphic")
				return tag;
		}
		return L"";
	}

	// The start tag of the draw:frame that holds the first draw:text-box, or an empty string.
	std::wstring text_box_frame(const std::wstring& xml)
	{
		const size_t box = xml.find(L"<draw:text-box");
		if (box == std::wstring::npos)
			return L"";
		const size_t frame = xml.rfind(L"<draw:frame ", box);
		return frame == std::wstring::npos ? L"" : start_tag(xml.substr(frame), L"<draw:frame ");
	}

	class DocxToOdtTextBoxFrame : public ::testing::Test
	{
	protected:
		static void SetUpTestSuite()
		{
			const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/textbox_with_table.docx");
			if (!dir.empty())
			{
				content = read_part(dir, L"content.xml");
				styles = read_part(dir, L"styles.xml");
			}
		}
		static std::wstring content;
		static std::wstring styles;
	};
	std::wstring DocxToOdtTextBoxFrame::content;
	std::wstring DocxToOdtTextBoxFrame::styles;

	// The same text box with a click hyperlink: the frame is written inside a draw:a.
	class DocxToOdtTextBoxFrameLink : public ::testing::Test
	{
	protected:
		static void SetUpTestSuite()
		{
			const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/textbox_with_link.docx");
			if (!dir.empty())
				content = read_part(dir, L"content.xml");
		}
		static std::wstring content;
	};
	std::wstring DocxToOdtTextBoxFrameLink::content;

	// A text box whose run has a w14:textFill gradient: written as WordArt.
	class DocxToOdtTextBoxWordArt : public ::testing::Test
	{
	protected:
		static void SetUpTestSuite()
		{
			const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/textbox_wordart.docx");
			if (!dir.empty())
				content = read_part(dir, L"content.xml");
		}
		static std::wstring content;
	};
	std::wstring DocxToOdtTextBoxWordArt::content;
}

TEST_F(DocxToOdtTextBoxFrame, TextBoxKeepsItsTable)
{
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(content));

	const size_t box = content.find(L"<draw:text-box");
	ASSERT_NE(box, std::wstring::npos) << "no text box written";
	const std::wstring inside = content.substr(box, content.find(L"</draw:text-box>", box) - box);
	EXPECT_NE(inside.find(L"Box text."), std::wstring::npos);
	EXPECT_NE(inside.find(L"<table:table "), std::wstring::npos);
	EXPECT_NE(inside.find(L"Cell D"), std::wstring::npos);
}

TEST_F(DocxToOdtTextBoxFrame, TextBoxStyleHasFrameParent)
{
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";

	const std::wstring frame = text_box_frame(content);
	ASSERT_FALSE(frame.empty()) << "no draw:frame around the text box";
	const std::wstring name = attribute(frame, L"draw:style-name");
	ASSERT_FALSE(name.empty()) << "the text box frame has no style";

	const std::wstring style = graphic_style(content, name);
	ASSERT_FALSE(style.empty()) << "no automatic graphic style for the text box frame";
	EXPECT_EQ(attribute(style, L"style:parent-style-name"), L"Frame");
}

TEST_F(DocxToOdtTextBoxFrame, FrameStyleIsDefined)
{
	ASSERT_FALSE(styles.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(styles));
	EXPECT_FALSE(graphic_style(styles, L"Frame").empty());
	EXPECT_FALSE(graphic_style(styles, L"Graphics").empty());
}

TEST_F(DocxToOdtTextBoxFrameLink, LinkedTextBoxStyleHasFrameParent)
{
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(content));

	const size_t link = content.find(L"<draw:a ");
	const size_t box = content.find(L"<draw:text-box");
	ASSERT_NE(link, std::wstring::npos) << "no draw:a for the hyperlink";
	ASSERT_NE(box, std::wstring::npos) << "no text box written";
	EXPECT_LT(link, box);

	const std::wstring frame = text_box_frame(content);
	ASSERT_FALSE(frame.empty()) << "no draw:frame around the text box";
	const std::wstring style = graphic_style(content, attribute(frame, L"draw:style-name"));
	ASSERT_FALSE(style.empty()) << "no automatic graphic style for the text box frame";
	EXPECT_EQ(attribute(style, L"style:parent-style-name"), L"Frame");
}

TEST_F(DocxToOdtTextBoxWordArt, WordArtStyleHasNoFrameParent)
{
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(content));

	const std::wstring shape = start_tag(content, L"<draw:custom-shape ");
	ASSERT_FALSE(shape.empty()) << "the text box with gradient text was not written as WordArt";
	EXPECT_NE(content.find(L"WordArt text"), std::wstring::npos);

	const std::wstring style = graphic_style(content, attribute(shape, L"draw:style-name"));
	ASSERT_FALSE(style.empty()) << "no automatic graphic style for the WordArt shape";
	EXPECT_EQ(attribute(style, L"style:parent-style-name"), L"");
}
