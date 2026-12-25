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
//   [TableEnd(Two): TE-1 {table: TE-CELL}] TE-AFTER [TableNext(Three): TN-1]
//   TB-BEFORE {table: TB-CELL} [TableBefore(Two): TB-1]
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

// The number of columns of the w:sectPr in a w:p element, "none" when the
// paragraph ends no section.
std::wstring columns_of(const std::wstring& par)
{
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

// The number of columns of the w:sectPr in the paragraph that holds the text.
std::wstring section_columns(const std::wstring& document, const std::wstring& text)
{
    return columns_of(paragraph(document, text));
}

// The number of columns of the w:sectPr in the first paragraph after the table
// whose cell holds the text.
std::wstring columns_after_table(const std::wstring& document, const std::wstring& cell_text)
{
    const size_t at = document.find(L">" + cell_text + L"<");
    if (at == std::wstring::npos)
        return L"(no table)";
    const size_t table_end = document.find(L"</w:tbl>", at);
    if (table_end == std::wstring::npos)
        return L"(no table)";
    const size_t plain = document.find(L"<w:p>", table_end);
    const size_t with_attributes = document.find(L"<w:p ", table_end);
    const size_t begin = plain < with_attributes ? plain : with_attributes;
    if (begin == std::wstring::npos)
        return L"(no paragraph)";
    const size_t end = document.find(L"</w:p>", begin);
    if (end == std::wstring::npos)
        return L"(no paragraph)";
    return columns_of(document.substr(begin, end + 6 - begin));
}

std::wstring document_xml_of(const std::wstring& file)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(file);
    return dir.empty() ? std::wstring() : read_part(dir, L"word/document.xml");
}

// The number of w:sectPr elements in the document.
size_t section_count(const std::wstring& document)
{
    size_t count = 0;
    for (size_t at = document.find(L"<w:sectPr"); at != std::wstring::npos; at = document.find(L"<w:sectPr", at + 1))
        count++;
    return count;
}

// The w:sectPr of the body (the last one, outside every paragraph), "" when there is none.
std::wstring body_section(const std::wstring& document)
{
    const size_t body_end = document.find(L"</w:body>");
    const size_t last_par = document.rfind(L"</w:p>", body_end);
    const size_t last_sect = document.rfind(L"<w:sectPr", body_end);
    if (body_end == std::wstring::npos || last_sect == std::wstring::npos
        || (last_par != std::wstring::npos && last_sect < last_par))
        return L"";
    return document.substr(last_sect, body_end - last_sect);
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

// A section that ends with a table: a table cell cannot hold a w:sectPr, so the
// first paragraph after the table holds the section's one. When that paragraph
// ends a section itself (it is the paragraph before the next section), the
// section's w:sectPr gets a paragraph of its own before it.
TEST(OdtToDocxSectionEnd, SectionEndingWithATable)
{
    const std::wstring document = document_xml();
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(document));

    EXPECT_EQ(section_columns(document, L"TE-1"), L"none");
    EXPECT_EQ(section_columns(document, L"TE-CELL"), L"none");
    EXPECT_EQ(columns_after_table(document, L"TE-CELL"), L"2");
    EXPECT_EQ(section_columns(document, L"TE-AFTER"), L"1");
    EXPECT_EQ(section_columns(document, L"TN-1"), L"3");
}

// A table right before a section: the body before the section ends after the
// table, in a paragraph of its own, and the section keeps its columns.
TEST(OdtToDocxSectionEnd, TableBeforeASection)
{
    const std::wstring document = document_xml();
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed";

    EXPECT_EQ(section_columns(document, L"TB-BEFORE"), L"none");
    EXPECT_EQ(columns_after_table(document, L"TB-CELL"), L"1");
    EXPECT_EQ(section_columns(document, L"TB-1"), L"2");
}

