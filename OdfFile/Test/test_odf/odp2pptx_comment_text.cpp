// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// Slide comments (officeooo:annotation) written by the ODF -> PPTX converter (office_annotation.cpp,
// pptx_text_context.cpp): the comment text in p:text is escaped, and its paragraphs, list items included, are
// separated by a newline.

#include "gtest/gtest.h"

#include "common.h"

#include <string>
#include <vector>

namespace
{
std::wstring comments_xml()
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/comment_text.fodp");
    if (dir.empty())
        return L"";
    return read_part(dir, L"ppt/comments/comment1.xml");
}

// The raw contents of every p:text, in document order.
std::vector<std::wstring> comment_texts(const std::wstring & xml)
{
    std::vector<std::wstring> texts;
    const std::wstring open = L"<p:text>";
    const std::wstring close = L"</p:text>";
    for (size_t a = xml.find(open); a != std::wstring::npos; a = xml.find(open, a + 1))
    {
        const size_t b = xml.find(close, a);
        if (b == std::wstring::npos)
            break;
        texts.push_back(xml.substr(a + open.size(), b - a - open.size()));
    }
    return texts;
}
} // namespace

TEST(OdpToPptxCommentText, MarkupCharactersAreEscaped)
{
    const std::wstring xml = comments_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed or wrote no comments part";
    EXPECT_TRUE(is_well_formed(xml));
    const std::vector<std::wstring> texts = comment_texts(xml);
    ASSERT_EQ(texts.size(), 4u);
    EXPECT_EQ(texts[0].substr(0, texts[0].find(L'\n')), L"Q&amp;A &lt;draft&gt; &quot;x&quot; &apos;y&apos;");
    EXPECT_EQ(texts[2], L"a &lt; b &amp; c");
}

TEST(OdpToPptxCommentText, ParagraphsAreSeparatedByNewline)
{
    const std::wstring xml = comments_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed or wrote no comments part";
    const std::vector<std::wstring> texts = comment_texts(xml);
    ASSERT_EQ(texts.size(), 4u);
    EXPECT_EQ(texts[0], L"Q&amp;A &lt;draft&gt; &quot;x&quot; &apos;y&apos;\nSecond paragraph");
}

TEST(OdpToPptxCommentText, SingleParagraphIsUnchanged)
{
    const std::wstring xml = comments_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed or wrote no comments part";
    const std::vector<std::wstring> texts = comment_texts(xml);
    ASSERT_EQ(texts.size(), 4u);
    EXPECT_EQ(texts[1], L"Plain note");
}

TEST(OdpToPptxCommentText, ListAtCommentStartKeepsEveryItem)
{
    const std::wstring xml = comments_xml();
    ASSERT_FALSE(xml.empty()) << "ODP -> PPTX conversion failed or wrote no comments part";
    const std::vector<std::wstring> texts = comment_texts(xml);
    ASSERT_EQ(texts.size(), 4u);
    EXPECT_EQ(texts[3], L"Item A\nItem B\nAfter the list");
}
