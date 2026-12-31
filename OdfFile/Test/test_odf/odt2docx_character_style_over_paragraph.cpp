// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX conversion of text in a character style inside a paragraph whose automatic style has
// text properties of its own. In ODF the character style overrides the paragraph's text properties.
// The paragraph's properties become direct run properties in DOCX, which would override the w:rStyle,
// so the run must carry the character style's values where both set the same property.
//
// Fixture: every paragraph but "NoParagraphProperties" uses P1 (11pt, black, not bold, not underlined).
// The character style "Title Char" sets 26pt, #17365d and bold; "Accent Char" is based on it and sets
// #c00000; "Internet link" sets #000080 and a solid underline. "NestedSpan" is in "Title Char" inside an
// automatic span that sets #ff0000. "RsidOnlyParagraph" is in "Title Char" inside P2, whose text properties
// carry only LibreOffice's rsid attributes. "Spaced Char" sets 26pt and a letter spacing that P1 does not set.
// "FontNameBelow" is in "Mono Char" (fo:font-family Courier New) inside P3, which sets style:font-name Serif1.
// "Menu Path" sets bold and italic: "MenuPathNested" is in an automatic span without a parent (#00b050) inside a
// "Menu Path" span, followed by "AfterNested" in the outer span; "LinkedMenuPath" is in a "Menu Path" span
// inside an "Internet link" link. "ComplexFontBelow" is in "Complex Char" (style:font-name-complex Serif1)
// inside P4, which sets fo:font-family Arial.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
std::wstring document()
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/character_style_over_paragraph.odt");
    return dir.empty() ? std::wstring() : read_part(dir, L"word/document.xml");
}

// The w:rPr of the run that holds the given text, or "" when there is none.
std::wstring run_properties(const std::wstring& xml, const std::wstring& text)
{
    const size_t at = xml.find(L">" + text + L"<");
    if (at == std::wstring::npos)
        return L"";
    const size_t run = xml.rfind(L"<w:r>", at);
    if (run == std::wstring::npos)
        return L"";
    const size_t begin = xml.find(L"<w:rPr>", run);
    const size_t end   = xml.find(L"</w:rPr>", run);
    if (begin == std::wstring::npos || end == std::wstring::npos || end > at)
        return L"";
    return xml.substr(begin, end - begin);
}

// True when the run properties hold the element `name` (for example L"w:b"), written as <w:b/>, <w:b /> or <w:b w:val=.../>.
bool has_element(const std::wstring& rPr, const std::wstring& name)
{
    const std::wstring key = L"<" + name;
    for (size_t at = rPr.find(key); at != std::wstring::npos; at = rPr.find(key, at + 1))
    {
        const size_t next = at + key.size();
        if (next < rPr.size() && (rPr[next] == L' ' || rPr[next] == L'/' || rPr[next] == L'>'))
            return true;
    }
    return false;
}

// The w:val of the element `name` (for example L"w:sz") in the run properties, or "" when it is missing.
std::wstring value(const std::wstring& rPr, const std::wstring& name)
{
    const std::wstring key = L"<" + name + L" w:val=\"";
    const size_t at        = rPr.find(key);
    if (at == std::wstring::npos)
        return L"";
    const size_t begin = at + key.size();
    return rPr.substr(begin, rPr.find(L'"', begin) - begin);
}

// Direct values that a run in "Title Char" may have: none (the style applies) or the style's own.
void expect_title_char(const std::wstring& rPr, const std::wstring& color)
{
    const std::wstring size = value(rPr, L"w:sz");
    EXPECT_TRUE(size.empty() || size == L"52") << "w:sz " << size;
    const std::wstring actual = value(rPr, L"w:color");
    EXPECT_TRUE(actual == color || (actual.empty() && color == L"17365D")) << "w:color " << actual;
    EXPECT_NE(value(rPr, L"w:b"), L"false");
}
} // namespace

TEST(OdtToDocxCharacterStyle, AutomaticSpanStyleKeepsItsParentOverTheParagraph)
{
    const std::wstring xml = document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    const std::wstring rPr = run_properties(xml, L"AutomaticSpan");
    ASSERT_FALSE(rPr.empty()) << xml;
    SCOPED_TRACE(rPr);
    EXPECT_NE(rPr.find(L"<w:rStyle "), std::wstring::npos);
    EXPECT_NE(rPr.find(L"<w:i "), std::wstring::npos);
    expect_title_char(rPr, L"17365D");
}

TEST(OdtToDocxCharacterStyle, NamedSpanStyleWinsOverTheParagraph)
{
    const std::wstring rPr = run_properties(document(), L"NamedSpan");
    ASSERT_FALSE(rPr.empty());
    SCOPED_TRACE(rPr);
    expect_title_char(rPr, L"17365D");
}

TEST(OdtToDocxCharacterStyle, SpanPropertiesStillWinOverTheCharacterStyle)
{
    const std::wstring rPr = run_properties(document(), L"OwnColour");
    ASSERT_FALSE(rPr.empty());
    SCOPED_TRACE(rPr);
    expect_title_char(rPr, L"FF0000");
}

TEST(OdtToDocxCharacterStyle, LinkStyleWinsOverTheParagraph)
{
    const std::wstring rPr = run_properties(document(), L"LinkText");
    ASSERT_FALSE(rPr.empty());
    SCOPED_TRACE(rPr);
    const std::wstring color = value(rPr, L"w:color");
    EXPECT_TRUE(color.empty() || color == L"000080") << "w:color " << color;
    EXPECT_NE(value(rPr, L"w:u"), L"none");
    EXPECT_EQ(value(rPr, L"w:sz"), L"22");
}

