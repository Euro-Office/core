// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// PPTX -> ODP: the tile size of a repeated picture fill (a:tile sx/sy) is written as
// draw:fill-image-width/height in the size of one tile.

#include "gtest/gtest.h"

#include "common.h"

#include <string>
#include <vector>

namespace
{
	// Length of an ODF length attribute value in inches, or -1 if the unit is unknown.
	double to_inch(const std::wstring& value)
	{
		size_t pos = 0;
		const double number = std::stod(value, &pos);
		const std::wstring unit = value.substr(pos);
		if (unit == L"in" || unit == L"inch") return number;
		if (unit == L"cm") return number / 2.54;
		if (unit == L"mm") return number / 25.4;
		if (unit == L"pt") return number / 72.;
		return -1;
	}

	// The values of one attribute in every start tag with draw:fill="bitmap" (of one element name if given).
	std::vector<std::wstring> bitmap_fill_values(const std::wstring& xml, const std::wstring& attribute,
												 const std::wstring& element = L"")
	{
		std::vector<std::wstring> values;
		const std::wstring key = attribute + L"=\"";
		for (size_t fill = xml.find(L"draw:fill=\"bitmap\""); fill != std::wstring::npos;
			 fill = xml.find(L"draw:fill=\"bitmap\"", fill + 1))
		{
			const size_t begin = xml.rfind(L'<', fill);
			const size_t end = xml.find(L'>', fill);
			const std::wstring tag = xml.substr(begin, end - begin);
			if (!element.empty() && tag.compare(1, element.size() + 1, element + L" ") != 0) continue;
			const size_t at = tag.find(key);
			if (at == std::wstring::npos) continue;
			const size_t value = at + key.size();
			values.push_back(tag.substr(value, tag.find(L'"', value) - value));
		}
		return values;
	}
}

// Slide background and shape: a 96 x 96 pixel picture tiled at 50 % is 0.5 inch per tile.
TEST(PptxToOdp, BitmapTileSizeIsOneTile)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/bitmap_tile_size.pptx");
	ASSERT_FALSE(dir.empty()) << "PPTX -> ODP conversion failed";

	const std::wstring xml = read_part(dir, L"styles.xml") + read_part(dir, L"content.xml");
	ASSERT_FALSE(xml.empty()) << "styles.xml and content.xml are missing";

	const std::vector<std::wstring> widths = bitmap_fill_values(xml, L"draw:fill-image-width");
	const std::vector<std::wstring> heights = bitmap_fill_values(xml, L"draw:fill-image-height");
	ASSERT_GE(widths.size(), 2u) << "expected the background and the shape fill";
	ASSERT_EQ(widths.size(), heights.size());
	EXPECT_GE(bitmap_fill_values(xml, L"draw:fill-image-width", L"style:drawing-page-properties").size(), 1u)
		<< "no tiled slide background";
	EXPECT_GE(bitmap_fill_values(xml, L"draw:fill-image-width", L"style:graphic-properties").size(), 1u)
		<< "no tiled shape fill";

	for (const std::wstring& value : widths)
		EXPECT_NEAR(to_inch(value), 0.5, 0.01) << std::string(value.begin(), value.end());
	for (const std::wstring& value : heights)
		EXPECT_NEAR(to_inch(value), 0.5, 0.01) << std::string(value.begin(), value.end());
}
