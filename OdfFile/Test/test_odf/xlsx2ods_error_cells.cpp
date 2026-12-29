// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS conversion of error cells (t="e"). A formula whose cached result is an error is written as LibreOffice
// writes it: a string value with calcext:value-type="error" and the error text in the cell's paragraph, so that
// LibreOffice does not take the error for a text result. In the fixture, A1 (=NA()) and A2 (=1/0) hold such cells,
// A3 an error constant without a formula and A4 a formula with a text result.

#include "gtest/gtest.h"

#include "common.h"

#include <string>
#include <vector>

namespace
{
std::wstring content()
{
    static const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/xlsx_error_cells.xlsx");
    return dir.empty() ? std::wstring() : read_part(dir, L"content.xml");
}

// The start tags of all <table:table-cell> elements.
std::vector<std::wstring> cell_tags()
{
    std::vector<std::wstring> tags;
    const std::wstring xml = content();
    const std::wstring open = L"<table:table-cell";
    for (size_t pos = xml.find(open); pos != std::wstring::npos; pos = xml.find(open, pos + 1))
    {
        const size_t end = xml.find(L'>', pos);
        if (end == std::wstring::npos)
            break;
        tags.push_back(xml.substr(pos, end + 1 - pos));
    }
    return tags;
}

// The start tag of the cell with the formula, or an empty string.
std::wstring formula_cell(const std::wstring& formula)
{
    for (const std::wstring& tag : cell_tags())
    {
        if (tag.find(L"table:formula=\"" + formula + L"\"") != std::wstring::npos)
            return tag;
    }
    return L"";
}

bool has(const std::wstring& tag, const std::wstring& attr)
{
    return tag.find(attr) != std::wstring::npos;
}

}

// =NA() with the cached result #N/A is marked as an error.
TEST(XlsxToOdsErrorCells, NotAvailableIsMarkedAsError)
{
    ASSERT_FALSE(content().empty()) << "XLSX -> ODS conversion failed";
    const std::wstring tag = formula_cell(L"of:=NA()");
    ASSERT_FALSE(tag.empty());
    EXPECT_TRUE(has(tag, L"office:value-type=\"string\"")) << tag;
    EXPECT_TRUE(has(tag, L"calcext:value-type=\"error\"")) << tag;
    EXPECT_NE(content().find(tag + L"<text:p>#N/A</text:p>"), std::wstring::npos);
}

// =1/0 with the cached result #DIV/0! is marked as an error.
TEST(XlsxToOdsErrorCells, DivisionByZeroIsMarkedAsError)
{
    ASSERT_FALSE(content().empty()) << "XLSX -> ODS conversion failed";
    const std::wstring tag = formula_cell(L"of:=1/0");
    ASSERT_FALSE(tag.empty());
    EXPECT_TRUE(has(tag, L"calcext:value-type=\"error\"")) << tag;
    EXPECT_NE(content().find(tag + L"<text:p>#DIV/0!</text:p>"), std::wstring::npos);
}

// An error constant without a formula has no result to recalculate: it stays a string.
TEST(XlsxToOdsErrorCells, ErrorConstantStaysString)
{
    ASSERT_FALSE(content().empty()) << "XLSX -> ODS conversion failed";
    bool found = false;
    for (const std::wstring& tag : cell_tags())
    {
        if (has(tag, L"table:formula=") || !has(tag, L"office:string-value=\"#N/A\""))
            continue;
        found = true;
        EXPECT_TRUE(has(tag, L"calcext:value-type=\"string\"")) << tag;
    }
    EXPECT_TRUE(found);
}

// A formula with a text result keeps calcext:value-type="string".
TEST(XlsxToOdsErrorCells, TextResultStaysString)
{
    ASSERT_FALSE(content().empty()) << "XLSX -> ODS conversion failed";
    const std::wstring tag = formula_cell(L"of:=&quot;x&quot;");
    ASSERT_FALSE(tag.empty());
    EXPECT_TRUE(has(tag, L"calcext:value-type=\"string\"")) << tag;
}
