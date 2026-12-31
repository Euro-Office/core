// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: a section with a different first page or different even pages
// gets an empty header (footer) for each page type it does not define, so that
// page does not show the header (footer) of another type. A section without
// any header (footer) gets none: in ODT an empty header still takes the height
// of its paragraph and moves the text of every page down.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// The office:master-styles element of styles.xml, or "" if there is none.
	std::wstring master_styles(const std::wstring& styles)
	{
		const size_t begin = styles.find(L"<office:master-styles");
		const size_t end = styles.find(L"</office:master-styles>");
		if (begin == std::wstring::npos || end == std::wstring::npos || end < begin)
			return L"";
		return styles.substr(begin, end - begin);
	}

	// The first element <name ...>...</name> (or <name .../>) in xml, or "" if there is none.
	// <style:header-first> is not a <style:header>.
	std::wstring element(const std::wstring& xml, const std::wstring& name)
	{
		const std::wstring open = L"<" + name;
		size_t begin = xml.find(open);
		while (begin != std::wstring::npos && begin + open.size() < xml.size()
			   && std::wstring(L" />").find(xml[begin + open.size()]) == std::wstring::npos)
			begin = xml.find(open, begin + 1);
		if (begin == std::wstring::npos || begin + open.size() >= xml.size())
			return L"";
		const size_t tag_end = xml.find(L'>', begin);
		if (tag_end == std::wstring::npos)
			return L"";
		if (xml[tag_end - 1] == L'/')
			return xml.substr(begin, tag_end + 1 - begin);
		const std::wstring close = L"</" + name + L">";
		const size_t end = xml.find(close, tag_end);
		return end == std::wstring::npos ? L"" : xml.substr(begin, end + close.size() - begin);
	}

	std::wstring converted_master_styles(const std::wstring& file)
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(file);
		if (dir.empty())
			return L"";
		const std::wstring styles = read_part(dir, L"styles.xml");
		if (!is_well_formed(styles))
			return L"";
		return master_styles(styles);
	}
}

// Title page, a default and a first-page footer, no header at all.
TEST(DocxToOdt, TitlePageWithFootersOnlyGetsNoHeader)
{
	const std::wstring masters = converted_master_styles(L"ExampleFiles/section_title_page_footer_only.docx");
	ASSERT_FALSE(masters.empty()) << "conversion failed or styles.xml has no master styles";

	EXPECT_EQ(masters.find(L"<style:header"), std::wstring::npos) << "an empty header was added";
	EXPECT_NE(element(masters, L"style:footer-first").find(L"FOOTER-FIRST"), std::wstring::npos);
	EXPECT_NE(element(masters, L"style:footer").find(L"FOOTER-DEFAULT"), std::wstring::npos);
}

// Different even pages, a default and an even-page footer, no header at all.
TEST(DocxToOdt, EvenAndOddFootersOnlyGetNoHeader)
{
	const std::wstring masters = converted_master_styles(L"ExampleFiles/section_even_odd_footer_only.docx");
	ASSERT_FALSE(masters.empty()) << "conversion failed or styles.xml has no master styles";

	EXPECT_EQ(masters.find(L"<style:header"), std::wstring::npos) << "an empty header was added";
	EXPECT_NE(element(masters, L"style:footer-left").find(L"FOOTER-EVEN"), std::wstring::npos);
	EXPECT_NE(element(masters, L"style:footer").find(L"FOOTER-DEFAULT"), std::wstring::npos);
}

// Title page, a default and a first-page header, no footer at all.
TEST(DocxToOdt, TitlePageWithHeadersOnlyGetsNoFooter)
{
	const std::wstring masters = converted_master_styles(L"ExampleFiles/section_title_page_header_only.docx");
	ASSERT_FALSE(masters.empty()) << "conversion failed or styles.xml has no master styles";

	EXPECT_EQ(masters.find(L"<style:footer"), std::wstring::npos) << "an empty footer was added";
	EXPECT_NE(element(masters, L"style:header-first").find(L"HEADER-FIRST"), std::wstring::npos);
	EXPECT_NE(element(masters, L"style:header").find(L"HEADER-DEFAULT"), std::wstring::npos);
}

// Title page and only a default header: the first page still gets an empty
// header of its own, so it does not show the default one.
TEST(DocxToOdt, TitlePageKeepsAnEmptyFirstPageHeader)
{
	const std::wstring masters = converted_master_styles(L"ExampleFiles/section_title_page_default_header_only.docx");
	ASSERT_FALSE(masters.empty()) << "conversion failed or styles.xml has no master styles";

	const std::wstring first = element(masters, L"style:header-first");
	EXPECT_FALSE(first.empty()) << "the first page has no header of its own";
	EXPECT_EQ(first.find(L"HEADER-DEFAULT"), std::wstring::npos);
	EXPECT_NE(element(masters, L"style:header").find(L"HEADER-DEFAULT"), std::wstring::npos);
}

// Two sections: the second one has a title page and no references of its own,
// so it inherits the first one's default header. Its master page keeps that
// header, the first page gets an empty one, and no empty footer is added.
TEST(DocxToOdt, InheritedHeaderWithTitlePageGetsNoFooter)
{
	const std::wstring masters = converted_master_styles(L"ExampleFiles/sections_inherited_header_title_page.docx");
	ASSERT_FALSE(masters.empty()) << "conversion failed or styles.xml has no master styles";

	EXPECT_EQ(masters.find(L"<style:footer"), std::wstring::npos) << "an empty footer was added";
	const std::wstring first = element(masters, L"style:header-first");
	EXPECT_FALSE(first.empty()) << "the title page has no header of its own";
	EXPECT_EQ(first.find(L"HEADER-DEFAULT"), std::wstring::npos);
	EXPECT_NE(element(masters, L"style:header").find(L"HEADER-DEFAULT"), std::wstring::npos);
}

// The same with an inherited default footer: no empty header is added, the
// first page gets an empty footer of its own.
TEST(DocxToOdt, InheritedFooterWithTitlePageGetsNoHeader)
{
	const std::wstring masters = converted_master_styles(L"ExampleFiles/sections_inherited_footer_title_page.docx");
	ASSERT_FALSE(masters.empty()) << "conversion failed or styles.xml has no master styles";

	EXPECT_EQ(masters.find(L"<style:header"), std::wstring::npos) << "an empty header was added";
	const std::wstring first = element(masters, L"style:footer-first");
	EXPECT_FALSE(first.empty()) << "the title page has no footer of its own";
	EXPECT_EQ(first.find(L"FOOTER-DEFAULT"), std::wstring::npos);
	EXPECT_NE(element(masters, L"style:footer").find(L"FOOTER-DEFAULT"), std::wstring::npos);
}
