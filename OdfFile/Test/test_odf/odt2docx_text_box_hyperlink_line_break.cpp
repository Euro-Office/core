// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX of a hyperlink with a line break inside a text box.

#include "gtest/gtest.h"

#include "common.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
std::wstring convert_fixture()
{
    return convert_odf_to_ooxml_dir(L"ExampleFiles/text_box_hyperlink_line_break.odt");
}

// The text between the start of the w:p that holds `text` and `text` itself.
std::wstring paragraph_head(const std::wstring& document, const std::wstring& text)
{
    const size_t pos = document.find(L">" + text + L"</w:t>");
    if (pos == std::wstring::npos)
        return L"";
    const size_t start = document.rfind(L"<w:p>", pos);
    return start == std::wstring::npos ? L"" : document.substr(start, pos - start);
}

// The r:id of the innermost w:hyperlink open where `text` is written, "" when no link is open there, "?" when the
// text is missing.
std::wstring link_id_at(const std::wstring& document, const std::wstring& text)
{
    const size_t end = document.find(L">" + text + L"</w:t>");
    if (end == std::wstring::npos)
        return L"?";
    std::vector<std::wstring> open;
    size_t pos = 0;
    for (;;)
    {
        const size_t start = document.find(L"<w:hyperlink ", pos);
        const size_t close = document.find(L"</w:hyperlink>", pos);
        const size_t next = std::min(start, close);
        if (next == std::wstring::npos || next > end)
            break;
        if (next == start)
        {
            const size_t id = document.find(L"r:id=\"", start) + 6;
            open.push_back(document.substr(id, document.find(L'"', id) - id));
        }
        else if (!open.empty())
            open.pop_back();
        pos = next + 1;
    }
    return open.empty() ? L"" : open.back();
}

// The target of the link that is open where `text` is written, "" when none is.
std::wstring link_target_at(const std::wstring& document, const std::wstring& rels, const std::wstring& text)
{
    const std::wstring id = link_id_at(document, text);
    if (id.empty() || id == L"?")
        return id;
    const size_t rel = rels.find(L"Id=\"" + id + L"\"");
    if (rel == std::wstring::npos)
        return L"?";
    const size_t target = rels.find(L"Target=\"", rel) + 8;
    return rels.substr(target, rels.find(L'"', target) - target);
}
}

// A line break in a text box ends the paragraph. When it stands inside a link, the w:hyperlink must be closed
// before the paragraph ends and opened again in the next one, with the same target. Before, it was left open,
// document.xml was malformed, and an ODT opened in the editor lost the text box and everything after it.
TEST(OdtToDocxTextBoxHyperlinkLineBreak, LinkIsClosedAndOpenedAgainAroundTheBreak)
{
    const std::wstring dir = convert_fixture();
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring document = read_part(dir, L"word/document.xml");
    ASSERT_FALSE(document.empty()) << "word/document.xml is missing";
    ASSERT_TRUE(is_well_formed(document)) << document.substr(0, 4000);

    const std::wstring first = paragraph_head(document, L"Link one");
    const std::wstring second = paragraph_head(document, L"Link two");
    ASSERT_FALSE(first.empty()) << document.substr(0, 4000);
    ASSERT_FALSE(second.empty()) << document.substr(0, 4000);

    // Both lines are inside a w:hyperlink of their own paragraph, after its properties; the second paragraph keeps
    // the paragraph style (centred).
    const size_t firstLink = first.find(L"<w:hyperlink r:id=\"");
    const size_t secondLink = second.find(L"<w:hyperlink r:id=\"");
    ASSERT_NE(firstLink, std::wstring::npos) << first;
    ASSERT_NE(secondLink, std::wstring::npos) << second;
    EXPECT_EQ(second.find(L"</w:hyperlink>"), std::wstring::npos) << second;
    const size_t firstProps = first.find(L"</w:pPr>");
    const size_t secondProps = second.find(L"</w:pPr>");
    ASSERT_NE(firstProps, std::wstring::npos) << first;
    ASSERT_NE(secondProps, std::wstring::npos) << second;
    EXPECT_LT(firstProps, firstLink) << first;
    EXPECT_LT(secondProps, secondLink) << second;
    EXPECT_NE(second.find(L"<w:jc w:val=\"center\"/>"), std::wstring::npos) << second;

    // Same target in both paragraphs.
    const std::wstring firstTag = first.substr(firstLink, first.find(L'>', firstLink) + 1 - firstLink);
    const std::wstring secondTag = second.substr(secondLink, second.find(L'>', secondLink) + 1 - secondLink);
    EXPECT_EQ(firstTag, secondTag);

    // The link ends before the text after it.
    const size_t linkTwo = document.find(L">Link two</w:t>");
    const size_t boxEnd = document.find(L"> box end</w:t>");
    ASSERT_NE(boxEnd, std::wstring::npos) << document.substr(0, 4000);
    const size_t linkClose = document.find(L"</w:hyperlink>", linkTwo);
    ASSERT_NE(linkClose, std::wstring::npos);
    EXPECT_LT(linkClose, boxEnd);
    EXPECT_EQ(document.find(L"</w:p>", linkTwo), document.find(L"</w:p>", boxEnd)) << "box end left its paragraph";

    // The rest of the text box and of the document is written.
    for (const wchar_t* text : {L"Box last", L"Body two", L"After box"})
        EXPECT_NE(document.find(std::wstring(L">") + text + L"</w:t>"), std::wstring::npos) << text;
}

