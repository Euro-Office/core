// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX conversion of hyperlinks (text:a). A target frame
// (office:target-frame-name, e.g. "open in a new window") does not make a
// link internal: an external URL must stay an external relationship, and only
// "#..." references become w:anchor bookmarks. Link targets are XML-escaped
// exactly once in the relationships part.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
TEST(OdtToDocxHyperlink, TargetFrameKeepsExternalLink)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/hyperlink_target_frame.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring document = read_part(dir, L"word/document.xml");
    ASSERT_FALSE(document.empty()) << "word/document.xml is missing";
    EXPECT_NE(document.find(L"<w:hyperlink r:id=\""), std::wstring::npos);
    EXPECT_NE(document.find(L"w:tgtFrame=\"_blank\""), std::wstring::npos);
    EXPECT_EQ(document.find(L"w:anchor=\"ttps:"), std::wstring::npos);

    const std::wstring rels = read_part(dir, L"word/_rels/document.xml.rels");
    const size_t       link = rels.find(L"Target=\"https://example.org/page\"");
    ASSERT_NE(link, std::wstring::npos) << "no relationship for the link";
    const size_t begin = rels.rfind(L"<Relationship ", link);
    const size_t end   = rels.find(L">", link);
    ASSERT_NE(begin, std::wstring::npos);
    const std::wstring relationship = rels.substr(begin, end - begin);
    EXPECT_NE(relationship.find(L"TargetMode=\"External\""), std::wstring::npos) << relationship;
    EXPECT_NE(relationship.find(L"/relationships/hyperlink\""), std::wstring::npos) << relationship;
}

TEST(OdtToDocxHyperlink, TargetFrameOnBookmarkLinkKeepsAnchor)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/hyperlink_target_frame.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring document = read_part(dir, L"word/document.xml");
    EXPECT_NE(document.find(L"<w:hyperlink w:anchor=\"Bookmark1\""), std::wstring::npos);
}

TEST(OdtToDocxHyperlink, TargetIsEscapedOnce)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/hyperlink_ampersand.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring rels = read_part(dir, L"word/_rels/document.xml.rels");
    EXPECT_NE(rels.find(L"Target=\"https://example.org/?a=1&amp;b=2&amp;c=&lt;x&gt;&quot;\""), std::wstring::npos) << rels;
    EXPECT_EQ(rels.find(L"&amp;amp;"), std::wstring::npos) << rels;
}
} // namespace

TEST(OdpToPptxHyperlink, TextLinksToSecondSlide)
{
    const auto dir = convert_odf_to_ooxml_dir(L"ExampleFiles/slide_link.fodp");
    ASSERT_FALSE(dir.empty());
    const auto slide = read_part(dir, L"ppt/slides/slide1.xml");
    const auto rels = read_part(dir, L"ppt/slides/_rels/slide1.xml.rels");
    const auto text = slide.find(L">Next slide</a:t>");
    ASSERT_NE(text, std::wstring::npos);
    const auto start = slide.rfind(L"<a:r>", text);
    ASSERT_NE(start, std::wstring::npos);
    const auto run = slide.substr(start, text - start);
    ASSERT_NE(run.find(L"<a:hlinkClick"), std::wstring::npos);
    EXPECT_NE(run.find(L"ppaction://hlinksldjump"), std::wstring::npos);
    const auto id = run.find(L"r:id=\"");
    ASSERT_NE(id, std::wstring::npos);
    const auto value = run.substr(id + 6, run.find(L'"', id + 6) - (id + 6));
    const auto rel = rels.find(L"Id=\"" + value + L"\"");
    ASSERT_NE(rel, std::wstring::npos);
    const auto tag = rels.rfind(L"<Relationship ", rel);
    ASSERT_NE(tag, std::wstring::npos);
    EXPECT_NE(rels.substr(tag, rels.find(L'>', rel) - tag).find(L"Target=\"slide2.xml\""), std::wstring::npos);
    EXPECT_EQ(slide.find(L"<a:hlinkClick"), slide.rfind(L"<a:hlinkClick"));
}
