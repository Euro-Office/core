// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of a style:map condition with many blanks: the blanks are removed in one pass. Removing them one
// by one moved the rest of the string each time, and a condition with millions of spaces took minutes to convert.

#include "gtest/gtest.h"

#include "common.h"

#include <chrono>
#include <regex>
#include <string>

namespace
{
// The format code of a cell: its s attribute -> the xf in cellXfs -> numFmtId -> formatCode, or "id <n>" for a built-in one.
std::wstring cell_format(const std::wstring& sheet, const std::wstring& styles, const std::wstring& ref)
{
    std::wsmatch m;
    if (!std::regex_search(sheet, m, std::wregex(L"<c r=\"" + ref + L"\"[^>]*\\ss=\"(\\d+)\"")))
        return L"<no cell style>";
    const size_t xf = std::stoul(m[1].str());

    const size_t xfs = styles.find(L"<cellXfs");
    if (xfs == std::wstring::npos)
        return L"<no cellXfs>";
    size_t pos = styles.find(L"<xf ", xfs);
    for (size_t i = 0; i < xf && pos != std::wstring::npos; ++i)
        pos = styles.find(L"<xf ", pos + 1);
    if (pos == std::wstring::npos)
        return L"<no xf>";
    const std::wstring xfTag = styles.substr(pos, styles.find(L'>', pos) - pos);
    if (!std::regex_search(xfTag, m, std::wregex(L"numFmtId=\"(\\d+)\"")))
        return L"<no numFmtId>";
    const std::wstring id = m[1].str();
    if (!std::regex_search(styles, m, std::wregex(L"<numFmt numFmtId=\"" + id + L"\" formatCode=\"([^\"]*)\"")))
        return L"id " + id;
    return m[1].str();
}
}

// A1: "value()" + 2,000,000 spaces and 8 tabs + ">=   0"; B1: the same style with "value()>=0". Both give the same code,
// and the conversion is fast (it took about a minute before).
TEST(OdsToXlsxStyleMapConditionBlanks, ManyBlanksConvertQuickly)
{
    const auto start = std::chrono::steady_clock::now();
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/number_style_map_condition_blanks.ods");
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - start).count();
    ASSERT_FALSE(dir.empty()) << "ODS -> XLSX conversion failed";
    EXPECT_LT(seconds, 10) << "conversion took " << seconds << " s";

    const std::wstring sheet = read_part(dir, L"xl/worksheets/sheet1.xml");
    const std::wstring styles = read_part(dir, L"xl/styles.xml");
    const std::wstring control = cell_format(sheet, styles, L"B1");
    EXPECT_NE(control.find(L';'), std::wstring::npos) << "control: the map gives its own section: " << control;
    EXPECT_EQ(cell_format(sheet, styles, L"A1"), control);
}
