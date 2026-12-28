// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX: rows and columns of outline groups are hidden exactly when the ODS file hides them
// (table:visibility="collapse"), also when an open group sits inside a closed one.
// Rows of outline groups keep the height of their row style.
// collapsed="1" marks only the row or column after a closed group (table:display="false"), as in LibreOffice.

#include "gtest/gtest.h"

#include "common.h"

#include <initializer_list>
#include <string>
#include <vector>

namespace
{
	// Rows: 1 title, 2-4 an open group, 5, 6-9 a closed group with an open group (7-8) inside, 10.
	// Columns: A, B-E a closed group with an open group (C-D) inside, F.
	std::wstring sheet()
	{
		static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/sheet_outline_groups.ods");
		return dir.empty() ? std::wstring() : read_part(dir, L"xl/worksheets/sheet1.xml");
	}

	// The start tags of the elements named name (e.g. "<row "), in document order.
	std::vector<std::wstring> tags(const std::wstring& xml, const std::wstring& name)
	{
		std::vector<std::wstring> result;
		for (size_t pos = xml.find(name); pos != std::wstring::npos; pos = xml.find(name, pos + 1))
			result.push_back(xml.substr(pos, xml.find(L">", pos) - pos));
		return result;
	}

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

	bool is_hidden(const std::wstring& tag)
	{
		const std::wstring hidden = attribute(tag, L"hidden");
		return hidden == L"1" || hidden == L"true";
	}
}

TEST(OdsToXlsxOutlineGroups, RowsKeepTheirVisibility)
{
	const std::wstring xml = sheet();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";
	EXPECT_TRUE(is_well_formed(xml));

	const std::vector<std::wstring> rows = tags(xml, L"<row ");
	ASSERT_GE(rows.size(), 10u) << xml;
	const bool hidden[10] = {false, false, false, false, false, true, true, true, true, false};
	for (size_t i = 0; i < 10; ++i)
	{
		EXPECT_EQ(attribute(rows[i], L"r"), std::to_wstring(i + 1)) << rows[i];
		EXPECT_EQ(is_hidden(rows[i]), hidden[i]) << "row " << i + 1 << ": " << rows[i];
	}
	EXPECT_EQ(attribute(rows[6], L"outlineLevel"), L"2") << rows[6];
}

TEST(OdsToXlsxOutlineGroups, ColumnsKeepTheirVisibility)
{
	const std::wstring xml = sheet();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	const std::vector<std::wstring> cols = tags(xml, L"<col ");
	ASSERT_GE(cols.size(), 5u) << xml;
	// A; B; C-D (open group inside the closed one); E; F.
	EXPECT_FALSE(is_hidden(cols[0])) << cols[0];
	EXPECT_TRUE(is_hidden(cols[1])) << cols[1];
	EXPECT_EQ(attribute(cols[2], L"min"), L"3") << cols[2];
	EXPECT_EQ(attribute(cols[2], L"max"), L"4") << cols[2];
	EXPECT_TRUE(is_hidden(cols[2])) << "columns C-D lie in a closed group: " << cols[2];
	EXPECT_TRUE(is_hidden(cols[3])) << cols[3];
	EXPECT_FALSE(is_hidden(cols[4])) << cols[4];
}

TEST(OdsToXlsxOutlineGroups, RowsKeepTheirHeight)
{
	// Rows: 1 fixed 1 cm; 2-3 fixed 1 cm in an open group; 4 optimal; 5 fixed 1 cm in a closed group; 6 optimal.
	static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/sheet_outline_row_height.ods");
	ASSERT_FALSE(dir.empty()) << "ODS -> XLSX conversion failed";
	const std::wstring xml = read_part(dir, L"xl/worksheets/sheet1.xml");
	EXPECT_TRUE(is_well_formed(xml));

	const std::vector<std::wstring> rows = tags(xml, L"<row ");
	ASSERT_GE(rows.size(), 5u) << xml;
	const std::wstring height = attribute(rows[0], L"ht");
	ASSERT_FALSE(height.empty()) << rows[0];
	EXPECT_EQ(attribute(rows[0], L"customHeight"), L"1") << rows[0];
	for (size_t i : {1u, 2u, 4u})
	{
		EXPECT_EQ(attribute(rows[i], L"r"), std::to_wstring(i + 1)) << rows[i];
		EXPECT_EQ(attribute(rows[i], L"outlineLevel"), L"1") << rows[i];
		EXPECT_EQ(attribute(rows[i], L"ht"), height) << "row " << i + 1 << ": " << rows[i];
		EXPECT_EQ(attribute(rows[i], L"customHeight"), L"1") << "row " << i + 1 << ": " << rows[i];
	}
	EXPECT_TRUE(is_hidden(rows[4])) << rows[4];
}

