// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of literal text in date and time styles: text with letters must be quoted in
// the XLSX format code, or its letters are read as date and time tokens.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
std::wstring styles_xml()
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/number_date_text.ods");
    return dir.empty() ? std::wstring() : read_part(dir, L"xl/styles.xml");
}

bool has_format(const std::wstring& code)
{
    return styles_xml().find(L"formatCode=\"" + code + L"\"") != std::wstring::npos;
}
}

// d " de " mmm " de " yyyy (Spanish long date): unquoted, the d of "de" would be a day.
TEST(OdsToXlsxDateText, LettersInDateTextAreQuoted)
{
    ASSERT_FALSE(styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_format(L"d&quot; de &quot;mmm&quot; de &quot;yyyy")) << styles_xml();
}

// hh:mm " Uhr": unquoted, the h of "Uhr" would be an hour.
TEST(OdsToXlsxDateText, LettersInTimeTextAreQuoted)
{
    ASSERT_FALSE(styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_format(L"hh:mm&quot; Uhr&quot;")) << styles_xml();
}

// dd.mm.yyyy: separators need no quotes and stay as they were.
TEST(OdsToXlsxDateText, SeparatorsStayUnquoted)
{
    ASSERT_FALSE(styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_format(L"dd.mm.yyyy")) << styles_xml();
}

// yyyy "년 " mm "월 " dd "일": text without ASCII letters is no format token and stays unquoted.
TEST(OdsToXlsxDateText, NonAsciiTextStaysUnquoted)
{
    ASSERT_FALSE(styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_format(L"yyyy년 mm월 dd일")) << styles_xml();
}

// d ' a"b ' mm: a quote inside quoted text is closed, escaped and opened again ("\"").
TEST(OdsToXlsxDateText, QuoteInTextIsEscaped)
{
    ASSERT_FALSE(styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_format(L"d&quot; a&quot;\\&quot;&quot;b &quot;mm")) << styles_xml();
}

// yyyy "\"年\"" m "\"月\"" d "\"日\"": Euro-Office's ODS writer saves the quoted text of yyyy"年"m"月"d"日"
// with its quotes; such text is already a format code and stays as it is.
TEST(OdsToXlsxDateText, QuotedTextFromOwnWriterStaysAsItIs)
{
    ASSERT_FALSE(styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_format(L"yyyy&quot;年&quot;m&quot;月&quot;d&quot;日&quot;")) << styles_xml();
}

// hh "\"時\" " mm "\"分\"": quoted parts next to plain characters stay as they are, too.
TEST(OdsToXlsxDateText, QuotedTimeTextWithSpaceStaysAsItIs)
{
    ASSERT_FALSE(styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_format(L"hh&quot;時&quot; mm&quot;分&quot;")) << styles_xml();
}

// d" de "mmmm" de "yyyy as Euro-Office saves it: the quoted text is cut at the d of "de" into
// '" ', day, 'e "'; put together again the parts are the original code.
TEST(OdsToXlsxDateText, QuotedTextCutByOwnWriterStaysAsItIs)
{
    ASSERT_FALSE(styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_format(L"d&quot; de &quot;mmmm&quot; de &quot;yyyy")) << styles_xml();
}

// h:mm AM/PM as Euro-Office saves it: 'AM', '/' and 'PM' as three number:text parts. Put together
// again they are the AM/PM code, not quoted text (the hours are read as hh).
TEST(OdsToXlsxDateText, AmPmPartsFromOwnWriterStayCode)
{
    ASSERT_FALSE(styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_format(L"hh:mm AM/PM")) << styles_xml();
}

// hh:mm:ss a/p: the short marker, in lower case, saved the same way.
TEST(OdsToXlsxDateText, APPartsFromOwnWriterStayCode)
{
    ASSERT_FALSE(styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_format(L"hh:mm:ss a/p")) << styles_xml();
}

// hh:mm " A/P": one number:text element, as LibreOffice writes literal text, stays quoted text.
TEST(OdsToXlsxDateText, APInOneTextStaysText)
{
    ASSERT_FALSE(styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_format(L"hh:mm&quot; A/P&quot;")) << styles_xml();
}

// hh:mm:ss.000 as Euro-Office's ODS writer saves it: seconds, '.', '000'. The zeros are the fraction
// of a second, not text.
TEST(OdsToXlsxDateText, SecondsFractionPartsFromOwnWriterStayCode)
{
    ASSERT_FALSE(styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_format(L"hh:mm:ss.000")) << styles_xml();
}

// dd.mm.yyyy hh:mm:ss.00 as Euro-Office's ODS writer saves it in a date style: seconds, '.00'.
TEST(OdsToXlsxDateText, SecondsFractionTextFromOwnWriterStaysCode)
{
    ASSERT_FALSE(styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_format(L"dd.mm.yyyy hh:mm:ss.00")) << styles_xml();
}