// A section the body ends with: nothing follows it, so the w:sectPr of the body
// has its columns. A w:sectPr in its last paragraph would leave an empty
// one-column section after it, which starts an empty page.
TEST(OdtToDocxSectionEnd, SectionAtTheEndOfTheBody)
{
    const std::wstring document = document_xml_of(L"ExampleFiles/section_at_end.odt");
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(document));

    EXPECT_EQ(section_columns(document, L"BEFORE"), L"1");
    EXPECT_EQ(section_columns(document, L"LAST-1"), L"none");
    EXPECT_EQ(section_columns(document, L"LAST-2"), L"none");
    EXPECT_EQ(section_count(document), 2u);

    const std::wstring body = body_section(document);
    EXPECT_EQ(columns_of(L"<w:p>" + body + L"</w:p>"), L"2") << body;
    EXPECT_NE(body.find(L"<w:type w:val=\"continuous\""), std::wstring::npos) << body;
}

// A body that is one section (the way the editor saves a page with columns):
// the document has one w:sectPr, the body's, with the section's columns.
TEST(OdtToDocxSectionEnd, SectionIsTheWholeBody)
{
    const std::wstring document = document_xml_of(L"ExampleFiles/section_whole_body.odt");
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(document));

    EXPECT_EQ(section_columns(document, L"WHOLE-1"), L"none");
    EXPECT_EQ(section_columns(document, L"WHOLE-2"), L"none");
    EXPECT_EQ(section_count(document), 1u);

    const std::wstring body = body_section(document);
    EXPECT_EQ(columns_of(L"<w:p>" + body + L"</w:p>"), L"2") << body;
}

// Sections nested at the end of the body end with it too: the innermost one
// holds the last paragraph and gives the w:sectPr of the body its columns, and
// a section inside it before that paragraph still ends with its own last
// paragraph:
//   BEFORE [Outer(Two): OUTER-1 [Mid(Three): [Deep(Two): DEEP] MID-1 MID-2]]
TEST(OdtToDocxSectionEnd, NestedSectionsAtTheEndOfTheBody)
{
    const std::wstring document = document_xml_of(L"ExampleFiles/section_nested_at_end.odt");
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(document));

    EXPECT_EQ(section_columns(document, L"BEFORE"), L"1");
    EXPECT_EQ(section_columns(document, L"OUTER-1"), L"2");
    EXPECT_EQ(section_columns(document, L"DEEP"), L"2");
    EXPECT_EQ(section_columns(document, L"MID-1"), L"none");
    EXPECT_EQ(section_columns(document, L"MID-2"), L"none");
    EXPECT_EQ(section_count(document), 4u);

    const std::wstring body = body_section(document);
    EXPECT_EQ(columns_of(L"<w:p>" + body + L"</w:p>"), L"3") << body;
}

// Only the paragraph that ends the section at the end of the body leaves its
// w:sectPr to the body. A section in a list at its end, followed by more list
// paragraphs, ends with its own last paragraph:
//   BEFORE [Last(Two): {list: [InList(Three): IN-LIST], LIST-AFTER}]
// The list opens the section: a paragraph of the section before the inner one
// would end the section there, and nothing resumes it after the inner section.
TEST(OdtToDocxSectionEnd, SectionInAListAtTheEndOfTheBody)
{
    const std::wstring document = document_xml_of(L"ExampleFiles/section_list_at_end.odt");
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(document));

    EXPECT_EQ(section_columns(document, L"BEFORE"), L"1");
    EXPECT_EQ(section_columns(document, L"IN-LIST"), L"3");
    EXPECT_EQ(section_columns(document, L"LIST-AFTER"), L"none");
    EXPECT_EQ(section_count(document), 3u);

    const std::wstring body = body_section(document);
    EXPECT_EQ(columns_of(L"<w:p>" + body + L"</w:p>"), L"2") << body;
}

