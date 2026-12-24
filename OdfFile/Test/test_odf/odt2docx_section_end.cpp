// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX conversion of where a section (text:section) ends: a DOCX section
// ends with the paragraph that holds its w:sectPr, so the w:sectPr of a section
// goes into the section's last paragraph, and the paragraph before a section
// ends the part of the body before it.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
// The fixture's body, every paragraph with a style; sections "Two" have two
// columns, sections "Three" three:
//   BEFORE [First(Two): FIRST-1 FIRST-2] AFTER-1 AFTER-2 AFTER-3
//   [Left(Two): LEFT][Right(Three): RIGHT] TAIL
//   [Outer(Two): OUTER-1 [Inner(Three): INNER] OUTER-2] END
std::wstring document_xml()
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/section_end.odt");
    return dir.empty() ? std::wstring() : read_part(dir, L"word/document.xml");
}

// The w:p element of the body that holds the text, or "" when there is none.
std::wstring paragraph(const std::wstring& document, const std::wstring& text)
{
    const size_t at = document.find(L">" + text + L"<");
    if (at == std::wstring::npos)
        return L"";
    const size_t plain = document.rfind(L"<w:p>", at);
    const size_t with_attributes = document.rfind(L"<w:p ", at);
    size_t begin = plain;
    if (begin == std::wstring::npos || (with_attributes != std::wstring::npos && with_attributes > begin))
        begin = with_attributes;
    const size_t end = document.find(L"</w:p>", at);
    if (begin == std::wstring::npos || end == std::wstring::npos)
        return L"";
    return document.substr(begin, end + 6 - begin);
}

// The number of columns of the w:sectPr in the paragraph that holds the text,
// "none" when the paragraph ends no section.
std::wstring section_columns(const std::wstring& document, const std::wstring& text)
{
    const std::wstring par = paragraph(document, text);
    if (par.empty())
        return L"(no paragraph)";
    const size_t sect = par.find(L"<w:sectPr");
    if (sect == std::wstring::npos)
        return L"none";
    const size_t cols = par.find(L"<w:cols ", sect);
    if (cols == std::wstring::npos)
        return L"(no w:cols)";
    const size_t num = par.find(L" w:num=\"", cols);
    if (num == std::wstring::npos || num > par.find(L">", cols))
        return L"1";
    const size_t begin = num + 8;
    return par.substr(begin, par.find(L"\"", begin) - begin);
}
}

// The last paragraph of a section ends it, not the paragraph after the section,
// which would be laid out in the section's columns.
TEST(OdtToDocxSectionEnd, LastParagraphEndsTheSection)
{
    const std::wstring document = document_xml();
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(document));

    EXPECT_EQ(section_columns(document, L"BEFORE"), L"1");
    EXPECT_EQ(section_columns(document, L"FIRST-1"), L"none");
    EXPECT_EQ(section_columns(document, L"FIRST-2"), L"2");
    EXPECT_EQ(section_columns(document, L"AFTER-1"), L"none");
}

// After a section the body goes on: only the paragraph before the next section
// ends a section, the others are plain paragraphs.
TEST(OdtToDocxSectionEnd, BodyGoesOnAfterASection)
{
    const std::wstring document = document_xml();
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed";

    EXPECT_EQ(section_columns(document, L"AFTER-2"), L"none");
    EXPECT_EQ(section_columns(document, L"AFTER-3"), L"1");
    EXPECT_EQ(section_columns(document, L"END"), L"none");
}

// A section directly after another one: each keeps its own columns, and the body
// after them has one column again.
TEST(OdtToDocxSectionEnd, AdjacentSectionsKeepTheirColumns)
{
    const std::wstring document = document_xml();
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed";

    EXPECT_EQ(section_columns(document, L"LEFT"), L"2");
    EXPECT_EQ(section_columns(document, L"RIGHT"), L"3");
    EXPECT_EQ(section_columns(document, L"TAIL"), L"1");
}

// A section inside a section: the inner one keeps its columns, and the w:sectPr
// of the body (the last one of the document) has the page's single column.
TEST(OdtToDocxSectionEnd, NestedSection)
{
    const std::wstring document = document_xml();
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed";

    EXPECT_EQ(section_columns(document, L"OUTER-1"), L"2");
    EXPECT_EQ(section_columns(document, L"INNER"), L"3");

    const size_t body_end = document.find(L"</w:body>");
    const size_t last_sect = document.rfind(L"<w:sectPr", body_end);
    ASSERT_NE(last_sect, std::wstring::npos);
    const size_t cols = document.find(L"<w:cols ", last_sect);
    ASSERT_NE(cols, std::wstring::npos);
    const std::wstring tag = document.substr(cols, document.find(L">", cols) + 1 - cols);
    EXPECT_NE(tag.find(L" w:num=\"1\""), std::wstring::npos) << tag;
}
