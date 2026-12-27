// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODF -> OOXML conversion of characters outside the Basic Multilingual Plane (emoji, historic scripts, math letters,
// CJK extension ideographs). Every OOXML part is written from a std::wstring. Before, the writer treated the string
// as UTF-16; with a 32-bit wchar_t each code point above U+FFFF lost its plane: U+1F5BC became U+F5BC, U+10FFFF
// became U+FFFF (not allowed in XML, so the rest of the document was lost when it was read back), and a code point
// whose low 16 bits fall in the surrogate range made the whole conversion fail.

#include "gtest/gtest.h"
#include "common.h"

#include "../../../DesktopEditor/common/File.h"

#include <string>

namespace
{
// The raw UTF-8 bytes of a part, so the check does not depend on how a reader decodes them.
std::string part_bytes(const std::wstring& dir, const std::wstring& part)
{
    std::string bytes;
    if (dir.empty() || !NSFile::CFileBinary::ReadAllTextUtf8A(dir + FILE_SEPARATOR_STR + part, bytes))
        return std::string();
    return bytes;
}

bool contains(const std::string& haystack, const std::string& needle)
{
    return haystack.find(needle) != std::string::npos;
}

const std::wstring& odt_dir()
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/non_bmp_chars.odt");
    return dir;
}

// UTF-8 of the code points the fixtures use, and of the wrong characters the old writer produced.
const std::string FRAME_WITH_PICTURE = "\xF0\x9F\x96\xBC";      // U+1F5BC
const std::string FRAME_WITH_PICTURE_CUT = "\xEF\x96\xBC";      // U+F5BC
const std::string AEGEAN_NUMBER = "\xF0\x90\x84\xA1";           // U+10121
const std::string MATH_BOLD_A = "\xF0\x9D\x90\x80";             // U+1D400
const std::string LAST_CODE_POINT = "\xF4\x8F\xBF\xBF";         // U+10FFFF
const std::string NON_CHARACTER_FFFF = "\xEF\xBF\xBF";          // U+FFFF
const std::string CJK_EXT_F = "\xF0\xAD\xA0\x80";               // U+2D800
const std::string SIGNWRITING = "\xF0\x9D\xA0\x80";             // U+1D800
}

TEST(OdfToOoxmlNonBmpChars, DocxKeepsSupplementaryCharacters)
{
    ASSERT_FALSE(odt_dir().empty()) << "ODT -> DOCX conversion failed";
    const std::string xml = part_bytes(odt_dir(), L"word/document.xml");
    ASSERT_FALSE(xml.empty());
    EXPECT_TRUE(contains(xml, "Picture " + FRAME_WITH_PICTURE + " frame")) << xml;
    EXPECT_TRUE(contains(xml, "Aegean " + AEGEAN_NUMBER + " and math " + MATH_BOLD_A + " letters")) << xml;
    EXPECT_FALSE(contains(xml, FRAME_WITH_PICTURE_CUT)) << xml;
}

TEST(OdfToOoxmlNonBmpChars, DocxKeepsLastCodePointAndStaysWellFormed)
{
    ASSERT_FALSE(odt_dir().empty()) << "ODT -> DOCX conversion failed";
    const std::string xml = part_bytes(odt_dir(), L"word/document.xml");
    EXPECT_TRUE(contains(xml, "Last plane " + LAST_CODE_POINT + " then the tail text survives")) << xml;
    EXPECT_FALSE(contains(xml, NON_CHARACTER_FFFF)) << xml;
    EXPECT_TRUE(is_well_formed(read_part(odt_dir(), L"word/document.xml")));
}

TEST(OdfToOoxmlNonBmpChars, CodePointsWithLowBitsInSurrogateRangeConvert)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/non_bmp_chars_surrogate_range.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";
    const std::string xml = part_bytes(dir, L"word/document.xml");
    EXPECT_TRUE(contains(xml, "Ext F " + CJK_EXT_F + " and SignWriting " + SIGNWRITING + " letters")) << xml;
    EXPECT_TRUE(contains(xml, "Tail after the range")) << xml;
}

TEST(OdfToOoxmlNonBmpChars, PptxKeepsSupplementaryCharacters)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/non_bmp_chars.odp");
    ASSERT_FALSE(dir.empty()) << "ODP -> PPTX conversion failed";
    const std::string xml = part_bytes(dir, L"ppt/slides/slide1.xml");
    ASSERT_FALSE(xml.empty());
    EXPECT_TRUE(contains(xml, "Slide " + FRAME_WITH_PICTURE + " picture")) << xml;
    EXPECT_FALSE(contains(xml, FRAME_WITH_PICTURE_CUT)) << xml;
}