TEST(OdtToDocxCharacterStyle, ParagraphPropertiesStayWithoutACharacterStyle)
{
    const std::wstring rPr = run_properties(document(), L"NoCharacterStyle");
    ASSERT_FALSE(rPr.empty());
    SCOPED_TRACE(rPr);
    EXPECT_EQ(value(rPr, L"w:sz"), L"22");
    EXPECT_EQ(value(rPr, L"w:color"), L"000000");
    EXPECT_EQ(value(rPr, L"w:b"), L"false");
}

TEST(OdtToDocxCharacterStyle, NoDirectPropertiesWithoutParagraphProperties)
{
    const std::wstring rPr = run_properties(document(), L"NoParagraphProperties");
    ASSERT_FALSE(rPr.empty());
    SCOPED_TRACE(rPr);
    EXPECT_NE(rPr.find(L"<w:rStyle "), std::wstring::npos);
    EXPECT_EQ(rPr.find(L"<w:sz "), std::wstring::npos);
    EXPECT_EQ(rPr.find(L"<w:color "), std::wstring::npos);
}

TEST(OdtToDocxCharacterStyle, EnclosingSpanPropertiesWinOverTheCharacterStyle)
{
    const std::wstring rPr = run_properties(document(), L"NestedSpan");
    ASSERT_FALSE(rPr.empty());
    SCOPED_TRACE(rPr);
    expect_title_char(rPr, L"FF0000");
}

TEST(OdtToDocxCharacterStyle, CharacterStyleKeepsItsParentsOverTheParagraph)
{
    const std::wstring rPr = run_properties(document(), L"ParentChain");
    ASSERT_FALSE(rPr.empty());
    SCOPED_TRACE(rPr);
    expect_title_char(rPr, L"C00000");
}

TEST(OdtToDocxCharacterStyle, NoDirectPropertiesForAnRsidOnlyParagraph)
{
    const std::wstring rPr = run_properties(document(), L"RsidOnlyParagraph");
    ASSERT_FALSE(rPr.empty());
    SCOPED_TRACE(rPr);
    EXPECT_NE(rPr.find(L"<w:rStyle "), std::wstring::npos);
    EXPECT_EQ(rPr.find(L"<w:sz "), std::wstring::npos);
    EXPECT_EQ(rPr.find(L"<w:color "), std::wstring::npos);
    EXPECT_FALSE(has_element(rPr, L"w:b"));
}

TEST(OdtToDocxCharacterStyle, OnlyPropertiesSetBelowAreRepeated)
{
    const std::wstring rPr = run_properties(document(), L"OnlySizeIsSetBelow");
    ASSERT_FALSE(rPr.empty());
    SCOPED_TRACE(rPr);
    EXPECT_NE(rPr.find(L"<w:rStyle "), std::wstring::npos);
    EXPECT_EQ(value(rPr, L"w:sz"), L"52");
    EXPECT_EQ(rPr.find(L"<w:spacing "), std::wstring::npos);
}

TEST(OdtToDocxCharacterStyle, FontFamilyWinsOverAFontNameBelow)
{
    const std::wstring rPr = run_properties(document(), L"FontNameBelow");
    ASSERT_FALSE(rPr.empty());
    SCOPED_TRACE(rPr);
    EXPECT_NE(rPr.find(L"w:ascii=\"Courier New\""), std::wstring::npos);
}

// Italic is set only by "Menu Path", P1 sets bold off. These runs do not carry the w:rStyle of "Menu Path"
// (the nested span and the text after it open runs of their own, the link's w:rStyle wins in the link), so
// they need all of the style's properties as direct ones.
void expect_menu_path(const std::wstring& rPr)
{
    EXPECT_TRUE(has_element(rPr, L"w:b"));
    EXPECT_NE(value(rPr, L"w:b"), L"false");
    EXPECT_TRUE(has_element(rPr, L"w:i"));
    EXPECT_NE(value(rPr, L"w:i"), L"false");
}

TEST(OdtToDocxCharacterStyle, CharacterStyleStaysOverANestedAutomaticSpan)
{
    const std::wstring rPr = run_properties(document(), L"MenuPathNested");
    ASSERT_FALSE(rPr.empty());
    SCOPED_TRACE(rPr);
    expect_menu_path(rPr);
    EXPECT_EQ(value(rPr, L"w:color"), L"00B050");
}

TEST(OdtToDocxCharacterStyle, CharacterStyleStaysAfterANestedSpan)
{
    const std::wstring rPr = run_properties(document(), L"AfterNested");
    ASSERT_FALSE(rPr.empty());
    SCOPED_TRACE(rPr);
    expect_menu_path(rPr);
}

TEST(OdtToDocxCharacterStyle, CharacterStyleStaysInsideAStyledLink)
{
    const std::wstring rPr = run_properties(document(), L"LinkedMenuPath");
    ASSERT_FALSE(rPr.empty());
    SCOPED_TRACE(rPr);
    expect_menu_path(rPr);
}

TEST(OdtToDocxCharacterStyle, ComplexFontWinsOverAFontFamilyBelow)
{
    const std::wstring rPr = run_properties(document(), L"ComplexFontBelow");
    ASSERT_FALSE(rPr.empty());
    SCOPED_TRACE(rPr);
    const size_t cs = rPr.find(L"w:cs=\"");
    ASSERT_NE(cs, std::wstring::npos);
    const std::wstring font = rPr.substr(cs + 6, rPr.find(L'"', cs + 6) - cs - 6);
    EXPECT_NE(font.find(L"Liberation Serif"), std::wstring::npos) << "w:cs " << font;
}
