// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of number styles whose style:map conditions are not one of value()>0, >=0, <0, <=0, =0:
// each map becomes an Excel conditional section, in map order, with the main style last (as LibreOffice reads them).
// N1 and N2 are what the XLSX -> ODS writer emits for [<>0]0;"zero" and [>100]0;[<-100]-0.

#include "gtest/gtest.h"

#include "common.h"

#include <regex>
#include <string>

namespace
{
std::wstring part(const std::wstring& name)
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/number_style_map_conditions.ods");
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

// value()!=0 -> "0", main "zero": the number part was lost, every cell showed "zero".
TEST(OdsToXlsxStyleMapConditions, NotEqualKeepsItsSection)
{
    ASSERT_FALSE(part(L"xl/styles.xml").empty()) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(cell_format(L"A1"), L"[&lt;&gt;0]0;&quot;zero&quot;");
}

// value()>100 -> "0", main "-0": the section for numbers above 100 was lost, 500 showed as -500.
TEST(OdsToXlsxStyleMapConditions, GreaterThanLimitKeepsItsSection)
{
    ASSERT_FALSE(part(L"xl/styles.xml").empty()) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(cell_format(L"B1"), L"[&gt;100]0;&quot;-&quot;0");
}

// Two maps (one written with blanks, "value() > 100") keep their order, the main style is the last section.
TEST(OdsToXlsxStyleMapConditions, TwoMapsInOrderThenMainStyle)
{
    ASSERT_FALSE(part(L"xl/styles.xml").empty()) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(cell_format(L"A2"), L"[&gt;100]0.0;[&lt;-100]&quot;-&quot;0.00;0");
}

// A limit that is no plain decimal number (1E3) has no Excel condition: the main style alone, as before.
TEST(OdsToXlsxStyleMapConditions, LimitThatIsNoPlainNumberKeepsTheMainStyle)
{
    ASSERT_FALSE(part(L"xl/styles.xml").empty()) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(cell_format(L"B2"), L"0.0");
}
