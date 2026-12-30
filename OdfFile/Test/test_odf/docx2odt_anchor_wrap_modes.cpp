// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: the text wrapping of an anchored drawing becomes the matching style:wrap.
// wrapTopAndBottom (no text beside the drawing) is "none"; wrapSquare keeps its side:
// left, right, bothSides ("parallel") and largest ("dynamic").
//
// anchor_wrap_modes.docx has five paragraphs, each with an anchored shape named after its
// wrap element.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	std::wstring convert_fixture()
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/anchor_wrap_modes.docx");
		if (dir.empty())
			return L"";
		const std::wstring content = read_part(dir, L"content.xml");
		return is_well_formed(content) ? content : L"";
	}

	// All tests read the same conversion; it runs once.
	const std::wstring& content()
	{
		static const std::wstring converted = convert_fixture();
		return converted;
	}

	// The value of attribute in the start tag that begins at begin, or "".
	std::wstring attribute(const std::wstring& xml, size_t begin, const std::wstring& name)
	{
		const size_t tag_end = xml.find(L'>', begin);
		const std::wstring key = L" " + name + L"=\"";
		const size_t at = xml.find(key, begin);
		if (tag_end == std::wstring::npos || at == std::wstring::npos || at > tag_end)
			return L"";
		const size_t value = at + key.size();
		return xml.substr(value, xml.find(L'"', value) - value);
	}

	// style:wrap of the graphic style of the drawing called name, or "".
	std::wstring wrap_of(const std::wstring& xml, const std::wstring& name)
	{
		const size_t shape = xml.find(L"draw:name=\"" + name + L"\"");
		if (shape == std::wstring::npos)
			return L"";
		const size_t shape_begin = xml.rfind(L"<draw:", shape);
		const std::wstring style_name = attribute(xml, shape_begin, L"draw:style-name");
		if (style_name.empty())
			return L"";
		const size_t style = xml.find(L"<style:style style:family=\"graphic\" style:name=\"" + style_name + L"\"");
		if (style == std::wstring::npos)
			return L"";
		const size_t properties = xml.find(L"<style:graphic-properties ", style);
		const size_t style_end = xml.find(L"</style:style>", style);
		if (properties == std::wstring::npos || properties > style_end)
			return L"";
		return attribute(xml, properties, L"style:wrap");
	}
}

TEST(DocxToOdt, WrapTopAndBottomBecomesWrapNone)
{
	ASSERT_FALSE(content().empty()) << "conversion failed";
	EXPECT_EQ(wrap_of(content(), L"WrapTopAndBottom"), L"none");
}

TEST(DocxToOdt, WrapSquareLeftKeepsTheLeftSide)
{
	ASSERT_FALSE(content().empty()) << "conversion failed";
	EXPECT_EQ(wrap_of(content(), L"WrapSquareLeft"), L"left");
}

TEST(DocxToOdt, WrapSquareRightKeepsTheRightSide)
{
	ASSERT_FALSE(content().empty()) << "conversion failed";
	EXPECT_EQ(wrap_of(content(), L"WrapSquareRight"), L"right");
}

TEST(DocxToOdt, WrapSquareBothSidesStaysParallel)
{
	ASSERT_FALSE(content().empty()) << "conversion failed";
	EXPECT_EQ(wrap_of(content(), L"WrapSquareBoth"), L"parallel");
}

TEST(DocxToOdt, WrapSquareLargestStaysDynamic)
{
	ASSERT_FALSE(content().empty()) << "conversion failed";
	EXPECT_EQ(wrap_of(content(), L"WrapSquareLargest"), L"dynamic");
}