// A line break in a body paragraph stays a w:br inside the link: the paragraph is not split there.
TEST(OdtToDocxTextBoxHyperlinkLineBreak, BodyLineBreakStaysInsideTheLink)
{
    const std::wstring dir = convert_fixture();
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring document = read_part(dir, L"word/document.xml");
    ASSERT_TRUE(is_well_formed(document)) << document.substr(0, 4000);

    const size_t one = document.find(L">Body one</w:t>");
    const size_t two = document.find(L">Body two</w:t>");
    ASSERT_NE(one, std::wstring::npos);
    ASSERT_NE(two, std::wstring::npos);
    const std::wstring between = document.substr(one, two - one);
    EXPECT_NE(between.find(L"<w:br/>"), std::wstring::npos) << between;
    EXPECT_EQ(between.find(L"</w:p>"), std::wstring::npos) << between;
    EXPECT_EQ(between.find(L"</w:hyperlink>"), std::wstring::npos) << between;
}

// A link inside a link in a text box: the w:hyperlink elements are written one after the other, never nested, so a
// line break closes and opens one link only. Each line keeps the target of the innermost link around it.
TEST(OdtToDocxTextBoxHyperlinkLineBreak, NestedLinksAreNotNested)
{
    const std::wstring dir = convert_fixture();
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring document = read_part(dir, L"word/document.xml");
    const std::wstring rels = read_part(dir, L"word/_rels/document.xml.rels");
    ASSERT_TRUE(is_well_formed(document)) << document.substr(0, 4000);
    ASSERT_FALSE(rels.empty());

    const size_t begin = document.find(L">Nest start </w:t>");
    const size_t end = document.find(L"> nest end</w:t>");
    ASSERT_NE(begin, std::wstring::npos) << document.substr(0, 4000);
    ASSERT_NE(end, std::wstring::npos) << document.substr(0, 4000);
    ASSERT_LT(begin, end);
    const std::wstring part = document.substr(begin, end - begin);

    // At most one w:hyperlink open at a time, and one start per line (5 lines of link text).
    int depth = 0;
    int starts = 0;
    for (size_t pos = 0; (pos = part.find(L"hyperlink", pos)) != std::wstring::npos; pos++)
    {
        if (pos >= 3 && part.compare(pos - 3, 3, L"<w:") == 0)
        {
            starts++;
            depth++;
            EXPECT_LE(depth, 1) << part;
        }
        else if (pos >= 4 && part.compare(pos - 4, 4, L"</w:") == 0)
            depth--;
    }
    EXPECT_EQ(depth, 0) << part;
    EXPECT_EQ(starts, 5) << part;

    EXPECT_EQ(link_target_at(document, rels, L"Outer one"), L"https://example.com/");
    EXPECT_EQ(link_target_at(document, rels, L"Inner one"), L"https://example.org/inner");
    EXPECT_EQ(link_target_at(document, rels, L"Inner two"), L"https://example.org/inner");
    EXPECT_EQ(link_target_at(document, rels, L"Outer two"), L"https://example.com/");
    EXPECT_EQ(link_target_at(document, rels, L"Outer three"), L"https://example.com/");
    EXPECT_EQ(link_target_at(document, rels, L" nest end"), L"");
}

// A text box inside a link: a line break in the box closes and opens only the box's own link, and the outer link
// is open again after the box.
TEST(OdtToDocxTextBoxHyperlinkLineBreak, TextBoxInsideALink)
{
    const std::wstring dir = convert_fixture();
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring document = read_part(dir, L"word/document.xml");
    const std::wstring rels = read_part(dir, L"word/_rels/document.xml.rels");
    ASSERT_TRUE(is_well_formed(document)) << document.substr(0, 4000);
    ASSERT_FALSE(rels.empty());

    EXPECT_EQ(link_target_at(document, rels, L"Frame one "), L"https://example.net/frame");
    EXPECT_EQ(link_target_at(document, rels, L"Deep one"), L"https://example.org/inner");
    EXPECT_EQ(link_target_at(document, rels, L"Deep two"), L"https://example.org/inner");
    EXPECT_EQ(link_target_at(document, rels, L"Frame two"), L"https://example.net/frame");
    EXPECT_EQ(link_target_at(document, rels, L" frame end"), L"");

    // The paragraph of the second box line holds only the box's link.
    const std::wstring deepTwo = paragraph_head(document, L"Deep two");
    ASSERT_FALSE(deepTwo.empty()) << document.substr(0, 4000);
    EXPECT_EQ(deepTwo.find(L"<w:hyperlink "), deepTwo.rfind(L"<w:hyperlink ")) << deepTwo;
}
