// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: an odd (even) page section starts on a right (left) page. As in LibreOffice's DOCX import, a copy of
// its master page for right (left) pages only (style:page-usage) takes its first page and hands over to the master
// page of the section (style:next-style-name). The copy has the first-page header of a title page; the master page
// after it, whose pages are never the first of the section, has none.

#include "gtest/gtest.h"

#include "common.h"

#include <string>
#include <vector>

namespace
{
	std::wstring attribute(const std::wstring& tag, const std::wstring& name)
	{
		const std::wstring key = L" " + name + L"=\"";
		const size_t start = tag.find(key);
		if (start == std::wstring::npos)
			return L"";
		const size_t end = tag.find(L'"', start + key.size());
		return end == std::wstring::npos ? L"" : tag.substr(start + key.size(), end - start - key.size());
	}

	// The master page element named name, up to its end, or "".
	std::wstring master_page(const std::wstring& styles, const std::wstring& name)
	{
		const size_t at = styles.find(L"<style:master-page style:name=\"" + name + L"\"");
		if (at == std::wstring::npos)
			return L"";
		const size_t gt = styles.find(L'>', at);
		if (styles[gt - 1] == L'/')
			return styles.substr(at, gt + 1 - at);
		return styles.substr(at, styles.find(L"</style:master-page>", at) - at);
	}

	// style:page-usage of the page layout named name.
	std::wstring page_usage(const std::wstring& styles, const std::wstring& name)
	{
		const size_t at = styles.find(L"<style:page-layout style:name=\"" + name + L"\"");
		return at == std::wstring::npos ? L"(none)" : attribute(styles.substr(at, styles.find(L'>', at) - at), L"style:page-usage");
	}

	// The master page named by the paragraph style of the paragraph with the text.
	std::wstring master_page_of(const std::wstring& content, const std::wstring& text)
	{
		const size_t para = content.rfind(L"<text:p ", content.find(L">" + text + L"<"));
		const std::wstring style = attribute(content.substr(para, content.find(L'>', para) - para), L"text:style-name");
		const size_t at = content.find(L"style:name=\"" + style + L"\"");
		const size_t start = content.rfind(L"<style:style ", at);
		return attribute(content.substr(start, content.find(L'>', start) - start), L"style:master-page-name");
	}
}

TEST(DocxToOdtOddEvenSections, FirstPageCopyForRightAndLeftPages)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/odd_even_sections.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring styles = read_part(dir, L"styles.xml");
	const std::wstring content = read_part(dir, L"content.xml");

	// the odd page section
	const std::wstring odd = master_page(styles, master_page_of(content, L"ODD-SECTION"));
	ASSERT_FALSE(odd.empty()) << content;
	EXPECT_EQ(page_usage(styles, attribute(odd, L"style:page-layout-name")), L"right");
	EXPECT_NE(odd.find(L"HDR-ODD-FIRST"), std::wstring::npos);
	const std::wstring odd_next = master_page(styles, attribute(odd, L"style:next-style-name"));
	ASSERT_FALSE(odd_next.empty()) << styles.substr(styles.find(L"<office:master-styles"));
	EXPECT_EQ(page_usage(styles, attribute(odd_next, L"style:page-layout-name")), L"");
	EXPECT_NE(odd_next.find(L"HDR-ODD"), std::wstring::npos);
	EXPECT_EQ(odd_next.find(L"HDR-ODD-FIRST"), std::wstring::npos);

	// the even page section
	const std::wstring even = master_page(styles, master_page_of(content, L"EVEN-SECTION"));
	ASSERT_FALSE(even.empty()) << content;
	EXPECT_EQ(page_usage(styles, attribute(even, L"style:page-layout-name")), L"left");
	EXPECT_FALSE(attribute(even, L"style:next-style-name").empty());

	// the first section starts the document on a right page anyway: no copy
	const std::wstring first = master_page(styles, master_page_of(content, L"FIRST-SECTION"));
	EXPECT_EQ(attribute(first, L"style:next-style-name"), L"");
}
