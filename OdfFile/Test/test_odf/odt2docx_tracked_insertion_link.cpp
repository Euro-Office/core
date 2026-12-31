// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX of a tracked insertion whose start and end lie on different sides of a link boundary.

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

// True if pos lies inside an open w:ins.
bool is_inserted(const std::wstring& document, size_t pos)
{
    size_t open = document.rfind(L"<w:ins ", pos);
    while (open != std::wstring::npos && is_mark(document, open))
        open = open == 0 ? std::wstring::npos : document.rfind(L"<w:ins ", open - 1);
    const size_t close = document.rfind(L"</w:ins>", pos);
    return open != std::wstring::npos && (close == std::wstring::npos || close < open);
}

// True if pos lies inside an open w:hyperlink.
bool is_in_link(const std::wstring& document, size_t pos)
{
    const size_t open = document.rfind(L"<w:hyperlink ", pos);
    const size_t close = document.rfind(L"</w:hyperlink>", pos);
    return open != std::wstring::npos && (close == std::wstring::npos || close < open);
}

// True if the paragraph that holds pos has an inserted paragraph mark.
bool has_inserted_mark(const std::wstring& document, size_t pos)
{
    const size_t para = document.rfind(L"<w:p>", pos);
    if (para == std::wstring::npos)
        return false;
    const size_t ppr_end = document.find(L"</w:pPr>", para);
    if (ppr_end == std::wstring::npos || ppr_end > pos)
        return false;
    const size_t mark = document.find(L"<w:ins ", para);
    return mark < ppr_end && is_mark(document, mark);
}

std::wstring convert_document(const wchar_t* file = L"ExampleFiles/tracked_insertion_link_boundary.odt")
{
    const std::wstring dir = convert_odf_to_ooxml_dir(file);
    if (dir.empty())
        return L"";
    return read_part(dir, L"word/document.xml");
}
}

// One insertion per paragraph: from before a link to inside it, from inside a link to after it, from inside one link
// to inside the next, around a whole link (control), and from inside a link into the next paragraph. The document
// stays well-formed, exactly the words between the change marks are inserted, the link words stay in their link, and
// no link starts or ends inside an open w:ins (w:ins cannot hold a w:hyperlink).
TEST(OdtToDocxTrackedInsertionLink, InsertionAcrossLinkBoundaryIsWellFormed)
{
    const std::wstring document = convert_document();
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed or word/document.xml is missing";
    EXPECT_TRUE(is_well_formed(document)) << document.substr(0, 4000);

    for (const wchar_t* word : {L">bravo", L">charlie", L">golf", L"> hotel", L">kilo", L"> lima", L">mike", L">papa",
                                L">quebec", L"> romeo", L">uniform", L"> victor", L">whiskey", L">zulu", L">amber"})
    {
        const size_t pos = document.find(word);
        ASSERT_NE(pos, std::wstring::npos) << "missing text " << word;
        EXPECT_TRUE(is_inserted(document, pos)) << "not inserted: " << word << "\n" << document.substr(0, 4000);
    }
    for (const wchar_t* word : {L">alpha", L">delta", L"> echo", L">foxtrot", L"> india", L">juliet", L"> november",
                                L">oscar", L"> sierra", L">tango", L"> xray", L">yankee", L"> basil"})
    {
        const size_t pos = document.find(word);
        ASSERT_NE(pos, std::wstring::npos) << "missing text " << word;
        EXPECT_FALSE(is_inserted(document, pos)) << "inserted: " << word << "\n" << document.substr(0, 4000);
    }

    for (const wchar_t* word : {L">charlie", L">delta", L">foxtrot", L">golf", L">juliet", L">kilo", L">mike",
                                L"> november", L">quebec", L">tango", L">uniform"})
    {
        const size_t pos = document.find(word);
        ASSERT_NE(pos, std::wstring::npos) << "missing text " << word;
        EXPECT_TRUE(is_in_link(document, pos)) << "not in its link: " << word << "\n" << document.substr(0, 4000);
    }
    for (const wchar_t* word : {L">bravo", L"> hotel", L"> lima", L"> romeo", L"> victor"})
    {
        const size_t pos = document.find(word);
        ASSERT_NE(pos, std::wstring::npos) << "missing text " << word;
        EXPECT_FALSE(is_in_link(document, pos)) << "in a link: " << word << "\n" << document.substr(0, 4000);
    }

    size_t links = 0;
    for (const wchar_t* tag : {L"<w:hyperlink ", L"</w:hyperlink>"})
    {
        for (size_t pos = document.find(tag); pos != std::wstring::npos; pos = document.find(tag, pos + 1))
        {
            ++links;
            EXPECT_FALSE(is_inserted(document, pos)) << "link boundary inside w:ins\n" << document.substr(0, 4000);
        }
    }
    EXPECT_EQ(links, 12u) << document.substr(0, 4000);

    size_t opens = 0, closes = 0;
    for (size_t pos = document.find(L"<w:ins "); pos != std::wstring::npos; pos = document.find(L"<w:ins ", pos + 1))
    {
        if (!is_mark(document, pos))
            ++opens;
    }
    for (size_t pos = document.find(L"</w:ins>"); pos != std::wstring::npos; pos = document.find(L"</w:ins>", pos + 1))
        ++closes;
    EXPECT_EQ(closes, opens) << document.substr(0, 4000);
}

