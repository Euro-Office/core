// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of the cached copy of an external sheet (a table with table:table-source, which
// LibreOffice writes for formulas that read another file). The cache goes to xl/externalLinks/externalLink1.xml.
// Its cells must keep their ODF value type: numbers, percentages, currencies, dates and times as numbers (dates
// and times as serial numbers, like ordinary cells), booleans as booleans, text as text. Before the fix every
// cached cell became a text cell holding the displayed text, so a formula over the cache saw "1,234.50" or
// "12.50 €" instead of a number after a recalculation.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
std::wstring external_link_xml()
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/ods_external_table_cache.ods");
    return dir.empty() ? std::wstring() : read_part(dir, L"xl/externalLinks/externalLink1.xml");
}

// The <cell r="ref" ...>...</cell> element of the cached sheet, or an empty string.
std::wstring cell(const std::wstring& ref)
{
    const std::wstring xml = external_link_xml();
    const size_t start = xml.find(L"<cell r=\"" + ref + L"\"");
    if (start == std::wstring::npos)
        return std::wstring();
    const size_t end = xml.find(L"</cell>", start);
    if (end == std::wstring::npos)
        return std::wstring();
    return xml.substr(start, end - start);
}

std::wstring cell_type(const std::wstring& ref)
{
    const std::wstring c = cell(ref);
    const size_t tag_end = c.find(L'>');
    const size_t pos = c.find(L" t=\"");
    if (pos == std::wstring::npos || pos > tag_end)
        return std::wstring();
    const size_t value_start = pos + 4;
    return c.substr(value_start, c.find(L'"', value_start) - value_start);
}

std::wstring cell_value(const std::wstring& ref)
{
    const std::wstring c = cell(ref);
    const size_t pos = c.find(L"<v>");
    if (pos == std::wstring::npos)
        return std::wstring();
    return c.substr(pos + 3, c.find(L"</v>", pos) - pos - 3);
}

void expect_cell(const std::wstring& ref, const std::wstring& type, const std::wstring& value)
{
    ASSERT_FALSE(external_link_xml().empty()) << "ODS -> XLSX conversion wrote no external link";
    ASSERT_FALSE(cell(ref).empty()) << "no cached cell " << ref << " in " << external_link_xml();
    EXPECT_EQ(cell_type(ref), type) << cell(ref);
    EXPECT_EQ(cell_value(ref), value) << cell(ref);
}
}

// office:value-type="float" with the displayed text "1,234.50" is cached as the number 1234.5.
TEST(OdsToXlsxExternalTableCache, FloatIsNumber)
{
    expect_cell(L"A1", L"n", L"1234.5");
}

// A percentage shown as 25% is cached as 0.25.
TEST(OdsToXlsxExternalTableCache, PercentageIsNumber)
{
    expect_cell(L"B1", L"n", L"0.25");
}

// A currency shown as "12.50 €" is cached as 12.5.
TEST(OdsToXlsxExternalTableCache, CurrencyIsNumber)
{
    expect_cell(L"C1", L"n", L"12.5");
}

TEST(OdsToXlsxExternalTableCache, BooleanIsBoolean)
{
    expect_cell(L"D1", L"b", L"1");
    expect_cell(L"H1", L"b", L"0");
}

// The date 2026-01-02 is cached as its serial number, the same value an ordinary cell gets.
TEST(OdsToXlsxExternalTableCache, DateIsSerialNumber)
{
    expect_cell(L"E1", L"n", L"46024");
}

TEST(OdsToXlsxExternalTableCache, TimeIsDayFraction)
{
    expect_cell(L"F1", L"n", L"0.5");
}

// Text stays text, including text that looks like a number.
TEST(OdsToXlsxExternalTableCache, StringStaysText)
{
    expect_cell(L"G1", L"str", L"00123");
}
