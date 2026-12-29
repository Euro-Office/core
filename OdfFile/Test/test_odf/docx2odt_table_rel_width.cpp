// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT conversion of a percentage table width (w:tblW w:type="pct"):
// the table style gets style:rel-width next to style:width. The ODT reader
// turns style:rel-width into a pct width, and saving an ODT goes through
// this writer, so without it every save dropped the relative width.

#include "gtest/gtest.h"

#include "common.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
std::wstring attribute(const std::wstring& xml, size_t from, size_t to, const std::wstring& name)
{
	const std::wstring key = name + L"=\"";
	const size_t at = xml.find(key, from);
	if (at == std::wstring::npos || at >= to)
		return L"";
	const size_t start = at + key.size();
	const size_t end = xml.find(L'"', start);
	return end == std::wstring::npos ? L"" : xml.substr(start, end - start);
}

// Value of one property in the automatic style with this name ("" if unset).
std::wstring style_property(const std::wstring& xml, const std::wstring& style, const std::wstring& property)
{
	for (size_t at = xml.find(L"<style:style "); at != std::wstring::npos; at = xml.find(L"<style:style ", at + 1))
	{
		if (attribute(xml, at, xml.find(L'>', at), L"style:name") != style)
			continue;
		// A style ends at its end tag, or at the next style when it is an empty element.
		const size_t next = xml.find(L"<style:style ", at + 1);
		const size_t end = std::min(xml.find(L"</style:style>", at), next == std::wstring::npos ? xml.size() : next);
		return attribute(xml, at, end, property);
	}
	return L"";
}

class DocxToOdtTableRelWidth : public ::testing::Test
{
protected:
	void SetUp() override
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/table_rel_width.docx");
		ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
		content = read_part(dir, L"content.xml");
		ASSERT_FALSE(content.empty()) << "content.xml is missing";
		for (size_t at = content.find(L"<table:table "); at != std::wstring::npos; at = content.find(L"<table:table ", at + 1))
			styles.push_back(attribute(content, at, content.find(L'>', at), L"table:style-name"));
		ASSERT_EQ(styles.size(), 6u) << "expected six tables";
	}

	std::wstring content;
	std::vector<std::wstring> styles;
};

// w:w="5000": fiftieths of a percent.
TEST_F(DocxToOdtTableRelWidth, FiftiethsBecomeRelWidth)
{
	EXPECT_EQ(style_property(content, styles[0], L"style:rel-width"), L"100%");
}

// w:w="50%": the percent-sign form.
TEST_F(DocxToOdtTableRelWidth, PercentBecomesRelWidth)
{
	EXPECT_EQ(style_property(content, styles[1], L"style:rel-width"), L"50%");
}

// ODF consumers need the absolute width too; a twips width stays absolute only.
TEST_F(DocxToOdtTableRelWidth, AbsoluteWidthStays)
{
	for (const std::wstring& style : styles)
		EXPECT_EQ(style_property(content, style, L"style:width"), L"10.58cm") << style;
	EXPECT_EQ(style_property(content, styles[2], L"style:rel-width"), L"");
}

// w:w="99999999" is far above 100 %: written as 100 %, not in exponent notation.
TEST_F(DocxToOdtTableRelWidth, HugePercentIsClamped)
{
	EXPECT_EQ(style_property(content, styles[3], L"style:rel-width"), L"100%");
}

// The table style has a pct width; the table's own twips width replaces it.
TEST_F(DocxToOdtTableRelWidth, OwnWidthReplacesStyleRelWidth)
{
	EXPECT_EQ(style_property(content, styles[4], L"style:rel-width"), L"");
}

// Without a width of its own the table keeps its table style's pct width.
TEST_F(DocxToOdtTableRelWidth, StyleRelWidthIsInherited)
{
	EXPECT_EQ(style_property(content, styles[5], L"style:rel-width"), L"100%");
}
} // namespace
