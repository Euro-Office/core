// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: references to another workbook keep their URL and the values cached for them. The cache is written
// as LibreOffice writes it: one hidden table per external sheet, named '<url>'#<sheet> and marked by
// table:table-source, after the document's own sheets.

#include "gtest/gtest.h"

#include "common.h"

#include <string>
#include <vector>

namespace
{
	const std::wstring kUrl = L"https://example.com/files/source.xlsx";

	std::wstring convert_xlsx_content(const std::wstring& fixture)
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(fixture);
		if (dir.empty())
			return L"";
		return read_part(dir, L"content.xml");
	}

	// The <table:table> element whose table:name is the given (XML-encoded) name, or "".
	std::wstring table_xml(const std::wstring& xml, const std::wstring& encoded_name)
	{
		const size_t name = xml.find(L"<table:table table:name=\"" + encoded_name + L"\"");
		if (name == std::wstring::npos)
			return L"";
		const size_t end = xml.find(L"</table:table>", name);
		return end == std::wstring::npos ? L"" : xml.substr(name, end - name);
	}

	std::wstring attr_value(const std::wstring& tag, const std::wstring& name)
	{
		const std::wstring attr = L" " + name + L"=\"";
		const size_t pos = tag.find(attr);
		if (pos == std::wstring::npos)
			return L"";
		const size_t start = pos + attr.size();
		return tag.substr(start, tag.find(L'"', start) - start);
	}

	size_t repeated(const std::wstring& tag, const std::wstring& name)
	{
		const std::wstring value = attr_value(tag, name);
		return value.empty() ? 1 : std::stoul(value);
	}

	// The start of the next <table:table-row> element at or after pos (not <table:table-rows>).
	size_t find_row(const std::wstring& xml, size_t pos)
	{
		for (pos = xml.find(L"<table:table-row", pos); pos != std::wstring::npos;
			 pos = xml.find(L"<table:table-row", pos + 1))
		{
			const wchar_t next = pos + 16 < xml.size() ? xml[pos + 16] : L'\0';
			if (next == L' ' || next == L'>' || next == L'/')
				return pos;
		}
		return std::wstring::npos;
	}

	// The opening tags of the first max_cols cells of the row with the given 0-based index of a table,
	// one entry per column (repeated rows and cells expanded).
	std::vector<std::wstring> row_cells(const std::wstring& table, size_t row, size_t max_cols = 4)
	{
		std::vector<std::wstring> cells;
		size_t index = 0;
		for (size_t pos = find_row(table, 0); pos != std::wstring::npos; pos = find_row(table, pos + 1))
		{
			const size_t tag_end = table.find(L'>', pos);
			if (tag_end == std::wstring::npos)
				break;
			index += repeated(table.substr(pos, tag_end + 1 - pos), L"table:number-rows-repeated");
			if (row >= index)
				continue;

			const size_t end = table.find(L"</table:table-row>", tag_end);
			const size_t length = end == std::wstring::npos ? std::wstring::npos : end - pos;
			const std::wstring row_element = table.substr(pos, length);
			for (size_t cell = row_element.find(L"<table:table-cell");
				 cell != std::wstring::npos && cells.size() < max_cols;
				 cell = row_element.find(L"<table:table-cell", cell + 1))
			{
				const std::wstring tag = row_element.substr(cell, row_element.find(L'>', cell) + 1 - cell);
				for (size_t i = repeated(tag, L"table:number-columns-repeated"); i > 0 && cells.size() < max_cols; --i)
					cells.push_back(tag);
			}
			break;
		}
		return cells;
	}
}

// A link to a URL is written as that URL, not as a file URL glued in front of it.
TEST(XlsxToOds, ExternalReferenceKeepsTheUrlScheme)
{
	const std::wstring xml = convert_xlsx_content(L"ExampleFiles/external_link_cache.xlsx");
	ASSERT_FALSE(xml.empty()) << "XLSX -> ODS conversion failed";
	EXPECT_TRUE(is_well_formed(xml));

	EXPECT_NE(xml.find(L"table:formula=\"of:=[&apos;" + kUrl + L"&apos;#Data.B2]\""), std::wstring::npos);
	EXPECT_NE(xml.find(L"table:formula=\"of:=[&apos;" + kUrl + L"&apos;#Data.C2]\""), std::wstring::npos);
	EXPECT_EQ(xml.find(L"file://https"), std::wstring::npos);
}