// A section in a text box of the last paragraph of the section at the end of
// the body ends nothing in the body: the body's w:sectPr still has the columns
// of the section at the end.
//   BEFORE [Last(Two): FRAME-1 FRAME-2{text box: [InFrame(Three): IN-FRAME]}]
TEST(OdtToDocxSectionEnd, SectionInATextBoxAtTheEndOfTheBody)
{
    const std::wstring document = document_xml_of(L"ExampleFiles/section_frame_at_end.odt");
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(document));

    EXPECT_EQ(section_columns(document, L"BEFORE"), L"1");
    EXPECT_EQ(section_columns(document, L"FRAME-1"), L"none");
    EXPECT_EQ(section_columns(document, L"FRAME-2"), L"none");
    EXPECT_EQ(section_count(document), 2u);

    const std::wstring body = body_section(document);
    EXPECT_EQ(columns_of(L"<w:p>" + body + L"</w:p>"), L"2") << body;
}

// A section in a text box ends nothing in the body, also when the paragraph
// that holds the text box is not the one that ends the section at the end of
// the body: here a list paragraph followed by more list paragraphs.
//   BEFORE [Last(Two): {list: LIST-FRAME{text box: [InFrame(Three): IN-FRAME]},
//                             LIST-LAST}]
TEST(OdtToDocxSectionEnd, SectionInATextBoxInAListAtTheEndOfTheBody)
{
    const std::wstring document = document_xml_of(L"ExampleFiles/section_frame_in_list_at_end.odt");
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(document));

    EXPECT_EQ(section_columns(document, L"BEFORE"), L"1");
    EXPECT_EQ(section_columns(document, L"LIST-FRAME"), L"none");
    EXPECT_EQ(section_columns(document, L"IN-FRAME"), L"none");
    EXPECT_EQ(section_columns(document, L"LIST-LAST"), L"none");
    EXPECT_EQ(section_count(document), 2u);

    const std::wstring body = body_section(document);
    EXPECT_EQ(columns_of(L"<w:p>" + body + L"</w:p>"), L"2") << body;
}

// The same with a last paragraph without a paragraph style: the paragraph
// that holds the text box ends nothing either.
//   BEFORE [Last(Two): UNSTYLED-1
//                      UNSTYLED-2{text box: [InFrame(Three): IN-FRAME]}]
TEST(OdtToDocxSectionEnd, SectionInATextBoxOfAnUnstyledParagraphAtTheEndOfTheBody)
{
    const std::wstring document = document_xml_of(L"ExampleFiles/section_frame_unstyled_at_end.odt");
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(document));

    EXPECT_EQ(section_columns(document, L"BEFORE"), L"1");
    EXPECT_EQ(section_columns(document, L"UNSTYLED-1"), L"none");
    EXPECT_EQ(section_columns(document, L"UNSTYLED-2"), L"none");
    EXPECT_EQ(section_count(document), 2u);

    const std::wstring body = body_section(document);
    EXPECT_EQ(columns_of(L"<w:p>" + body + L"</w:p>"), L"2") << body;
}

// A section in a text box of a paragraph that is not the last of its section
// leaves the section to its last paragraph:
//   BEFORE [Mid(Two): FRAME-1{text box: [InFrame(Three): IN-FRAME]} FRAME-LAST]
//   AFTER
TEST(OdtToDocxSectionEnd, SectionInATextBoxBeforeTheLastParagraph)
{
    const std::wstring document = document_xml_of(L"ExampleFiles/section_frame_not_last.odt");
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(document));

    EXPECT_EQ(section_columns(document, L"BEFORE"), L"1");
    EXPECT_EQ(section_columns(document, L"FRAME-1"), L"none");
    EXPECT_EQ(section_columns(document, L"FRAME-LAST"), L"2");
    EXPECT_EQ(section_columns(document, L"AFTER"), L"none");
    EXPECT_EQ(section_count(document), 3u);

    const std::wstring body = body_section(document);
    EXPECT_EQ(columns_of(L"<w:p>" + body + L"</w:p>"), L"1") << body;
}
