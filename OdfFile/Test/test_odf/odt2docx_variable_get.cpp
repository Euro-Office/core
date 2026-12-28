// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX conversion of text:variable-get: the value the producer cached
// in the element is the text the reader sees, in the body and in a page
// header, with the formatting of the enclosing span.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
std::wstring part(const std::wstring& name)
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/variable_get.odt");
    return dir.empty() ? std::wstring() : read_part(dir, name);
}

// The w:p element that holds the given text.
std::wstring paragraph_with(const std::wstring& xml, const std::wstring& text)
{
    const size_t at = xml.find(text);
    if (at == std::wstring::npos)
        return L"";
    const size_t begin = xml.rfind(L"<w:p>", at);
    const size_t end   = xml.find(L"</w:p>", at);
    if (begin == std::wstring::npos || end == std::wstring::npos)
        return L"";
    return xml.substr(begin, end + 6 - begin);
}

// The w:r element that holds the given text.
std::wstring run_with(const std::wstring& xml, const std::wstring& text)
{
    const size_t at = xml.find(text);
    if (at == std::wstring::npos)
        return L"";
    const size_t begin = xml.rfind(L"<w:r>", at);
    const size_t end   = xml.find(L"</w:r>", at);
    if (begin == std::wstring::npos || end == std::wstring::npos)
        return L"";
    return xml.substr(begin, end + 6 - begin);
}
}

// A numeric variable inside a bold span: "123" in a bold run of its paragraph.
TEST(OdtToDocxVariableGet, KeepsTheValueInTheBody)
{
    const std::wstring document = part(L"word/document.xml");
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(document));

    const std::wstring paragraph = paragraph_with(document, L"Inserting variable");
    ASSERT_FALSE(paragraph.empty()) << document;
    const std::wstring run = run_with(paragraph, L">123<");
    ASSERT_FALSE(run.empty()) << paragraph;
    EXPECT_NE(run.find(L"<w:b/>"), std::wstring::npos) << run;
}

// A string variable whose value holds an ampersand.
TEST(OdtToDocxVariableGet, EscapesTheValue)
{
    const std::wstring document = part(L"word/document.xml");
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed";
    const std::wstring paragraph = paragraph_with(document, L"String: ");
    ASSERT_FALSE(paragraph.empty()) << document;
    EXPECT_NE(paragraph.find(L">Header &amp; value<"), std::wstring::npos) << paragraph;
    EXPECT_NE(paragraph.find(L"END"), std::wstring::npos) << paragraph;
}

// A variable in a page header, where documents keep their number, title or name.
TEST(OdtToDocxVariableGet, KeepsTheValueInAPageHeader)
{
    const std::wstring header = part(L"word/header1.xml");
    ASSERT_FALSE(header.empty());
    EXPECT_TRUE(is_well_formed(header));
    const std::wstring paragraph = paragraph_with(header, L"HEADER");
    ASSERT_FALSE(paragraph.empty()) << header;
    EXPECT_NE(paragraph.find(L">Header value<"), std::wstring::npos) << paragraph;
}

// A span with a common character style: the value stays in the span's styled run, and so
// does the text after it.
TEST(OdtToDocxVariableGet, KeepsTheCharacterStyleOfTheSpan)
{
    const std::wstring document = part(L"word/document.xml");
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed";
    const std::wstring paragraph = paragraph_with(document, L"Styled: ");
    ASSERT_FALSE(paragraph.empty()) << document;
    const std::wstring value = run_with(paragraph, L">123<");
    ASSERT_FALSE(value.empty()) << paragraph;
    EXPECT_NE(value.find(L"<w:rStyle "), std::wstring::npos) << value;
    const std::wstring tail = run_with(paragraph, L" y<");
    ASSERT_FALSE(tail.empty()) << paragraph;
    EXPECT_NE(tail.find(L"<w:rStyle "), std::wstring::npos) << tail;
}
