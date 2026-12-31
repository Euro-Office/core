// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT conversion of w:tblGrid: every table column gets the width of
// its grid column, and the table the sum of them. Saving an ODT goes through
// this writer, so any padding added here makes the columns wider on every
// save.

#include "gtest/gtest.h"

#include "common.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace
{
std::wstring attribute(const std::wstring& xml, size_t from, size_t to, const std::wstring& name)
{
	const std::wstring key = name + L"=\"";
	const size_t at = xml.find(key, from);
	if (at == std::wstring::npos || at >= to)
		return L"";
	const size_t start = at + key.size();
	const size_t end = xml.find(L'"', start);
	return end == std::wstring::npos ? L"" : xml.substr(start, end - start);
}

// "1.764cm" -> 1.764; anything else -> -1.
double centimetres(const std::wstring& value)
{
	if (value.size() < 3 || value.compare(value.size() - 2, 2, L"cm") != 0)
		return -1;
	return std::wcstod(value.c_str(), nullptr);
}

// Value of one property of each automatic style that sets it, by style name.
std::map<std::wstring, double> style_lengths(const std::wstring& xml, const std::wstring& property)
{
	std::map<std::wstring, double> lengths;
	for (size_t at = xml.find(L"<style:style "); at != std::wstring::npos; at = xml.find(L"<style:style ", at + 1))
	{
		// A style ends at its end tag, or at the next style when it is an empty element.
		const size_t next = xml.find(L"<style:style ", at + 1);
		const size_t end = std::min(xml.find(L"</style:style>", at), next == std::wstring::npos ? xml.size() : next);
		const std::wstring value = attribute(xml, at, end, property);
		if (!value.empty())
			lengths[attribute(xml, at, xml.find(L'>', at), L"style:name")] = centimetres(value);
	}
	return lengths;
}

// Width in cm of each table:table-column of the table that starts at `table`, in order; -1 for a column without one.
std::vector<double> column_widths(const std::wstring& content, size_t table)
{
	const std::map<std::wstring, double> widths = style_lengths(content, L"style:column-width");

	std::vector<double> columns;
	const size_t rows = content.find(L"<table:table-row", table);
	for (size_t at = content.find(L"<table:table-column ", table); at != std::wstring::npos && at < rows;
		 at = content.find(L"<table:table-column ", at + 1))
	{
		const auto it = widths.find(attribute(content, at, content.find(L'>', at), L"table:style-name"));
		columns.push_back(it == widths.end() ? -1 : it->second);
	}
	return columns;
}

// Converts one DOCX file to ODT and finds the first table in content.xml.
class ConvertedTable : public ::testing::Test
{
protected:
	explicit ConvertedTable(const std::wstring& file) : file(file) {}

	void SetUp() override
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(file);
		ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
		content = read_part(dir, L"content.xml");
		ASSERT_FALSE(content.empty()) << "content.xml is missing";
		table = content.find(L"<table:table ");
		ASSERT_NE(table, std::wstring::npos) << "no table";
	}

	const std::wstring file;
	std::wstring content;
	size_t table = std::wstring::npos;
};

class DocxToOdtTableGridWidth : public ConvertedTable
{
protected:
	DocxToOdtTableGridWidth() : ConvertedTable(L"ExampleFiles/table_grid_narrow_columns.docx") {}
};

// Grid columns of 1000, 2000, 3000 and 5000 twips (1440 twips = 2.54 cm).
TEST_F(DocxToOdtTableGridWidth, ColumnsKeepTheGridWidths)
{
	const std::vector<double> expected = { 1.764, 3.528, 5.292, 8.819 };
	const std::vector<double> columns = column_widths(content, table);

	ASSERT_EQ(columns.size(), expected.size());
	for (size_t i = 0; i < expected.size(); i++)
		EXPECT_NEAR(columns[i], expected[i], 0.006) << "column " << i + 1;
}

TEST_F(DocxToOdtTableGridWidth, TableIsTheSumOfTheColumns)
{
	const std::map<std::wstring, double> widths = style_lengths(content, L"style:width");
	const auto it = widths.find(attribute(content, table, content.find(L'>', table), L"table:style-name"));
	ASSERT_NE(it, widths.end()) << "the table style has no width";
	EXPECT_NEAR(it->second, 19.403, 0.01);
}

// A cell that spans the narrow middle grid column and the next one: its width (3771 twips) is the width of both
// columns together, so it must not replace the width of the narrow column (71 twips).
class DocxToOdtTableGridSpan : public ConvertedTable
{
protected:
	DocxToOdtTableGridSpan() : ConvertedTable(L"ExampleFiles/table_grid_span_narrow_column.docx") {}
};

TEST_F(DocxToOdtTableGridSpan, SpanningCellKeepsTheNarrowColumn)
{
	const std::vector<double> expected = { 8.819, 0.125, 6.526 };
	const std::vector<double> columns = column_widths(content, table);

	ASSERT_EQ(columns.size(), expected.size());
	for (size_t i = 0; i < expected.size(); i++)
		EXPECT_NEAR(columns[i], expected[i], 0.006) << "column " << i + 1;
}

// A row whose first cell spans the wide first grid column and the narrow second one, followed by a cell in the third
// column: the width of that cell (3700 twips) belongs to the third column and must not replace the narrow second one.
class DocxToOdtTableCellAfterSpan : public ConvertedTable
{
protected:
	DocxToOdtTableCellAfterSpan() : ConvertedTable(L"ExampleFiles/table_grid_cell_after_span.docx") {}
};

TEST_F(DocxToOdtTableCellAfterSpan, CellWidthGoesToItsOwnColumn)
{
	const std::vector<double> expected = { 8.819, 0.125, 6.526 };
	const std::vector<double> columns = column_widths(content, table);

	ASSERT_EQ(columns.size(), expected.size());
	for (size_t i = 0; i < expected.size(); i++)
		EXPECT_NEAR(columns[i], expected[i], 0.006) << "column " << i + 1;
}

// A table with borders gives every cell a default cell style, so a cell without w:tcPr is converted too; it has no
// width of its own and the columns keep the grid widths (2000 and 3000 twips).
class DocxToOdtTableCellWithoutProperties : public ConvertedTable
{
protected:
	DocxToOdtTableCellWithoutProperties() : ConvertedTable(L"ExampleFiles/table_grid_cell_without_props.docx") {}
};

TEST_F(DocxToOdtTableCellWithoutProperties, ColumnsKeepTheGridWidths)
{
	const std::vector<double> expected = { 3.528, 5.292 };
	const std::vector<double> columns = column_widths(content, table);

	ASSERT_EQ(columns.size(), expected.size());
	for (size_t i = 0; i < expected.size(); i++)
		EXPECT_NEAR(columns[i], expected[i], 0.006) << "column " << i + 1;
}

// The second cell of the row is inside a content control (w:sdt). Its width (5000 twips) belongs to the second
// column and must not replace the narrow first one (71 twips).
class DocxToOdtTableCellInContentControl : public ConvertedTable
{
protected:
	DocxToOdtTableCellInContentControl() : ConvertedTable(L"ExampleFiles/table_grid_cell_in_sdt.docx") {}
};

TEST_F(DocxToOdtTableCellInContentControl, CellWidthGoesToItsOwnColumn)
{
	const std::vector<double> expected = { 0.125, 8.819 };
	const std::vector<double> columns = column_widths(content, table);

	ASSERT_EQ(columns.size(), expected.size());
	for (size_t i = 0; i < expected.size(); i++)
		EXPECT_NEAR(columns[i], expected[i], 0.006) << "column " << i + 1;
}
} // namespace
