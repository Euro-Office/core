// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX conversion of point comments and named comment ranges.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
std::wstring paragraph_with(const std::wstring& document, const std::wstring& text)
{
    const size_t at = document.find(text);
    if (at == std::wstring::npos)
        return L"";
    const size_t begin = document.rfind(L"<w:p>", at);
    const size_t end   = document.find(L"</w:p>", at);
    if (begin == std::wstring::npos || end == std::wstring::npos)
        return L"";
    return document.substr(begin, end + 6 - begin);
}

std::wstring comment_id(const std::wstring& comments, const std::wstring& text)
{
    const size_t at = comments.find(text);
    if (at == std::wstring::npos)
        return L"";
    const size_t begin = comments.rfind(L"<w:comment ", at);
    const size_t end = comments.find(L"</w:comment>", begin);
    const size_t id_at = comments.find(L" w:id=\"", begin);
    if (begin == std::wstring::npos || end == std::wstring::npos || id_at == std::wstring::npos || id_at > at || id_at > end)
        return L"";
    const size_t value_at = id_at + 7;
    const size_t value_end = comments.find(L'"', value_at);
    if (value_end == std::wstring::npos || value_end > end)
        return L"";
    return comments.substr(value_at, value_end - value_at);
}

TEST(OdtToDocxComments, KeepsPointCommentAndNamedRange)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/comments_point_and_range.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring document = read_part(dir, L"word/document.xml");
    const std::wstring comments = read_part(dir, L"word/comments.xml");
    ASSERT_FALSE(comments.empty()) << "word/comments.xml is missing";

    const std::wstring point_id = comment_id(comments, L"Point note");
    const std::wstring range_id = comment_id(comments, L"Range note");
    ASSERT_FALSE(point_id.empty()) << comments;
    ASSERT_FALSE(range_id.empty()) << comments;

    const std::wstring point = paragraph_with(document, L"Point");
    ASSERT_FALSE(point.empty()) << "point paragraph not found";
    EXPECT_NE(point.find(L"<w:commentRangeStart w:id=\"" + point_id + L"\"/>"), std::wstring::npos) << point;
    EXPECT_NE(point.find(L"<w:commentRangeEnd w:id=\"" + point_id + L"\"/>"), std::wstring::npos) << point;
    EXPECT_NE(point.find(L"<w:commentReference w:id=\"" + point_id + L"\"/>"), std::wstring::npos) << point;

    const std::wstring range = paragraph_with(document, L">Range<");
    ASSERT_FALSE(range.empty()) << "range paragraph not found";
    EXPECT_NE(range.find(L"<w:commentRangeStart w:id=\"" + range_id + L"\"/>"), std::wstring::npos) << range;
    EXPECT_NE(range.find(L"<w:commentRangeEnd w:id=\"" + range_id + L"\"/>"), std::wstring::npos) << range;
    EXPECT_NE(range.find(L"<w:commentReference w:id=\"" + range_id + L"\"/>"), std::wstring::npos) << range;
}
} // namespace

// The fixture has one comment whose dc:creator is  A&B "Q" <x> O'Brien  and whose dc:date holds '"' and
// '<'. Both must reach w:author and w:date escaped exactly once.
TEST(OdtToDocxComments, AuthorAndDateEscapedOnce)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/comment_author_escape.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring comments = read_part(dir, L"word/comments.xml");
    ASSERT_FALSE(comments.empty()) << "word/comments.xml is missing";
    EXPECT_TRUE(is_well_formed(comments)) << comments;

    for (const wchar_t* twice : {L"&amp;amp;", L"&amp;quot;", L"&amp;lt;", L"&amp;gt;", L"&amp;apos;"})
        EXPECT_EQ(comments.find(twice), std::wstring::npos) << "escaped twice: " << twice << "\n" << comments;

    EXPECT_NE(comments.find(L" w:author=\"A&amp;B &quot;Q&quot; &lt;x&gt; O&apos;Brien\""), std::wstring::npos)
        << comments;
    EXPECT_NE(comments.find(L" w:date=\"2026-01-01T00:00:00&quot;&lt;x\""), std::wstring::npos) << comments;
}
