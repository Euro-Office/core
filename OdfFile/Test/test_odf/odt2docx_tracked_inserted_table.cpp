// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX of a tracked insertion of a table.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

// A tracked insertion starts between two paragraphs, right before a 2x2 table, and ends in the paragraph
// after the table. The insertion is written around each run it holds: it must not open between w:tbl and
// w:tblPr and close in the first cell, it must not hold a paragraph, and it must end before the text after
// the table.
TEST(OdtToDocxTrackedInsertedTable, InsertionWrapsEachRun)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/tracked_inserted_table.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring document = read_part(dir, L"word/document.xml");
    ASSERT_FALSE(document.empty()) << "word/document.xml is missing";
    EXPECT_TRUE(is_well_formed(document)) << document.substr(0, 3000);

    const size_t table = document.find(L"<w:tbl>");
    ASSERT_NE(table, std::wstring::npos) << "the inserted table was not written as a table";
    const size_t tableEnd = document.find(L"</w:tbl>", table);
    ASSERT_NE(tableEnd, std::wstring::npos);
    EXPECT_EQ(document.find(L"<w:ins ", table), document.find(L"<w:ins ", document.find(L"<w:tc>", table)))
        << "an insertion opens before the first cell";

    // Every w:ins holds one run: w:ins cannot hold a paragraph.
    size_t insertions = 0;
    for (size_t pos = document.find(L"<w:ins "); pos != std::wstring::npos; pos = document.find(L"<w:ins ", pos + 1))
    {
        ++insertions;
        const size_t next = document.find(L'>', pos) + 1;
        EXPECT_EQ(document.compare(next, 5, L"<w:r>"), 0) << document.substr(pos, 200);
        const size_t close = document.find(L"</w:ins>", next);
        ASSERT_NE(close, std::wstring::npos);
        EXPECT_EQ(document.find(L"</w:r>", next) + 6, close) << document.substr(pos, close + 8 - pos);
    }
    EXPECT_EQ(insertions, 4u) << document.substr(0, 3000);

    // Every cell paragraph is inserted: a w:ins opens in its cell before the text.
    for (const wchar_t* cell : {L"CellA1", L"CellB1", L"CellA2", L"CellB2"})
    {
        const size_t text = document.find(std::wstring(L">") + cell + L"</w:t>", table);
        ASSERT_LT(text, tableEnd) << "missing cell text " << cell;
        const size_t cellStart = document.rfind(L"<w:tc>", text);
        ASSERT_NE(cellStart, std::wstring::npos);
        const size_t ins = document.find(L"<w:ins ", cellStart);
        EXPECT_LT(ins, text) << "cell text not inserted " << cell;
    }

    // The insertion ends at the start of the paragraph after the table: that text and the last paragraph are
    // not inserted.
    for (const wchar_t* kept : {L"Before the table", L"Text after the table", L"Last paragraph"})
    {
        const std::wstring normal = std::wstring(L">") + kept + L"</w:t>";
        EXPECT_NE(document.find(normal), std::wstring::npos) << "missing text " << kept;
    }
    for (const wchar_t* kept : {L">Before the table</w:t>", L">Text after the table</w:t>", L">Last paragraph</w:t>"})
    {
        const size_t text = document.find(kept);
        ASSERT_NE(text, std::wstring::npos);
        const size_t openIns = document.rfind(L"<w:ins ", text);
        const size_t closeIns = document.rfind(L"</w:ins>", text);
        EXPECT_TRUE(openIns == std::wstring::npos || (closeIns != std::wstring::npos && closeIns > openIns))
            << "inserted: " << kept;
    }
}

// The same insertion, but its end mark follows text in the paragraph after the table: the run before the mark
// is inserted and closed once, the text after the mark is not inserted.
TEST(OdtToDocxTrackedInsertedTable, EndMarkAfterTextClosesOnce)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/tracked_inserted_table_end_after_text.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";
    const std::wstring document = read_part(dir, L"word/document.xml");
    ASSERT_FALSE(document.empty()) << "word/document.xml is missing";

    EXPECT_TRUE(is_well_formed(document)) << document.substr(0, 3000);

    size_t opens = 0, closes = 0;
    for (size_t pos = document.find(L"<w:ins "); pos != std::wstring::npos; pos = document.find(L"<w:ins ", pos + 1))
        ++opens;
    for (size_t pos = document.find(L"</w:ins>"); pos != std::wstring::npos; pos = document.find(L"</w:ins>", pos + 1))
        ++closes;
    EXPECT_EQ(opens, 5u) << document.substr(0, 3000);
    EXPECT_EQ(closes, opens) << document.substr(0, 3000);

    const size_t typed = document.find(L">Typed</w:t>");
    ASSERT_NE(typed, std::wstring::npos) << "missing text Typed";
    const size_t typedIns = document.rfind(L"<w:ins ", typed);
    ASSERT_NE(typedIns, std::wstring::npos) << "Typed is not inserted";
    const size_t typedClose = document.rfind(L"</w:ins>", typed);
    EXPECT_TRUE(typedClose == std::wstring::npos || typedClose < typedIns) << "Typed is not inserted";

    const size_t rest = document.find(L"> rest after the table</w:t>");
    ASSERT_NE(rest, std::wstring::npos) << "missing text after the end mark";
    const size_t restOpen = document.rfind(L"<w:ins ", rest);
    const size_t restClose = document.rfind(L"</w:ins>", rest);
    EXPECT_TRUE(restOpen == std::wstring::npos || (restClose != std::wstring::npos && restClose > restOpen))
        << "inserted: text after the end mark";
}
