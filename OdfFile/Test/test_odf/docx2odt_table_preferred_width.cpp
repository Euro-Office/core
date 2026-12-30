// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: a table with a fixed width of its own (w:tblW, twips) keeps that width as
// style:width, also when its grid columns add up to a different width. ODF readers fit the
// columns to style:width, so writing the column sum changed the table width.
//
// table_preferred_width.docx has three tables with two 4000-twip grid columns each (8000 twips
// in total) and w:tblW 7000, 9000 and 8000 twips.

#include "gtest/gtest.h"

#include "common.h"

#include <cstdlib>
#include <string>

namespace
{
	std::wstring convert_fixture()
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/table_preferred_width.docx");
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

	// style:width of the table style of the index-th table (from 0), or "".
	std::wstring width_of_table(const std::wstring& xml, int index)
	{
		size_t table = 0;
		for (size_t from = 0, i = 0; i <= (size_t)index; ++i, from = table + 1)
		{
			table = xml.find(L"<table:table ", from);
			if (table == std::wstring::npos)
				return L"";
		}
		const std::wstring style_name = attribute(xml, table, L"table:style-name");
		if (style_name.empty())
			return L"";
		const size_t style = xml.find(L"style:name=\"" + style_name + L"\"");
		if (style == std::wstring::npos)
			return L"";
		const size_t properties = xml.find(L"<style:table-properties ", style);
		const size_t style_end = xml.find(L"</style:style>", style);
		if (properties == std::wstring::npos || properties > style_end)
			return L"";
		return attribute(xml, properties, L"style:width");
	}

	// A length in cm ("8.82cm"), or -1 when the value is missing or in another unit.
	double centimetres(const std::wstring& value)
	{
		if (value.size() < 3 || value.compare(value.size() - 2, 2, L"cm") != 0)
			return -1;
		return std::wcstod(value.c_str(), nullptr);
	}

	const double twip_in_cm = 2.54 / 1440;
}

TEST(DocxToOdt, NarrowerTableWidthIsKept)
{
	ASSERT_FALSE(content().empty()) << "conversion failed";
	const std::wstring width = width_of_table(content(), 0);
	EXPECT_NEAR(centimetres(width), 7000 * twip_in_cm, 0.01) << "style:width " << width;
}

TEST(DocxToOdt, WiderTableWidthIsKept)
{
	ASSERT_FALSE(content().empty()) << "conversion failed";
	const std::wstring width = width_of_table(content(), 1);
	EXPECT_NEAR(centimetres(width), 9000 * twip_in_cm, 0.01) << "style:width " << width;
}

TEST(DocxToOdt, TableWidthEqualToTheColumnsStays)
{
	ASSERT_FALSE(content().empty()) << "conversion failed";
	const std::wstring width = width_of_table(content(), 2);
	EXPECT_NEAR(centimetres(width), 8000 * twip_in_cm, 0.01) << "style:width " << width;
}
