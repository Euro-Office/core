// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: columns of unequal width keep their text widths. w:col w:w is the text width of a
// column and w:space the gap after it; style:rel-width covers the whole column including its
// fo:start-indent and fo:end-indent (half of each gap). The last column has no gap after it, also
// when w:cols carries a default w:space.
//
// section_column_widths.docx has one section with three columns: w:w 3000, 2000 and 3000 twips,
// gaps 400 and 600 twips, w:cols w:space 720. The columns are 3200, 2500 and 3300 twips wide
// (9000 in total) with indents 0/10pt, 10pt/15pt and 15pt/0.
//
// section_column_without_width.docx has two columns, the first without w:w. As in LibreOffice, the
// section then gets evenly spaced columns: fo:column-count 2 and no style:column elements.

#include "gtest/gtest.h"

#include "common.h"

#include <cstdlib>
#include <string>
#include <vector>

namespace
{
	std::wstring convert_fixture(const std::wstring& name = L"ExampleFiles/section_column_widths.docx")
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(name);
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

	// The start tags of the style:column elements of the first style:columns.
	std::vector<size_t> columns(const std::wstring& xml)
	{
		std::vector<size_t> result;
		const size_t begin = xml.find(L"<style:columns ");
		const size_t end = xml.find(L"</style:columns>", begin);
		if (begin == std::wstring::npos || end == std::wstring::npos)
			return result;
		for (size_t at = xml.find(L"<style:column ", begin); at < end; at = xml.find(L"<style:column ", at + 1))
			result.push_back(at);
		return result;
	}

	// A length in pt ("15pt"), or -1 when the value is missing or in another unit.
	double points(const std::wstring& value)
	{
		if (value.size() < 3 || value.compare(value.size() - 2, 2, L"pt") != 0)
			return -1;
		return std::wcstod(value.c_str(), nullptr);
	}

	// style:rel-width without its "*", or -1.
	double relative(const std::wstring& value)
	{
		if (value.empty() || value.back() != L'*')
			return -1;
		return std::wcstod(value.c_str(), nullptr);
	}
}

TEST(DocxToOdt, ColumnRelativeWidthsIncludeTheGaps)
{
	ASSERT_FALSE(content().empty()) << "conversion failed";
	const std::vector<size_t> cols = columns(content());
	ASSERT_EQ(cols.size(), 3u);

	const double expected[3] = {3200, 2500, 3300};
	for (size_t i = 0; i < 3; ++i)
	{
		const std::wstring rel = attribute(content(), cols[i], L"style:rel-width");
		EXPECT_NEAR(relative(rel), expected[i] * 65535 / 9000, 1) << "column " << i << " style:rel-width " << rel;
	}
}

TEST(DocxToOdt, ColumnIndentsAreHalfTheGaps)
{
	ASSERT_FALSE(content().empty()) << "conversion failed";
	const std::vector<size_t> cols = columns(content());
	ASSERT_EQ(cols.size(), 3u);

	const double start[3] = {0, 10, 15};
	const double end[3] = {10, 15, 0};
	for (size_t i = 0; i < 3; ++i)
	{
		const std::wstring start_indent = attribute(content(), cols[i], L"fo:start-indent");
		const std::wstring end_indent = attribute(content(), cols[i], L"fo:end-indent");
		EXPECT_NEAR(points(start_indent), start[i], 0.01) << "column " << i << " fo:start-indent " << start_indent;
		EXPECT_NEAR(points(end_indent), end[i], 0.01) << "column " << i << " fo:end-indent " << end_indent;
	}
}

TEST(DocxToOdt, ColumnWithoutWidthGivesEvenColumns)
{
	const std::wstring xml = convert_fixture(L"ExampleFiles/section_column_without_width.docx");
	ASSERT_FALSE(xml.empty()) << "conversion failed";
	const size_t begin = xml.find(L"<style:columns ");
	ASSERT_NE(begin, std::wstring::npos);
	EXPECT_EQ(attribute(xml, begin, L"fo:column-count"), L"2");
	EXPECT_TRUE(columns(xml).empty()) << "style:column elements written for a column without w:w";
}
