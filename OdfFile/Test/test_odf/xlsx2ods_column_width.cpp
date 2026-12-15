// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: column widths keep their size. An XLSX column width already
// includes the 5 pixel cell padding, so a column of 20 characters is exactly
// twice as wide as one of 10. Only baseColWidth counts characters without it.

#include "gtest/gtest.h"

#include "common.h"

#include <cwchar>
#include <string>
#include <vector>

namespace
{
	// The value of attribute name="..." inside tag, or an empty string.
	std::wstring attribute(const std::wstring& tag, const std::wstring& name)
	{
		const std::wstring key = L" " + name + L"=\"";
		const size_t pos = tag.find(key);
		if (pos == std::wstring::npos)
			return L"";
		const size_t start = pos + key.size();
		const size_t end = tag.find(L'"', start);
		return end == std::wstring::npos ? L"" : tag.substr(start, end - start);
	}

	// style:column-width of the table-column style named style_name in pixels
	// (96 per inch), or -1 when the style, the attribute or its cm unit is missing.
	double column_width_px(const std::wstring& content, const std::wstring& style_name)
	{
		size_t pos = 0;
		while ((pos = content.find(L"<style:style ", pos)) != std::wstring::npos)
		{
			const size_t tag_end = content.find(L'>', pos);
			if (tag_end == std::wstring::npos)
				return -1;
			const std::wstring tag = content.substr(pos, tag_end - pos);
			pos = tag_end;
			if (attribute(tag, L"style:name") != style_name || attribute(tag, L"style:family") != L"table-column")
				continue;
			const size_t props = content.find(L"<style:table-column-properties ", tag_end);
			const size_t style_end = content.find(L"</style:style>", tag_end);
			if (props == std::wstring::npos || style_end == std::wstring::npos || props > style_end)
				return -1;
			const size_t props_end = content.find(L'>', props);
			const std::wstring width = attribute(content.substr(props, props_end - props), L"style:column-width");
			if (width.size() < 3 || width.substr(width.size() - 2) != L"cm")
				return -1;
			return std::wcstod(width.c_str(), nullptr) / 2.54 * 96.;
		}
		return -1;
	}

	// Widths in pixels of the table-column elements of the first sheet, in order
	// (a repeated element counts once).
	std::vector<double> converted_column_widths(const std::wstring& fixture)
	{
		std::vector<double> result;
		const std::wstring dir = convert_ooxml_to_odf_dir(fixture);
		if (dir.empty())
			return result;
		const std::wstring content = read_part(dir, L"content.xml");
		if (!is_well_formed(content))
			return result;
		const size_t table_end = content.find(L"</table:table>");
		size_t pos = 0;
		while ((pos = content.find(L"<table:table-column ", pos)) != std::wstring::npos && pos < table_end)
		{
			const size_t tag_end = content.find(L'>', pos);
			if (tag_end == std::wstring::npos)
				break;
			result.push_back(column_width_px(content, attribute(content.substr(pos, tag_end - pos), L"table:style-name")));
			pos = tag_end;
		}
		return result;
	}
}

// Column A is 10 characters wide, column B 20, the sheet default (defaultColWidth)
// 20. The widths are whole pixels, so allow one pixel of rounding.
TEST(XlsxToOds, ColumnWidthKeepsItsPadding)
{
	const std::vector<double> widths = converted_column_widths(L"ExampleFiles/column_width_padding.xlsx");
	ASSERT_EQ(widths.size(), 3u) << "no well-formed content.xml with columns A, B and the default columns";
	ASSERT_GT(widths[0], 0.) << "column A has no width in cm";
	EXPECT_NEAR(widths[1], 2. * widths[0], 1.) << "column B (20 characters) against column A (10 characters)";
	EXPECT_NEAR(widths[2], 2. * widths[0], 1.) << "default column (defaultColWidth 20) against column A (10 characters)";
}

// Only baseColWidth="10" is given: the default columns are 10 characters plus
// the 5 pixel padding, column A (width 10, padding included) is not.
TEST(XlsxToOds, BaseColumnWidthGetsPadding)
{
	const std::vector<double> widths = converted_column_widths(L"ExampleFiles/column_width_base.xlsx");
	ASSERT_EQ(widths.size(), 2u) << "no well-formed content.xml with column A and the default columns";
	ASSERT_GT(widths[0], 0.) << "column A has no width in cm";
	EXPECT_NEAR(widths[1], widths[0] + 5., 1.) << "default column (baseColWidth 10) against column A (width 10)";
}

// Column B is hidden (15 characters), column C has width 0 and the sheet
// default is 0: ODF column widths must be positive, so none is written as 0.
TEST(XlsxToOds, HiddenColumnWidthStaysPositive)
{
	const std::vector<double> widths = converted_column_widths(L"ExampleFiles/column_width_hidden.xlsx");
	ASSERT_EQ(widths.size(), 4u) << "no well-formed content.xml with columns A, B, C and the default columns";
	EXPECT_GT(widths[1], 0.) << "hidden column B";
	EXPECT_GT(widths[2], 0.) << "zero-width column C";
	EXPECT_GT(widths[3], 0.) << "default column (defaultColWidth 0)";
}

// baseColWidth="0" counts as not set, as in LibreOffice: the default columns
// get the default width, not the bare 5 pixel padding.
TEST(XlsxToOds, ZeroBaseColumnWidthIsIgnored)
{
	const std::vector<double> widths = converted_column_widths(L"ExampleFiles/column_width_base_zero.xlsx");
	ASSERT_EQ(widths.size(), 2u) << "no well-formed content.xml with column A and the default columns";
	ASSERT_GT(widths[0], 0.) << "column A has no width in cm";
	EXPECT_GT(widths[1], 0.5 * widths[0]) << "default column (baseColWidth 0) against column A (width 10)";
}

// A column is at most 255 characters wide: column B and the sheet default
// (width 1e12) get 255 characters, column C (width "nan") is treated like a
// column without a width (hidden, as before). None of them may get a negative width.
TEST(XlsxToOds, OutOfRangeColumnWidthIsLimited)
{
	const std::vector<double> widths = converted_column_widths(L"ExampleFiles/column_width_out_of_range.xlsx");
	ASSERT_EQ(widths.size(), 4u) << "no well-formed content.xml with columns A, B, C and the default columns";
	ASSERT_GT(widths[0], 0.) << "column A has no width in cm";
	EXPECT_NEAR(widths[1], 25.5 * widths[0], 3.) << "column B (width 1e12) against column A (10 characters)";
	EXPECT_GT(widths[2], 0.) << "column C (width nan)";
	EXPECT_NEAR(widths[3], 25.5 * widths[0], 3.) << "default column (defaultColWidth 1e12) against column A (10 characters)";
}

// A workbook without a styles part has no font to measure: the columns get the
// digit width of the default font. Column A is 10 characters wide, column B 30.
TEST(XlsxToOds, ColumnWidthWithoutStylesPart)
{
	const std::vector<double> widths = converted_column_widths(L"ExampleFiles/column_width_no_styles.xlsx");
	ASSERT_EQ(widths.size(), 3u) << "no well-formed content.xml with columns A, B and the default columns";
	ASSERT_GT(widths[0], 0.) << "column A (width 10)";
	EXPECT_NEAR(widths[1], 3. * widths[0], 3.) << "column B (30 characters) against column A (10 characters)";
}
