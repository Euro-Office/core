// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: w:mirrorMargins in settings.xml (inner and outer margins swap on even pages) is
// style:page-usage="mirrored" on every page layout. The settings are converted before the
// sections, so the page layouts that the sections create later must get it too.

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
		for (size_t start = xml.find(L"<" + name); start != std::wstring::npos; start = xml.find(L"<" + name, start + 1))
		{
			const wchar_t next = start + name.size() + 1 < xml.size() ? xml[start + name.size() + 1] : L'\0';
			if (next != L' ' && next != L'>' && next != L'/')
				continue; // a longer element name
			const size_t gt = xml.find(L'>', start);
			if (gt == std::wstring::npos)
				break;
			tags.push_back(xml.substr(start, gt + 1 - start));
		}
		return tags;
	}

	// The style:page-layout start tags and the styles.xml they come from.
	std::vector<std::wstring> page_layouts(const std::wstring& docx, std::wstring& styles)
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(docx);
		EXPECT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
		styles = read_part(dir, L"styles.xml");
		EXPECT_FALSE(styles.empty()) << "styles.xml is missing";
		EXPECT_TRUE(is_well_formed(styles));
		return start_tags(styles, L"style:page-layout");
	}
}

// Two sections with different margins (inner 2.0 cm / outer 1.0 cm, then 3.0 cm / 1.5 cm) and <w:mirrorMargins/>.
TEST(DocxToOdt, MirrorMarginsMirrorEveryPageLayout)
{
	std::wstring styles;
	const std::vector<std::wstring> layouts = page_layouts(L"ExampleFiles/mirror_margins.docx", styles);
	ASSERT_GE(layouts.size(), 2u) << "one page layout per section expected";
	for (const std::wstring& layout : layouts)
		EXPECT_EQ(attribute(layout, L"style:page-usage"), L"mirrored") << layout;

	// The margins stay as they are: in ODF the left margin of a mirrored page layout is the inner one.
	bool first = false, second = false;
	for (const std::wstring& props : start_tags(styles, L"style:page-layout-properties"))
	{
		const std::wstring left = attribute(props, L"fo:margin-left"), right = attribute(props, L"fo:margin-right");
		first = first || (left == L"2cm" && right == L"1cm");
		second = second || (left.compare(0, 4, L"3.00") == 0 && right.compare(0, 4, L"1.50") == 0);
	}
	EXPECT_TRUE(first) << "no page layout with the margins of section 1";
	EXPECT_TRUE(second) << "no page layout with the margins of section 2";
}

// The same document with <w:mirrorMargins w:val="0"/>: no page layout is mirrored.
TEST(DocxToOdt, MirrorMarginsOffMirrorsNoPageLayout)
{
	std::wstring styles;
	const std::vector<std::wstring> layouts = page_layouts(L"ExampleFiles/mirror_margins_off.docx", styles);
	ASSERT_GE(layouts.size(), 2u) << "one page layout per section expected";
	for (const std::wstring& layout : layouts)
		EXPECT_EQ(attribute(layout, L"style:page-usage"), L"") << layout;
}
