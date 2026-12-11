// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of number style digit counts (min-integer-digits, decimal-places, min-exponent-digits,
// min-numerator-digits) and of number:denominator-value. A count becomes a run of '0' or '?' in the Excel format code, so it
// is kept in 0..30; a fixed denominator is written only in 1..99999, otherwise the fraction gets '?' digits.

#include "gtest/gtest.h"

#include "common.h"

#include <regex>
#include <string>
#include <tuple>
#include <utility>

namespace
{
// Converts the fixture once and returns its sheet and styles parts (empty when the conversion failed).
std::pair<std::wstring, std::wstring> sheet_and_styles(const std::wstring& file)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/" + file);
    if (dir.empty())
        return {};
    return {read_part(dir, L"xl/worksheets/sheet1.xml"), read_part(dir, L"xl/styles.xml")};
}

// The format of a cell: its s attribute -> the xf in cellXfs -> numFmtId -> formatCode, or "id <n>" for a built-in format.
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

class OdsToXlsxNumberDigitBounds : public ::testing::Test
{
protected:
    static void SetUpTestSuite()
    {
        std::tie(sheet, styles) = sheet_and_styles(L"number_style_digit_bounds.ods");
    }
    static std::wstring format(const std::wstring& ref) { return cell_format(sheet, styles, ref); }
    static std::wstring sheet;
    static std::wstring styles;
};
std::wstring OdsToXlsxNumberDigitBounds::sheet;
std::wstring OdsToXlsxNumberDigitBounds::styles;
}

// min-numerator-digits="1000" with a fixed denominator wrote 1000 '?' (a value of 50000000 made x2t use about 1.6 GB).
TEST_F(OdsToXlsxNumberDigitBounds, NumeratorDigits)
{
    ASSERT_FALSE(styles.empty()) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(format(L"A1"), L"# " + std::wstring(30, L'?') + L"/8");
}

TEST_F(OdsToXlsxNumberDigitBounds, IntegerAndDecimalDigits)
{
    ASSERT_FALSE(styles.empty()) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(format(L"B1"), std::wstring(30, L'0') + L"." + std::wstring(30, L'0'));
}

TEST_F(OdsToXlsxNumberDigitBounds, ExponentDigits)
{
    ASSERT_FALSE(styles.empty()) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(format(L"C1"), L"0.00E+" + std::wstring(30, L'0'));
}

// denominator-value 0, 2147483647 and -3 were written as they are ("# ?/0"); now the fraction gets '?' digits, which
// are the built-in fractions # ?/? (12) and # ??/?? (13).
TEST_F(OdsToXlsxNumberDigitBounds, DenominatorValueOutOfRange)
{
    ASSERT_FALSE(styles.empty()) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(format(L"D1"), L"id 12");
    EXPECT_EQ(format(L"E1"), L"id 13");
    EXPECT_EQ(format(L"F1"), L"id 12");
}

TEST_F(OdsToXlsxNumberDigitBounds, DenominatorValueInRange)
{
    ASSERT_FALSE(styles.empty()) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(format(L"G1"), L"# ??/100");
}

// A negative min-integer-digits made std::wstring throw (length_error), and the conversion failed.
TEST(OdsToXlsxNumberNegativeDigits, IntegerDigits)
{
    std::wstring sheet, styles;
    std::tie(sheet, styles) = sheet_and_styles(L"number_style_negative_digits.ods");
    ASSERT_FALSE(styles.empty()) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(cell_format(sheet, styles, L"A1"), L".00");
}