TEST(OdsToXlsxOutlineGroups, CollapsedMarksTheRowAndColumnAfterAClosedGroup)
{
	const std::wstring xml = sheet();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed";

	const std::vector<std::wstring> rows = tags(xml, L"<row ");
	ASSERT_GE(rows.size(), 10u) << xml;
	// Row 10 follows the closed group 6-9; rows of the open groups (2-4, 7-8) and row 9 after the open group are not
	// collapsed.
	for (size_t i = 0; i < 10; ++i)
		EXPECT_EQ(attribute(rows[i], L"collapsed"), i == 9 ? L"1" : L"") << "row " << i + 1 << ": " << rows[i];

	const std::vector<std::wstring> cols = tags(xml, L"<col ");
	ASSERT_GE(cols.size(), 5u) << xml;
	// Column F follows the closed group B-E.
	for (size_t i = 0; i < 5; ++i)
		EXPECT_EQ(attribute(cols[i], L"collapsed"), i == 4 ? L"1" : L"") << cols[i];
}

TEST(OdsToXlsxOutlineGroups, CollapsedMarksTheRowAfterAClosedGroupAtTheEnd)
{
	// Row 1, rows 2-3 a closed group, then the empty rows up to the end of the sheet. Column A, columns B-C a closed
	// group, then the empty columns up to the end of the sheet.
	static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/sheet_outline_group_at_end.ods");
	ASSERT_FALSE(dir.empty()) << "ODS -> XLSX conversion failed";
	const std::wstring xml = read_part(dir, L"xl/worksheets/sheet1.xml");
	EXPECT_TRUE(is_well_formed(xml));

	const std::vector<std::wstring> rows = tags(xml, L"<row ");
	ASSERT_EQ(rows.size(), 4u) << xml;
	EXPECT_EQ(attribute(rows[3], L"r"), L"4") << rows[3];
	EXPECT_EQ(attribute(rows[3], L"collapsed"), L"1") << rows[3];
	EXPECT_FALSE(is_hidden(rows[3])) << rows[3];
	for (size_t i = 0; i < 3; ++i)
		EXPECT_EQ(attribute(rows[i], L"collapsed"), L"") << rows[i];

	// Only column D carries the flag: the repeated run D-XFD is split into D and E-XFD.
	const std::vector<std::wstring> cols = tags(xml, L"<col ");
	ASSERT_EQ(cols.size(), 4u) << xml;
	EXPECT_EQ(attribute(cols[2], L"min"), L"4") << cols[2];
	EXPECT_EQ(attribute(cols[2], L"max"), L"4") << cols[2];
	EXPECT_EQ(attribute(cols[2], L"collapsed"), L"1") << cols[2];
	EXPECT_EQ(attribute(cols[3], L"min"), L"5") << cols[3];
	EXPECT_EQ(attribute(cols[3], L"max"), L"16384") << cols[3];
	EXPECT_EQ(attribute(cols[3], L"collapsed"), L"") << cols[3];
	EXPECT_EQ(attribute(cols[3], L"width"), attribute(cols[2], L"width")) << cols[3];
	EXPECT_FALSE(is_hidden(cols[3])) << cols[3];
	EXPECT_EQ(attribute(cols[1], L"collapsed"), L"") << cols[1];
}

TEST(OdsToXlsxOutlineGroups, CollapsedIsNotSetBetweenSiblingGroups)
{
	// Row 1, rows 2-3 a closed group, rows 4-5 an open group at the same level, row 6. Column A, columns B-C a closed
	// group, columns D-E an open group at the same level, then the remaining columns. The outline level does not drop
	// after the closed group, so no row or column carries collapsed="1" (as LibreOffice writes it).
	static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/sheet_outline_sibling_groups.ods");
	ASSERT_FALSE(dir.empty()) << "ODS -> XLSX conversion failed";
	const std::wstring xml = read_part(dir, L"xl/worksheets/sheet1.xml");
	EXPECT_TRUE(is_well_formed(xml));

	const std::vector<std::wstring> rows = tags(xml, L"<row ");
	ASSERT_GE(rows.size(), 6u) << xml;
	const wchar_t* level[6] = {L"", L"1", L"1", L"1", L"1", L""};
	const bool hidden[6] = {false, true, true, false, false, false};
	for (size_t i = 0; i < 6; ++i)
	{
		EXPECT_EQ(attribute(rows[i], L"r"), std::to_wstring(i + 1)) << rows[i];
		EXPECT_EQ(attribute(rows[i], L"outlineLevel"), level[i]) << "row " << i + 1 << ": " << rows[i];
		EXPECT_EQ(is_hidden(rows[i]), hidden[i]) << "row " << i + 1 << ": " << rows[i];
		EXPECT_EQ(attribute(rows[i], L"collapsed"), L"") << "row " << i + 1 << ": " << rows[i];
	}

	const std::vector<std::wstring> cols = tags(xml, L"<col ");
	ASSERT_EQ(cols.size(), 4u) << xml;
	EXPECT_EQ(attribute(cols[2], L"min"), L"4") << cols[2];
	EXPECT_EQ(attribute(cols[2], L"max"), L"5") << cols[2];
	EXPECT_EQ(attribute(cols[2], L"outlineLevel"), L"1") << cols[2];
	for (size_t i = 0; i < 4; ++i)
		EXPECT_EQ(attribute(cols[i], L"collapsed"), L"") << cols[i];
}
