// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of the cached text result of a formula cell that holds a CR (CHAR(13)). An XML parser
// reads a raw CR as a line feed, so the CR must be written as a character reference to stay a CR. A line feed is
// written as a character reference too, as in the shared strings; results without a line break are unchanged.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
const std::wstring& out_dir()
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/cell_formula_result_carriage_return.ods");
    return dir;
}

// The text of the <v> element of one cell ("A1") of the first sheet, as written (not decoded).
std::wstring cell_value(const std::wstring& ref)
{
    const std::wstring xml = out_dir().empty() ? std::wstring() : read_part(out_dir(), L"xl/worksheets/sheet1.xml");
    const size_t cell = xml.find(L"<c r=\"" + ref + L"\"");
    if (cell == std::wstring::npos)
        return L"<no cell>";
    const size_t cell_end = xml.find(L"</c>", cell);
    const size_t v = xml.find(L"<v>", cell);
    if (v == std::wstring::npos || cell_end == std::wstring::npos || v > cell_end)
        return L"<no v>";
    const size_t v_end = xml.find(L"</v>", v);
    if (v_end == std::wstring::npos || v_end > cell_end)
        return L"<no v>";
    return xml.substr(v + 3, v_end - v - 3);
}

std::string visible(const std::wstring& text)
{
    std::string out;
    for (wchar_t c : text)
    {
        if (c == L'\r')
            out += "\\r";
        else if (c == L'\n')
            out += "\\n";
        else
            out += static_cast<char>(c < 0x80 ? c : '?');
    }
    return out;
}
}

TEST(OdsToXlsxFormulaResultCarriageReturn, CarriageReturnIsWrittenAsCharacterReference)
{
    ASSERT_FALSE(out_dir().empty()) << "ODS -> XLSX conversion failed";
    const std::wstring value = cell_value(L"A1");
    EXPECT_EQ(value, L"a&#xD;b") << visible(value);
}

TEST(OdsToXlsxFormulaResultCarriageReturn, LineFeedIsWrittenAsCharacterReference)
{
    ASSERT_FALSE(out_dir().empty()) << "ODS -> XLSX conversion failed";
    const std::wstring value = cell_value(L"A2");
    EXPECT_EQ(value, L"c&#xA;d") << visible(value);
}

TEST(OdsToXlsxFormulaResultCarriageReturn, ResultWithoutLineBreakIsUnchanged)
{
    ASSERT_FALSE(out_dir().empty()) << "ODS -> XLSX conversion failed";
    const std::wstring value = cell_value(L"A3");
    EXPECT_EQ(value, L"plain") << visible(value);
}
