// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX of a tracked insertion that spans several paragraphs.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
// True if the w:ins tag at pos is an empty element: an inserted paragraph mark in w:pPr/w:rPr, not a run insertion.
bool is_mark(const std::wstring& document, size_t pos)
{
    const size_t end = document.find(L'>', pos);
    return end != std::wstring::npos && document[end - 1] == L'/';
}

// True if the run text sits inside an open w:ins.
bool is_inserted(const std::wstring& document, size_t text)
{
    size_t open = document.rfind(L"<w:ins ", text);
    while (open != std::wstring::npos && is_mark(document, open))
        open = open == 0 ? std::wstring::npos : document.rfind(L"<w:ins ", open - 1);
    const size_t close = document.rfind(L"</w:ins>", text);
    return open != std::wstring::npos && (close == std::wstring::npos || close < open);
}
}

// The insertion starts in the middle of the first paragraph and ends in the middle of the third. The text of the
// second and third paragraph is part of it too, not only the text of the first; the text before the start mark,
// after the end mark and in the last paragraph is not.
TEST(OdtToDocxTrackedInsertionParagraphs, EveryParagraphOfTheInsertionIsInserted)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/tracked_insertion_paragraphs.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";
    const std::wstring document = read_part(dir, L"word/document.xml");
    ASSERT_FALSE(document.empty()) << "word/document.xml is missing";
    EXPECT_TRUE(is_well_formed(document)) << document.substr(0, 3000);

    for (const wchar_t* text : {L">inserted one</w:t>", L">inserted </w:t>", L">two</w:t>", L">inserted three</w:t>"})
    {
        const size_t pos = document.find(text);
        ASSERT_NE(pos, std::wstring::npos) << "missing text " << text;
        EXPECT_TRUE(is_inserted(document, pos)) << "not inserted: " << text << "\n" << document.substr(0, 3000);
    }
    for (const wchar_t* text : {L">Before </w:t>", L"> after</w:t>", L">control</w:t>"})
    {
        const size_t pos = document.find(text);
        ASSERT_NE(pos, std::wstring::npos) << "missing text " << text;
        EXPECT_FALSE(is_inserted(document, pos)) << "inserted: " << text << "\n" << document.substr(0, 3000);
    }

    // All parts of the insertion carry its author, and every w:ins is closed.
    size_t opens = 0, closes = 0;
    for (size_t pos = document.find(L"<w:ins "); pos != std::wstring::npos; pos = document.find(L"<w:ins ", pos + 1))
    {
        if (!is_mark(document, pos))
            ++opens;
        const std::wstring tag = document.substr(pos, document.find(L'>', pos) - pos);
        EXPECT_NE(tag.find(L"w:author=\"Ann\""), std::wstring::npos) << tag;
    }
    for (size_t pos = document.find(L"</w:ins>"); pos != std::wstring::npos; pos = document.find(L"</w:ins>", pos + 1))
        ++closes;
    EXPECT_GE(opens, 4u) << document.substr(0, 3000);
    EXPECT_EQ(closes, opens) << document.substr(0, 3000);

    // The second paragraph lies inside the insertion as a whole: its paragraph mark stays marked as inserted.
    const size_t two = document.find(L">two</w:t>");
    const size_t para = document.rfind(L"<w:p>", two);
    ASSERT_NE(para, std::wstring::npos);
    const size_t ppr_end = document.find(L"</w:pPr>", para);
    ASSERT_NE(ppr_end, std::wstring::npos);
    ASSERT_LT(ppr_end, two);
    const size_t mark = document.find(L"<w:ins ", para);
    EXPECT_TRUE(mark < ppr_end && is_mark(document, mark))
        << "paragraph mark not inserted\n" << document.substr(0, 3000);
}

// The insertion continues from the first paragraph into the second, and a deletion whose marks lie outside the
// paragraphs covers the second paragraph: both are written around the same run, and they close in reverse order.
TEST(OdtToDocxTrackedInsertionParagraphs, InsertionAndDeletionAroundOneRunAreNested)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/tracked_insertion_deletion_runs.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";
    const std::wstring document = read_part(dir, L"word/document.xml");
    ASSERT_FALSE(document.empty()) << "word/document.xml is missing";
    EXPECT_TRUE(is_well_formed(document)) << document.substr(0, 3000);

    const size_t pos = document.find(L">inserted and deleted<");
    ASSERT_NE(pos, std::wstring::npos) << "missing text\n" << document.substr(0, 3000);
    EXPECT_TRUE(is_inserted(document, pos)) << document.substr(0, 3000);
    const size_t del = document.rfind(L"<w:del ", pos);
    const size_t del_close = document.rfind(L"</w:del>", pos);
    EXPECT_TRUE(del != std::wstring::npos && (del_close == std::wstring::npos || del_close < del))
        << "not deleted\n" << document.substr(0, 3000);
}

