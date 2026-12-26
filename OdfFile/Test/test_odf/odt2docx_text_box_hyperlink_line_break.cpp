// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX of a hyperlink with a line break inside a text box.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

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
    EXPECT_NE(first, second);

    // Both lines are inside a w:hyperlink of their own paragraph, after its properties.
    const size_t firstLink = first.find(L"<w:hyperlink r:id=\"");
    const size_t secondLink = second.find(L"<w:hyperlink r:id=\"");
    ASSERT_NE(firstLink, std::wstring::npos) << first;
    ASSERT_NE(secondLink, std::wstring::npos) << second;
    EXPECT_EQ(second.find(L"</w:hyperlink>"), std::wstring::npos) << second;
    const size_t secondProps = second.find(L"</w:pPr>");
    if (secondProps != std::wstring::npos)
        EXPECT_LT(secondProps, secondLink) << second;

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