// The insertion that starts inside a link and ends in the next paragraph marks the paragraph marks of both paragraphs
// as the same text without the link does. The fixture paragraphs have a paragraph style, so each one writes a w:pPr
// that can hold the mark.
TEST(OdtToDocxTrackedInsertionLink, ParagraphMarksMatchTheSameTextWithoutLink)
{
    const std::wstring document = convert_document();
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed or word/document.xml is missing";
    ASSERT_TRUE(is_well_formed(document)) << document.substr(0, 4000);

    const size_t victor = document.find(L"> victor");
    const size_t whiskey = document.find(L">whiskey");
    const size_t zulu = document.find(L">zulu");
    const size_t amber = document.find(L">amber");
    ASSERT_NE(victor, std::wstring::npos);
    ASSERT_NE(whiskey, std::wstring::npos);
    ASSERT_NE(zulu, std::wstring::npos);
    ASSERT_NE(amber, std::wstring::npos);

    // Without an inserted mark in the twin the comparison below would hold for any output
    ASSERT_TRUE(has_inserted_mark(document, zulu) || has_inserted_mark(document, amber)) << document.substr(0, 4000);
    EXPECT_EQ(has_inserted_mark(document, victor), has_inserted_mark(document, zulu)) << document.substr(0, 4000);
    EXPECT_EQ(has_inserted_mark(document, whiskey), has_inserted_mark(document, amber)) << document.substr(0, 4000);
}

// In a text box a line break ends the paragraph, and the link is closed before it and opened again after it. One
// text box per shape: an insertion around a whole link that holds a line break, from inside the link (before the
// break) to after it, from before the link to inside it (after the break), and inside the link across the break; the
// last paragraph is the body control (the break is a w:br there). The document stays well-formed, exactly the words
// between the change marks are inserted, the link words stay in their link, and no link boundary lies inside w:ins.
TEST(OdtToDocxTrackedInsertionLink, InsertionAcrossLineBreakInTextBoxLinkIsWellFormed)
{
    const std::wstring document = convert_document(L"ExampleFiles/tracked_insertion_link_text_box.odt");
    ASSERT_FALSE(document.empty()) << "ODT -> DOCX conversion failed or word/document.xml is missing";
    EXPECT_TRUE(is_well_formed(document)) << document.substr(0, 4000);

    for (const wchar_t* word : {L">banana", L">cherry", L">fig", L">grape", L"> hazel", L">kiwi", L">lemon", L">mango",
                                L">violet", L">walnut", L">quince", L">raisin", L"> sloe"})
    {
        const size_t pos = document.find(word);
        ASSERT_NE(pos, std::wstring::npos) << "missing text " << word;
        EXPECT_TRUE(is_inserted(document, pos)) << "not inserted: " << word << "\n" << document.substr(0, 4000);
    }
    for (const wchar_t* word : {L">apple", L"> damson", L">elder", L"> ivy", L">jasmine", L"> nutmeg", L"> olive",
                                L">umber", L"> xigua", L"> yarrow", L">peach", L"> tamarind"})
    {
        const size_t pos = document.find(word);
        ASSERT_NE(pos, std::wstring::npos) << "missing text " << word;
        EXPECT_FALSE(is_inserted(document, pos)) << "inserted: " << word << "\n" << document.substr(0, 4000);
    }

    for (const wchar_t* word : {L">banana", L">cherry", L">elder", L">fig", L">grape", L">lemon", L">mango",
                                L"> nutmeg", L">umber", L">violet", L">walnut", L"> xigua", L">peach", L">quince",
                                L">raisin"})
    {
        const size_t pos = document.find(word);
        ASSERT_NE(pos, std::wstring::npos) << "missing text " << word;
        EXPECT_TRUE(is_in_link(document, pos)) << "not in its link: " << word << "\n" << document.substr(0, 4000);
    }
    for (const wchar_t* word : {L">apple", L"> damson", L"> hazel", L"> ivy", L">jasmine", L">kiwi", L"> olive",
                                L"> yarrow", L"> sloe", L"> tamarind"})
    {
        const size_t pos = document.find(word);
        ASSERT_NE(pos, std::wstring::npos) << "missing text " << word;
        EXPECT_FALSE(is_in_link(document, pos)) << "in a link: " << word << "\n" << document.substr(0, 4000);
    }

    // four links split at their line break (two parts each) and the body link
    size_t links = 0;
    for (const wchar_t* tag : {L"<w:hyperlink ", L"</w:hyperlink>"})
    {
        for (size_t pos = document.find(tag); pos != std::wstring::npos; pos = document.find(tag, pos + 1))
        {
            ++links;
            EXPECT_FALSE(is_inserted(document, pos)) << "link boundary inside w:ins\n" << document.substr(0, 4000);
        }
    }
    EXPECT_EQ(links, 18u) << document.substr(0, 4000);
}
