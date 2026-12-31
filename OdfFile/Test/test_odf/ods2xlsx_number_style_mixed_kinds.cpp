// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of number formats whose sections mix a number style and a currency style. LibreOffice writes
// [$€-407]#,##0.00;[Red]-#,##0.00 as a number style (the negative part) with a map to a currency style, and
// #,##0.00;\(#,##0.00\)\ [$€-407] as a currency style with a map to a number style. The kind of the main style then
// differs from the cell's office:value-type, and the format must stay, as LibreOffice keeps it.

#include "gtest/gtest.h"

#include "common.h"

#include <regex>
#include <string>

namespace
{
std::wstring part(const std::wstring& name)
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/number_style_mixed_kinds.ods");
    return dir.empty() ? std::wstring() : read_part(dir, name);
}

// The format code of a cell: its s attribute -> the xf in cellXfs -> numFmtId -> formatCode ("General" for 0).
std::wstring cell_format(const std::wstring& ref)
{
    const std::wstring sheet = part(L"xl/worksheets/sheet1.xml");
    const std::wstring styles = part(L"xl/styles.xml");

    std::wsmatch m;
    if (!std::regex_search(sheet, m, std::wregex(L"<c r=\"" + ref + L"\"[^>]*\\ss=\"(\\d+)\"")))
        return L"<no cell style>";
    size_t xf = std::stoul(m[1].str());

    const size_t xfs = styles.find(L"<cellXfs");
    if (xfs == std::wstring::npos)
        return L"<no cellXfs>";
    size_t pos = styles.find(L"<xf ", xfs);
    for (size_t i = 0; i < xf && pos != std::wstring::npos; ++i)
        pos = styles.find(L"<xf ", pos + 1);
    if (pos == std::wstring::npos)
        return L"<no xf>";
    const std::wstring xfTag = styles.substr(pos, styles.find(L'>', pos) - pos);
    if (!std::regex_search(xfTag, m, std::wregex(L"numFmtId=\"(\\d+)\"")) || m[1].str() == L"0")
        return L"General";

    if (!std::regex_search(styles, m, std::wregex(L"<numFmt numFmtId=\"" + m[1].str() + L"\" formatCode=\"([^\"]*)\"")))
        return L"<no numFmt>";
    return m[1].str();
}
}

// Currency cell, main number style with a map to a currency style: the format was lost (General).
TEST(OdsToXlsxNumberStyleMixedKinds, CurrencyCellKeepsNumberStyleWithCurrencyMap)
{
    ASSERT_FALSE(part(L"xl/styles.xml").empty()) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(cell_format(L"A1"), L"[$€]#,##0.00;[Red]&quot;-&quot;#,##0.00;[$€]#,##0.00");
    EXPECT_EQ(cell_format(L"B1"), cell_format(L"A1"));
}

// Float cell, main currency style with a map to a number style: the format was lost (General).
TEST(OdsToXlsxNumberStyleMixedKinds, FloatCellKeepsCurrencyStyleWithNumberMap)
{
    ASSERT_FALSE(part(L"xl/styles.xml").empty()) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(cell_format(L"A2"), L"#,##0.00;(#,##0.00) [$€];#,##0.00");
    EXPECT_EQ(cell_format(L"B2"), cell_format(L"A2"));
}
