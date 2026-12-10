// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODP -> PPTX: presentation:background-objects-visible="false" on a slide's drawing page style hides
// the shapes of its master page, as in LibreOffice. It becomes showMasterSp="0" on the slide.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// The master page has a shape. Slides: 1 background-objects-visible="false", 2 no attribute,
	// 3 background-objects-visible="true".
	std::wstring slide_xml(int slide)
	{
		static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/background_objects_visible.odp");
		if (dir.empty())
			return std::wstring();
		return read_part(dir, L"ppt/slides/slide" + std::to_wstring(slide) + L".xml");
	}

	// p:sld/@showMasterSp, "(none)" if the attribute is missing.
	std::wstring show_master_shapes(const std::wstring& slide)
	{
		const size_t tag = slide.find(L"<p:sld ");
		if (tag == std::wstring::npos)
			return L"(no p:sld)";
		const std::wstring key = L" showMasterSp=\"";
		const size_t pos = slide.find(key, tag);
		if (pos == std::wstring::npos || pos > slide.find(L">", tag))
			return L"(none)";
		const size_t value = pos + key.size();
		return slide.substr(value, slide.find(L"\"", value) - value);
	}
}

TEST(OdpToPptxBackgroundObjects, HiddenMasterShapes)
{
	const std::wstring slide = slide_xml(1);
	ASSERT_FALSE(slide.empty()) << "ODP -> PPTX conversion failed";
	EXPECT_TRUE(is_well_formed(slide));
	const std::wstring value = show_master_shapes(slide);
	EXPECT_TRUE(value == L"0" || value == L"false") << value;
}

TEST(OdpToPptxBackgroundObjects, ShownMasterShapes)
{
	for (int i = 2; i <= 3; i++)
	{
		const std::wstring slide = slide_xml(i);
		ASSERT_FALSE(slide.empty()) << "ODP -> PPTX conversion failed";
		EXPECT_TRUE(is_well_formed(slide)) << "slide " << i;
		EXPECT_EQ(show_master_shapes(slide), L"(none)") << "slide " << i;
	}
}
