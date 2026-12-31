// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of formula cells whose cached result is an error. LibreOffice writes such a cell as an empty
// string value with calcext:value-type="error" and the error text in the cell's paragraph. In the fixture, A1 (=NA())
// and A2 (=1/0) hold such cells and must become XLSX error cells with their error value. A3 holds an error text that is
// not an XLSX error value (Err:502), A4 a formula whose text result looks like an error, and A5 a cell marked as an
// error without a formula; these keep their former conversion.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
std::wstring sheet()
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/ods_cached_error_results.ods");
    return dir.empty() ? std::wstring() : read_part(dir, L"xl/worksheets/sheet1.xml");
}

// The <c> element of the cell ref, or an empty string.
std::wstring cell(const std::wstring& ref)
{
    const std::wstring xml = sheet();
    const size_t start = xml.find(L"<c r=\"" + ref + L"\"");
    if (start == std::wstring::npos)
        return L"";
    const size_t tag_end = xml.find(L'>', start);
    if (tag_end == std::wstring::npos)
        return L"";
    if (xml[tag_end - 1] == L'/')
        return xml.substr(start, tag_end + 1 - start);
    const size_t end = xml.find(L"</c>", tag_end);
    return end == std::wstring::npos ? L"" : xml.substr(start, end + 4 - start);
}

}

// =NA() keeps its cached #N/A instead of an empty text result.
TEST(OdsToXlsxCachedErrorResults, NotAvailableBecomesErrorCell)
{
    ASSERT_FALSE(sheet().empty()) << "ODS -> XLSX conversion failed";
    const std::wstring c = cell(L"A1");
    EXPECT_NE(c.find(L"t=\"e\""), std::wstring::npos) << c;
    EXPECT_NE(c.find(L"<f>NA()</f>"), std::wstring::npos) << c;
    EXPECT_NE(c.find(L"<v>#N/A</v>"), std::wstring::npos) << c;
}

// =1/0 keeps its cached #DIV/0!.
TEST(OdsToXlsxCachedErrorResults, DivisionByZeroBecomesErrorCell)
{
    ASSERT_FALSE(sheet().empty()) << "ODS -> XLSX conversion failed";
    const std::wstring c = cell(L"A2");
    EXPECT_NE(c.find(L"t=\"e\""), std::wstring::npos) << c;
    EXPECT_NE(c.find(L"<v>#DIV/0!</v>"), std::wstring::npos) << c;
}

// Err:502 is no XLSX error value: the cell stays a formula with a text result, as before.
TEST(OdsToXlsxCachedErrorResults, OtherErrorTextStaysText)
{
    ASSERT_FALSE(sheet().empty()) << "ODS -> XLSX conversion failed";
    const std::wstring c = cell(L"A3");
    EXPECT_NE(c.find(L"t=\"str\""), std::wstring::npos) << c;
    EXPECT_EQ(c.find(L"Err:502"), std::wstring::npos) << c;
}

// A formula whose result is the text "#N/A" is not an error.
TEST(OdsToXlsxCachedErrorResults, TextResultStaysText)
{
    ASSERT_FALSE(sheet().empty()) << "ODS -> XLSX conversion failed";
    const std::wstring c = cell(L"A4");
    EXPECT_NE(c.find(L"t=\"str\""), std::wstring::npos) << c;
    EXPECT_NE(c.find(L"<v>#N/A</v>"), std::wstring::npos) << c;
}

// Without a formula there is no result to keep: the cell stays a shared string.
TEST(OdsToXlsxCachedErrorResults, ErrorMarkWithoutFormulaStaysSharedString)
{
    ASSERT_FALSE(sheet().empty()) << "ODS -> XLSX conversion failed";
    const std::wstring c = cell(L"A5");
    EXPECT_NE(c.find(L"t=\"s\""), std::wstring::npos) << c;
}

// A sorted database range A1:C3 whose header row holds cached errors (B1 =NA(), C1 =1/0). An XLSX table drops its
// trailing columns without a name; the error cells name their columns as their text results did, so the table keeps
// all three columns and its sort condition on column C.
TEST(OdsToXlsxCachedErrorResults, ErrorCellsInTableHeaderKeepTheTable)
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/ods_cached_error_table_header.ods");
    ASSERT_FALSE(dir.empty()) << "ODS -> XLSX conversion failed";
    const std::wstring table = read_part(dir, L"xl/tables/table1.xml");
    EXPECT_NE(table.find(L"ref=\"A1:C3\""), std::wstring::npos) << table;
    EXPECT_NE(table.find(L"<sortCondition ref=\"C1:C3\"/>"), std::wstring::npos) << table;
    const std::wstring sheet = read_part(dir, L"xl/worksheets/sheet1.xml");
    EXPECT_NE(sheet.find(L"<v>#N/A</v>"), std::wstring::npos) << sheet;
    EXPECT_NE(sheet.find(L"<v>#DIV/0!</v>"), std::wstring::npos) << sheet;
}
