// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: only hidden="1" hides a row. collapsed="1" marks the summary row of a collapsed group
// (or, in files written from ODS, a row of an open group) and leaves the row visible.
// The group that ends before a collapsed="1" row or column is closed: table:display="false".

#include "gtest/gtest.h"

#include "common.h"

#include <algorithm>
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

	// Whether each of the first count rows of the first sheet is collapsed (hidden), in order.
	std::vector<bool> rows_collapsed(const std::wstring& content, size_t count)
	{
		std::vector<bool> result;
		const std::wstring key = L"<table:table-row ";
		const std::wstring key_empty = L"<table:table-row>";
		size_t pos = content.find(L"<table:table ");
		while (pos != std::wstring::npos && result.size() < count)
		{
			const size_t a = content.find(key, pos);
			const size_t b = content.find(key_empty, pos);
			pos = std::min(a, b);
			if (pos == std::wstring::npos)
				break;
			const std::wstring tag = content.substr(pos, content.find(L">", pos) - pos);
			const std::wstring repeated = attribute(tag, L"table:number-rows-repeated");
			size_t n = repeated.empty() ? 1 : std::stoul(repeated);
			const bool collapsed = attribute(tag, L"table:visibility") == L"collapse";
			while (n-- > 0 && result.size() < count)
				result.push_back(collapsed);
			pos += 1;
		}
		return result;
	}
}

TEST(XlsxToOdsOutlineRows, OnlyHiddenRowsCollapse)
{
	// Rows: 1 title, 2-4 a collapsed group (hidden), 5 its summary row (collapsed="1"), 6,
	// 7-8 an open group whose rows carry collapsed="1", 9.
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/sheet_outline_rows.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";
	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_TRUE(is_well_formed(content));

	const std::vector<bool> rows = rows_collapsed(content, 9);
	ASSERT_EQ(rows.size(), 9u) << content;
	const bool expected[9] = {false, true, true, true, false, false, false, false, false};
	for (size_t i = 0; i < 9; ++i)
		EXPECT_EQ(rows[i], expected[i]) << "row " << i + 1;
}

namespace
{
	// The start tags of the elements named name (e.g. "<table:table-row-group"), in document order.
	std::vector<std::wstring> tags(const std::wstring& xml, const std::wstring& name)
	{
		std::vector<std::wstring> result;
		for (size_t pos = xml.find(name); pos != std::wstring::npos; pos = xml.find(name, pos + 1))
			result.push_back(xml.substr(pos, xml.find(L">", pos) - pos));
		return result;
	}
}

TEST(XlsxToOdsOutlineRows, CollapsedClosesTheGroupBeforeIt)
{
	// Rows as in OnlyHiddenRowsCollapse. Columns: B-C a collapsed group with its summary column D (collapsed="1"),
	// F-G an open group.
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/sheet_outline_rows.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";
	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_TRUE(is_well_formed(content));

	const std::vector<std::wstring> row_groups = tags(content, L"<table:table-row-group");
	ASSERT_EQ(row_groups.size(), 2u) << content;
	EXPECT_EQ(attribute(row_groups[0], L"table:display"), L"false") << row_groups[0];
	EXPECT_EQ(attribute(row_groups[1], L"table:display"), L"") << row_groups[1];

	const std::vector<std::wstring> column_groups = tags(content, L"<table:table-column-group");
	ASSERT_EQ(column_groups.size(), 2u) << content;
	EXPECT_EQ(attribute(column_groups[0], L"table:display"), L"false") << column_groups[0];
	EXPECT_EQ(attribute(column_groups[1], L"table:display"), L"") << column_groups[1];
}