// A footnote, an endnote and a comment each hold an insertion from the middle of their first paragraph to the middle
// of their second. Each part stays well-formed, the text of both paragraphs inside the insertion is inserted, and the
// text before the start mark, after the end mark and in the body is not.
TEST(OdtToDocxTrackedInsertionParagraphs, InsertionOverParagraphsOfNotesAndComments)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/tracked_insertion_note_paragraphs.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";

    struct Part { const wchar_t* name; const wchar_t* prefix; };
    for (const Part& part : {Part{L"word/footnotes.xml", L"foot"}, Part{L"word/endnotes.xml", L"end"},
                             Part{L"word/comments.xml", L"comment"}})
    {
        const std::wstring xml = read_part(dir, part.name);
        ASSERT_FALSE(xml.empty()) << part.name << " is missing";
        EXPECT_TRUE(is_well_formed(xml)) << part.name << "\n" << xml.substr(0, 3000);

        const std::wstring prefix = part.prefix;
        for (const std::wstring& text : {L">" + prefix + L" one</w:t>", L">" + prefix + L" two</w:t>"})
        {
            const size_t pos = xml.find(text);
            ASSERT_NE(pos, std::wstring::npos) << part.name << ": missing text " << text;
            EXPECT_TRUE(is_inserted(xml, pos))
                << part.name << ": not inserted: " << text << "\n" << xml.substr(0, 3000);
        }
        for (const std::wstring& text : {L">" + prefix + L" before </w:t>", L"> " + prefix + L" after</w:t>"})
        {
            const size_t pos = xml.find(text);
            ASSERT_NE(pos, std::wstring::npos) << part.name << ": missing text " << text;
            EXPECT_FALSE(is_inserted(xml, pos)) << part.name << ": inserted: " << text << "\n" << xml.substr(0, 3000);
        }
    }

    const std::wstring document = read_part(dir, L"word/document.xml");
    ASSERT_FALSE(document.empty()) << "word/document.xml is missing";
    EXPECT_TRUE(is_well_formed(document)) << document.substr(0, 3000);
    EXPECT_EQ(document.find(L"<w:ins"), std::wstring::npos) << "body text inserted\n" << document.substr(0, 3000);
}

// A comment inside a footnote has its own changes: the end of its paragraph and its runs must not close the insertion
// of the footnote around it. Footnote 1 holds an insertion inside one paragraph with a comment in it, footnote 2 an
// insertion over two paragraphs with a comment in the second.
TEST(OdtToDocxTrackedInsertionParagraphs, CommentInsideFootnoteInsertionKeepsItsOwnChanges)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/tracked_insertion_comment_in_footnote.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring footnotes = read_part(dir, L"word/footnotes.xml");
    ASSERT_FALSE(footnotes.empty()) << "word/footnotes.xml is missing";
    EXPECT_TRUE(is_well_formed(footnotes)) << footnotes.substr(0, 3000);
    for (const wchar_t* text : {L">bravo</w:t>", L">charlie</w:t>", L">foxtrot</w:t>", L">golf</w:t>", L">hotel</w:t>"})
    {
        const size_t pos = footnotes.find(text);
        ASSERT_NE(pos, std::wstring::npos) << "missing text " << text;
        EXPECT_TRUE(is_inserted(footnotes, pos)) << "not inserted: " << text << "\n" << footnotes.substr(0, 3000);
    }
    for (const wchar_t* text : {L">alpha </w:t>", L"> delta</w:t>", L">echo </w:t>", L"> india</w:t>"})
    {
        const size_t pos = footnotes.find(text);
        ASSERT_NE(pos, std::wstring::npos) << "missing text " << text;
        EXPECT_FALSE(is_inserted(footnotes, pos)) << "inserted: " << text << "\n" << footnotes.substr(0, 3000);
    }

    const std::wstring comments = read_part(dir, L"word/comments.xml");
    ASSERT_FALSE(comments.empty()) << "word/comments.xml is missing";
    EXPECT_TRUE(is_well_formed(comments)) << comments.substr(0, 3000);
    EXPECT_NE(comments.find(L">comment one</w:t>"), std::wstring::npos) << comments.substr(0, 3000);
    EXPECT_NE(comments.find(L">comment two</w:t>"), std::wstring::npos) << comments.substr(0, 3000);
    EXPECT_EQ(comments.find(L"w:ins"), std::wstring::npos) << "comment text inserted\n" << comments.substr(0, 3000);
}

// A comment that holds another comment is still a comment after the inner one ends: the body insertion around it, which
// continues from the previous paragraph, is written neither into the comment nor closed a second time in the body.
TEST(OdtToDocxTrackedInsertionParagraphs, NestedCommentLeavesTheBodyInsertionAlone)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/tracked_insertion_nested_comment.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring document = read_part(dir, L"word/document.xml");
    ASSERT_FALSE(document.empty()) << "word/document.xml is missing";
    EXPECT_TRUE(is_well_formed(document)) << document.substr(0, 3000);
    for (const wchar_t* text : {L">two</w:t>", L">three</w:t>"})
    {
        const size_t pos = document.find(text);
        ASSERT_NE(pos, std::wstring::npos) << "missing text " << text;
        EXPECT_TRUE(is_inserted(document, pos)) << "not inserted: " << text << "\n" << document.substr(0, 3000);
    }
    for (const wchar_t* text : {L">one </w:t>", L"> four</w:t>"})
    {
        const size_t pos = document.find(text);
        ASSERT_NE(pos, std::wstring::npos) << "missing text " << text;
        EXPECT_FALSE(is_inserted(document, pos)) << "inserted: " << text << "\n" << document.substr(0, 3000);
    }

    const std::wstring comments = read_part(dir, L"word/comments.xml");
    ASSERT_FALSE(comments.empty()) << "word/comments.xml is missing";
    EXPECT_TRUE(is_well_formed(comments)) << comments.substr(0, 3000);
    for (const wchar_t* text : {L">outer</w:t>", L">inner</w:t>", L">after</w:t>"})
        EXPECT_NE(comments.find(text), std::wstring::npos)
            << "missing text " << text << "\n" << comments.substr(0, 3000);
    EXPECT_EQ(comments.find(L"w:ins"), std::wstring::npos) << "comment text inserted\n" << comments.substr(0, 3000);
}
