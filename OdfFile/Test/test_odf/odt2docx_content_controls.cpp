// SPDX-FileCopyrightText: 2027 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX conversion of the text inside content controls, in the form
// LibreOffice writes them (loext:content-control).

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
// The w:sdtContent of the control with the given tag, or "<no control>".
std::wstring control_content(const std::wstring& document, const std::wstring& tag)
{
    const std::wstring open = L"<w:sdtContent>";
    const size_t at = document.find(L"<w:tag w:val=\"" + tag + L"\"/>");
    if (at == std::wstring::npos)
        return L"<no control>";
    const size_t begin = document.find(open, at);
    const size_t end = document.find(L"</w:sdtContent>", at);
    if (begin == std::wstring::npos || end == std::wstring::npos || begin > end)
        return L"<no control>";
    return document.substr(begin + open.size(), end - begin - open.size());
}

// The text of some runs, with w:tab as a tab and w:br as a line feed.
std::wstring run_text(const std::wstring& xml)
{
    std::wstring result;
    for (size_t pos = xml.find(L'<'); pos != std::wstring::npos; pos = xml.find(L'<', pos + 1))
    {
        const size_t close = xml.find(L'>', pos);
        if (close == std::wstring::npos)
            break;
        const std::wstring tag = xml.substr(pos, close - pos + 1);
        if (tag == L"<w:tab/>")
            result += L'\t';
        else if (tag == L"<w:br/>")
            result += L'\n';
        else if (tag == L"<w:t>" || tag.compare(0, 5, L"<w:t ") == 0)
            result += xml.substr(close + 1, xml.find(L'<', close) - close - 1);
    }
    return result;
}

class OdtToDocxContentControls : public ::testing::Test
{
protected:
    void SetUp() override
    {
        const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/content_control_text.odt");
        ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";
        document = read_part(dir, L"word/document.xml");
    }

    std::wstring text(const std::wstring& tag) const
    {
        const std::wstring content = control_content(document, tag);
        EXPECT_NE(content, L"<no control>") << "the control is lost";
        return run_text(content);
    }

    std::wstring document;
};
} // namespace

TEST_F(OdtToDocxContentControls, TextAroundFormattedTextKept)
{
    EXPECT_EQ(text(L"mixed"), L"One two three");

    // only "two" is bold
    const std::wstring content = control_content(document, L"mixed");
    const size_t bold = content.find(L"<w:b/>");
    ASSERT_NE(bold, std::wstring::npos) << "the formatting inside the control is lost";
    EXPECT_LT(content.find(L"One "), bold);
    EXPECT_LT(bold, content.find(L"two"));
    EXPECT_EQ(content.find(L"<w:b/>", bold + 1), std::wstring::npos);
}

TEST_F(OdtToDocxContentControls, FormattedTextOnlyKept)
{
    EXPECT_EQ(text(L"formatted"), L"Formatted");
    EXPECT_EQ(text(L"formatted-plain"), L"Formatted plain");
}

TEST_F(OdtToDocxContentControls, SpacesTabsAndLineBreaksKept)
{
    EXPECT_EQ(text(L"special"), L"a  b\tc\nd");
}

// White space inside a control follows the same rules as in the paragraph around it.
TEST_F(OdtToDocxContentControls, WhiteSpaceCollapsed)
{
    EXPECT_EQ(text(L"spaces"), L"two lines ");
    EXPECT_NE(document.find(L">after spaces<"), std::wstring::npos);
}

TEST_F(OdtToDocxContentControls, EmptyTextControlStaysEmpty)
{
    EXPECT_EQ(text(L"empty"), L"");
}

TEST_F(OdtToDocxContentControls, OtherControlsKeepTheirText)
{
    EXPECT_EQ(text(L"checkbox"), L"\u2612");
    EXPECT_EQ(text(L"date"), L"2 January 2027");
    EXPECT_EQ(text(L"dropdown"), L"Second");
    EXPECT_EQ(text(L"dropdown-empty"), L"Select item");
    EXPECT_EQ(text(L"first"), L"A");
    EXPECT_EQ(text(L"second"), L"B");
    EXPECT_NE(document.find(L"<w:listItem w:displayText=\"Second\" w:value=\"2\"/>"), std::wstring::npos);
}

// White space between the list items is no text of its own.
TEST_F(OdtToDocxContentControls, IndentedListItems)
{
    EXPECT_EQ(text(L"dropdown-empty-indented"), L"Select item");
    EXPECT_EQ(text(L"combobox-empty-indented"), L"Select item");
    EXPECT_EQ(text(L"dropdown-indented"), L"Second");
}

TEST_F(OdtToDocxContentControls, SpecialCharactersAndNestedSpansKept)
{
    EXPECT_EQ(text(L"escaped"), L"S\u00F8ren &amp; &lt;Co&gt;");
    EXPECT_EQ(text(L"nested"), L"x yz w");
}

TEST_F(OdtToDocxContentControls, TextAfterControlKept)
{
    EXPECT_NE(document.find(L"> end<"), std::wstring::npos);
}
