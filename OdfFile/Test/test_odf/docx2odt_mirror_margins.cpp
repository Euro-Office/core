// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: w:mirrorMargins in the settings mirrors the margins of every page, so every page layout gets
// style:page-usage="mirrored". The settings are converted before the sections, when no page layout exists yet.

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

	// style:page-usage of the page layout of each master page, in document order.
	std::vector<std::wstring> master_page_usages(const std::wstring& styles)
	{
		std::vector<std::wstring> usages;
		const std::vector<std::wstring> layouts = start_tags(styles, L"style:page-layout");
		for (const std::wstring& master : start_tags(styles, L"style:master-page"))
		{
			const std::wstring layout_name = attribute(master, L"style:page-layout-name");
			std::wstring usage = L"(no layout)";
			for (const std::wstring& layout : layouts)
				if (attribute(layout, L"style:name") == layout_name)
					usage = attribute(layout, L"style:page-usage");
			usages.push_back(usage);
		}
		return usages;
	}

	std::wstring styles_of(const std::wstring& docx)
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(docx);
		EXPECT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
		return dir.empty() ? L"" : read_part(dir, L"styles.xml");
	}
}

// Two sections with their own headers: the page layout of every master page is mirrored.
TEST(DocxToOdtMirrorMargins, EveryPageLayoutIsMirrored)
{
	const std::wstring styles = styles_of(L"ExampleFiles/mirror_margins.docx");
	ASSERT_FALSE(styles.empty()) << "styles.xml is missing";

	const std::vector<std::wstring> usages = master_page_usages(styles);
	ASSERT_GE(usages.size(), 2u) << styles.substr(0, 3000);
	for (size_t i = 0; i < usages.size(); i++)
		EXPECT_EQ(usages[i], L"mirrored") << "master page " << i;
}

// The same document without w:mirrorMargins: no page layout is mirrored.
TEST(DocxToOdtMirrorMargins, WithoutTheSettingNoPageLayoutIsMirrored)
{
	const std::wstring styles = styles_of(L"ExampleFiles/mirror_margins_off.docx");
	ASSERT_FALSE(styles.empty()) << "styles.xml is missing";

	EXPECT_EQ(styles.find(L"style:page-usage=\"mirrored\""), std::wstring::npos);
	EXPECT_GE(master_page_usages(styles).size(), 2u);
}