// hh:mm:ss " 00": other text after the seconds stays quoted text.
TEST(OdsToXlsxDateText, OtherTextAfterSecondsStaysText)
{
    ASSERT_FALSE(styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_format(L"hh:mm:ss&quot; 00&quot;")) << styles_xml();
}

// The seconds, '.000 ' and am-pm, as Euro-Office's ODS writer saves m/d/yyyy h:mm:ss.000 AM/PM (here in a
// time style; the reader treats date and time styles alike). The fraction is code, the space after it is text.
TEST(OdsToXlsxDateText, SecondsFractionBeforeAmPmStaysCode)
{
    ASSERT_FALSE(styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_format(L"hh:mm:ss.000 AM/PM")) << styles_xml();
}

// hh:mm:ss.000 dd.mm.yyyy as Euro-Office's ODS writer saves it: seconds, '.000 ', day.
TEST(OdsToXlsxDateText, SecondsFractionBeforeDateStaysCode)
{
    ASSERT_FALSE(styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_format(L"hh:mm:ss.000 dd.mm.yyyy")) << styles_xml();
}

// hh:mm:ss ",000" and hh:mm:ss ".5": only a '.' and zeros are a fraction; other text stays quoted.
TEST(OdsToXlsxDateText, OtherDigitsAfterSecondsStayText)
{
    ASSERT_FALSE(styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_format(L"hh:mm:ss&quot;,000&quot;")) << styles_xml();
    EXPECT_TRUE(has_format(L"hh:mm:ss&quot;.5&quot;")) << styles_xml();
}

namespace
{
std::wstring legacy_styles_xml()
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/number_time_legacy_text.ods");
    return dir.empty() ? std::wstring() : read_part(dir, L"xl/styles.xml");
}

bool has_legacy_format(const std::wstring& code)
{
    return legacy_styles_xml().find(L"formatCode=\"" + code + L"\"") != std::wstring::npos;
}
}

// Time styles as Euro-Office's ODS writer saved them: the built-in format 22 (m/d/yy h:mm) as minutes, '/', 'd',
// '/', 'yy', ' ', hours, ':', minutes; d hh:mm:ss as 'd', ' ', hours, ...; HH:MM:SS as text only. The day and year
// letters, and the letters of a time style without any time part, are format code as before, not quoted text.
TEST(OdsToXlsxDateText, DateLettersSavedInTimeStyleStayCode)
{
    ASSERT_FALSE(legacy_styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_legacy_format(L"mm/d/yy hh:mm")) << legacy_styles_xml();
    EXPECT_TRUE(has_legacy_format(L"d hh:mm:ss")) << legacy_styles_xml();
    EXPECT_TRUE(has_legacy_format(L"HH:MM:SS")) << legacy_styles_xml();
}

// Other letters in a time style with time parts stay quoted text: hours, ':', minutes, ' ', 'H' is hh:mm "H",
// hours, 'h', ':', minutes (a quoted lower-case letter before the colon) is hh"h":mm, and one text 'AM/PM' or 'A/P'
// (a quoted literal) is no AM/PM marker.
TEST(OdsToXlsxDateText, TimeLettersNextToTimePartsStayText)
{
    ASSERT_FALSE(legacy_styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_legacy_format(L"hh:mm &quot;H&quot;")) << legacy_styles_xml();
    EXPECT_TRUE(has_legacy_format(L"hh&quot;h&quot;:mm")) << legacy_styles_xml();
    EXPECT_TRUE(has_legacy_format(L"hh:mm:ss &quot;AM/PM&quot;")) << legacy_styles_xml();
    EXPECT_TRUE(has_legacy_format(L"hh:mm:ss&quot;A/P&quot;")) << legacy_styles_xml();
}

// The upper-case parts of a mixed-case time code as the ODS writer saves a time style: HH:mm:ss as 'HH',
// ':', minutes, ':', seconds; hh:MM:ss with 'MM' as text. mm:SS with 'SS' as text is the same shape on
// the other side of the ':'. A run of one upper-case time letter next to a ':' text is format code, so
// the hours, minutes and seconds come back.
TEST(OdsToXlsxDateText, TimeLettersNextToColonStayCode)
{
    ASSERT_FALSE(legacy_styles_xml().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_legacy_format(L"HH:mm:ss")) << legacy_styles_xml();
    EXPECT_TRUE(has_legacy_format(L"hh:MM:ss")) << legacy_styles_xml();
    EXPECT_TRUE(has_legacy_format(L"mm:SS")) << legacy_styles_xml();
}