// Every cached external sheet becomes a hidden table after the document's sheets, named as in the formulas.
TEST(XlsxToOds, ExternalSheetsWrittenAsSourceTables)
{
	const std::wstring xml = convert_xlsx_content(L"ExampleFiles/external_link_cache.xlsx");
	ASSERT_FALSE(xml.empty()) << "XLSX -> ODS conversion failed";

	const size_t own_sheet = xml.find(L"<table:table table:name=\"Sheet1\"");
	ASSERT_NE(own_sheet, std::wstring::npos);

	for (const std::wstring sheet : {L"Data", L"Empty"})
	{
		const std::wstring name = L"&apos;" + kUrl + L"&apos;#" + sheet;
		const std::wstring table = table_xml(xml, name);
		ASSERT_FALSE(table.empty()) << "no cache table for " << std::string(sheet.begin(), sheet.end());
		EXPECT_GT(xml.find(table), own_sheet) << "the cache table comes before the document's sheet";

		const size_t source = table.find(L"<table:table-source");
		ASSERT_NE(source, std::wstring::npos) << "the cache table has no table:table-source";
		const std::wstring source_tag = table.substr(source, table.find(L'>', source) + 1 - source);
		EXPECT_EQ(attr_value(source_tag, L"xlink:href"), kUrl);
		EXPECT_EQ(attr_value(source_tag, L"table:table-name"), sheet);
		EXPECT_EQ(attr_value(source_tag, L"table:mode"), L"copy-results-only");

		const std::wstring table_tag = table.substr(0, table.find(L'>') + 1);
		const std::wstring style = attr_value(table_tag, L"table:style-name");
		ASSERT_FALSE(style.empty());
		// the writer puts style:family before style:name, so look for the name inside a <style:style> tag
		const size_t name_pos = xml.find(L" style:name=\"" + style + L"\"");
		ASSERT_NE(name_pos, std::wstring::npos);
		const size_t style_pos = xml.rfind(L"<style:style ", name_pos);
		ASSERT_NE(style_pos, std::wstring::npos);
		ASSERT_EQ(xml.find(L'>', style_pos), xml.find(L'>', name_pos)) << "style:name is not on a <style:style> tag";
		const std::wstring style_xml = xml.substr(style_pos, xml.find(L"</style:style>", style_pos) - style_pos);
		EXPECT_NE(style_xml.find(L"table:display=\"false\""), std::wstring::npos) << "the cache table is visible";
	}
}

// The cached values sit in the cells the formulas refer to, written as LibreOffice writes its cache: numbers and
// booleans as numbers, text as cell text; errors, values that are no number, cells past column XFD and rows out of
// order are left out, not moved.
TEST(XlsxToOds, ExternalCachedValuesKeptInTheirCells)
{
	const std::wstring xml = convert_xlsx_content(L"ExampleFiles/external_link_cache.xlsx");
	ASSERT_FALSE(xml.empty()) << "XLSX -> ODS conversion failed";

	const std::wstring table = table_xml(xml, L"&apos;" + kUrl + L"&apos;#Data");
	ASSERT_FALSE(table.empty());

	const std::vector<std::wstring> row1 = row_cells(table, 0);
	ASSERT_EQ(row1.size(), 4u);
	for (const std::wstring& cell : row1)
		EXPECT_EQ(attr_value(cell, L"office:value-type"), L"") << "row 1 holds a value";

	EXPECT_TRUE(is_well_formed(xml));
	const std::vector<std::wstring> row2 = row_cells(table, 1, 8);
	ASSERT_EQ(row2.size(), 8u);
	EXPECT_EQ(attr_value(row2[0], L"office:value-type"), L"");
	EXPECT_EQ(attr_value(row2[1], L"office:value-type"), L"float");
	EXPECT_EQ(attr_value(row2[1], L"office:value"), L"42");
	// text as cell text: EO's own reader takes only the cell text of a cache table
	EXPECT_EQ(attr_value(row2[2], L"office:value-type"), L"string");
	EXPECT_EQ(attr_value(row2[2], L"office:string-value"), L"");
	EXPECT_NE(table.find(L"<text:p>north</text:p>"), std::wstring::npos);
	// a cached TRUE as the number 1, as LibreOffice reads it
	EXPECT_EQ(attr_value(row2[3], L"office:value-type"), L"float");
	EXPECT_EQ(attr_value(row2[3], L"office:value"), L"1");
	EXPECT_EQ(attr_value(row2[4], L"office:value-type"), L"") << "the cached error is written";
	EXPECT_EQ(attr_value(row2[5], L"office:value-type"), L"") << "a value that is no number is written";
	EXPECT_EQ(attr_value(row2[6], L"office:value-type"), L"string");
	EXPECT_NE(table.find(L"<text:p>R&amp;D</text:p>"), std::wstring::npos);
	EXPECT_EQ(attr_value(row2[7], L"office:value-type"), L"");
	EXPECT_EQ(table.find(L"#N/A"), std::wstring::npos);
	EXPECT_EQ(table.find(L"office:value=\"7\""), std::wstring::npos) << "the cell past column XFD is written";
	EXPECT_EQ(table.find(L"out of order"), std::wstring::npos);
}
