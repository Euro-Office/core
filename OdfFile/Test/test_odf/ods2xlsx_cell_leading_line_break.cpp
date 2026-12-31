// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of cell text that follows a comment (office:annotation) or a shape anchored in the
// cell. Both come before the cell's first text:p; they are no cell text, so the cell text must not start with
// a line break. Line breaks between the cell's own paragraphs stay.

#include "gtest/gtest.h"

#include "common.h"

#include <string>
#include <vector>

namespace
{
const std::wstring& out_dir()
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/cell_annotation_text.ods");
    return dir;
}

void replace_all(std::wstring& text, const std::wstring& from, const std::wstring& to)
{
    for (size_t pos = text.find(from); pos != std::wstring::npos; pos = text.find(from, pos + to.size()))
        text.replace(pos, from.size(), to);
}

// The text of each shared string, tags removed and line feeds decoded, in order.
std::vector<std::wstring> shared_strings()
{
    std::vector<std::wstring> out;
    const std::wstring xml = out_dir().empty() ? std::wstring() : read_part(out_dir(), L"xl/sharedStrings.xml");
    size_t pos = 0;
    while ((pos = xml.find(L"<si>", pos)) != std::wstring::npos)
    {
        const size_t end = xml.find(L"</si>", pos);
        if (end == std::wstring::npos)
            break;
        std::wstring text;
        bool in_tag = false;
        for (size_t i = pos + 4; i < end; ++i)
        {
            if (xml[i] == L'<')
                in_tag = true;
            else if (xml[i] == L'>')
                in_tag = false;
            else if (!in_tag)
                text += xml[i];
        }
        replace_all(text, L"&#xA;", L"\n");
        replace_all(text, L"&#10;", L"\n");
        out.push_back(text);
        pos = end;
    }
    return out;
}

bool has_string(const std::wstring& expected)
{
    for (const std::wstring& s : shared_strings())
        if (s == expected)
            return true;
    return false;
}

std::wstring dump()
{
    std::wstring all;
    for (const std::wstring& s : shared_strings())
        all += L"[" + s + L"]";
    return all;
}
}

TEST(OdsToXlsxCellLeadingLineBreak, CommentBeforeTextAddsNoLineBreak)
{
    ASSERT_FALSE(out_dir().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_string(L"Annotated")) << dump();
}

TEST(OdsToXlsxCellLeadingLineBreak, CommentBeforeTwoParagraphsKeepsOneLineBreak)
{
    ASSERT_FALSE(out_dir().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_string(L"First line\nSecond line")) << dump();
}

TEST(OdsToXlsxCellLeadingLineBreak, ShapeBeforeTextAddsNoLineBreak)
{
    ASSERT_FALSE(out_dir().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_string(L"After shape")) << dump();
}

TEST(OdsToXlsxCellLeadingLineBreak, CellsWithoutCommentStayAsTheyWere)
{
    ASSERT_FALSE(out_dir().empty()) << "ODS -> XLSX conversion failed";
    EXPECT_TRUE(has_string(L"Plain")) << dump();
    EXPECT_TRUE(has_string(L"Top\nBottom")) << dump();
}

// The comments themselves are still converted.
TEST(OdsToXlsxCellLeadingLineBreak, CommentsAreKept)
{
    ASSERT_FALSE(out_dir().empty()) << "ODS -> XLSX conversion failed";
    const std::wstring comments = read_part(out_dir(), L"xl/comments1.xml");
    EXPECT_NE(comments.find(L"Note one"), std::wstring::npos) << comments;
    EXPECT_NE(comments.find(L"Note two"), std::wstring::npos) << comments;
}
