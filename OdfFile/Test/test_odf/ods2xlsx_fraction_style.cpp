// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of number:fraction: the integer part in front of the fraction is '#' or '0', never "General",
// which is no valid Excel code in front of a fraction ("General ?/8").

#include "gtest/gtest.h"

#include "common.h"

#include <regex>
#include <string>

namespace
{
std::wstring part(const std::wstring& name)
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/number_style_fraction.ods");
    return dir.empty() ? std::wstring() : read_part(dir, name);
}

// The format of a cell: its s attribute -> the xf in cellXfs -> numFmtId -> formatCode, or "id <n>" for a built-in format.
std::wstring cell_format(const std::wstring& ref)
{
    const std::wstring sheet = part(L"xl/worksheets/sheet1.xml");
    const std::wstring styles = part(L"xl/styles.xml");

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

// # ?/? stays the built-in format 12. 0 ??/?? is not the built-in format 13 (# ??/??): it shows a 0 in front of a
// fraction below 1, so it keeps its own code.
TEST(OdsToXlsxFractionStyle, BuiltInFractions)
{
    ASSERT_FALSE(part(L"xl/styles.xml").empty()) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(cell_format(L"A1"), L"id 12");
    EXPECT_EQ(cell_format(L"C1"), L"0 ??/??");
}

// A fixed denominator: # ?/8 and 0 ?/4 were "General ?/8" and "General ?/4".
TEST(OdsToXlsxFractionStyle, FixedDenominatorHasAnIntegerPart)
{
    ASSERT_FALSE(part(L"xl/styles.xml").empty()) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(cell_format(L"B1"), L"# ?/8");
    EXPECT_EQ(cell_format(L"D1"), L"0 ?/4");
}

// Without number:min-integer-digits the fraction has no integer part, as in LibreOffice ("General ?/16" before).
TEST(OdsToXlsxFractionStyle, NoIntegerDigitsAttribute)
{
    ASSERT_FALSE(part(L"xl/styles.xml").empty()) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(cell_format(L"E1"), L"?/16");
}

// LibreOffice writes a fixed denominator as number:denominator-value without number:min-denominator-digits; such a
// fraction was read as "General".
TEST(OdsToXlsxFractionStyle, DenominatorValueWithoutDenominatorDigits)
{
    ASSERT_FALSE(part(L"xl/styles.xml").empty()) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(cell_format(L"F1"), L"# ?/8");
    EXPECT_EQ(cell_format(L"G1"), L"?/16");
}
