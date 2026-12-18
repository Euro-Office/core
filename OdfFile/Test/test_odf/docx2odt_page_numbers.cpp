// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: w:pgNumType of a section. The format goes to the page layout of its master page
// (style:num-format), a restart to the paragraph that starts the section (style:page-number).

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

	// The start tags of all elements "name" in xml.
	std::vector<std::wstring> start_tags(const std::wstring& xml, const std::wstring& name)
	{
		std::vector<std::wstring> tags;
		for (size_t start = xml.find(L"<" + name + L" "); start != std::wstring::npos;
			 start = xml.find(L"<" + name + L" ", start + 1))
		{
			const size_t gt = xml.find(L'>', start);
			if (gt == std::wstring::npos)
				break;
			tags.push_back(xml.substr(start, gt + 1 - start));
		}
		return tags;
	}

	// The automatic paragraph style that names a master page, with its paragraph properties: one element.
	std::vector<std::wstring> styles_naming_master_pages(const std::wstring& content)
	{
		std::vector<std::wstring> styles;
		for (size_t start = content.find(L"<style:style "); start != std::wstring::npos;
			 start = content.find(L"<style:style ", start + 1))
		{
			const size_t end = content.find(L"</style:style>", start);
			const std::wstring style = content.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
			if (!attribute(style.substr(0, style.find(L'>')), L"style:master-page-name").empty())
				styles.push_back(style);
		}
		return styles;
	}
}

// Four sections: lowerRoman from 1, decimal from 1, a restart at 10, upperLetter.
TEST(DocxToOdtPageNumbers, FormatsAndRestarts)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/page_number_restarts.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring styles = read_part(dir, L"styles.xml");
	const std::wstring content = read_part(dir, L"content.xml");

	const std::vector<std::wstring> starts = styles_naming_master_pages(content);
	ASSERT_EQ(starts.size(), 4u) << content;

	std::vector<std::wstring> restarts, formats;
	const std::vector<std::wstring> masters = start_tags(styles, L"style:master-page");
	const std::vector<std::wstring> layouts = start_tags(styles, L"style:page-layout-properties");
	const std::vector<std::wstring> layout_names = start_tags(styles, L"style:page-layout");
	for (const std::wstring& style : starts)
	{
		const std::wstring props = style.find(L"<style:paragraph-properties") == std::wstring::npos ? L"" :
			style.substr(style.find(L"<style:paragraph-properties"));
		restarts.push_back(attribute(props.substr(0, props.find(L'>')), L"style:page-number"));

		const std::wstring master = attribute(style.substr(0, style.find(L'>')), L"style:master-page-name");
		std::wstring format = L"(no master page)";
		for (const std::wstring& m : masters)
		{
			if (attribute(m, L"style:name") != master)
				continue;
			for (size_t i = 0; i < layout_names.size() && i < layouts.size(); i++)
				if (attribute(layout_names[i], L"style:name") == attribute(m, L"style:page-layout-name"))
					format = attribute(layouts[i], L"style:num-format");
		}
		formats.push_back(format);
	}
	EXPECT_EQ(restarts[0], L"1");
	EXPECT_EQ(restarts[1], L"1");
	EXPECT_EQ(restarts[2], L"10");
	EXPECT_EQ(restarts[3], L"");

	EXPECT_EQ(formats[0], L"i");
	EXPECT_EQ(formats[1], L"");
	EXPECT_EQ(formats[2], L"");
	EXPECT_EQ(formats[3], L"A");
}
