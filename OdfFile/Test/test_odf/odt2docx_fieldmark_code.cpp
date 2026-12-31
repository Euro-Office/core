// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX conversion of field:fieldmark-start with a vnd.oasis.opendocument.field.code parameter. LibreOffice
// writes a Word field it has no ODF element for (a formula, a citation manager's ADDIN field; older versions also IF
// and STYLEREF) as a fieldmark of type vnd.oasis.opendocument.field.UNHANDLED and keeps the field instruction in that
// parameter. Before, the parameters were not read and the instruction became "UNHANDLED", so the field was lost.

#include "gtest/gtest.h"
#include "common.h"

#include <string>
#include <vector>

namespace
{
std::wstring part(const std::wstring& name)
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/fieldmark_code.odt");
    return dir.empty() ? std::wstring() : read_part(dir, name);
}

// The text of every w:instrText element, in document order.
std::vector<std::wstring> instructions(const std::wstring& xml)
{
    std::vector<std::wstring> items;
    const std::wstring open = L"<w:instrText", close = L"</w:instrText>";
    size_t pos = 0;
    while ((pos = xml.find(open, pos)) != std::wstring::npos)
    {
        const size_t start = xml.find(L'>', pos);
        const size_t end = xml.find(close, pos);
        if (start == std::wstring::npos || end == std::wstring::npos || start > end) break;
        items.push_back(xml.substr(start + 1, end - start - 1));
        pos = end;
    }
    return items;
}
}

TEST(OdtToDocxFieldmarkCode, UnhandledFieldKeepsItsInstruction)
{
    const std::wstring xml = part(L"word/document.xml");
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(xml));
    const std::vector<std::wstring> instr = instructions(xml);
    ASSERT_EQ(instr.size(), 4u) << xml;
    EXPECT_EQ(instr[0], L" = 3 \\* ROMAN  ") << xml;
    EXPECT_NE(xml.find(L">III</w:t>"), std::wstring::npos) << xml;
}

TEST(OdtToDocxFieldmarkCode, InstructionWithMarkupIsEscaped)
{
    const std::wstring xml = part(L"word/document.xml");
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(xml));
    const std::vector<std::wstring> instr = instructions(xml);
    ASSERT_EQ(instr.size(), 4u) << xml;
    EXPECT_EQ(instr[1], L"ADDIN EN.CITE &lt;EndNote&gt;&lt;Cite&gt;&lt;Author&gt;Foo &amp; Bar&lt;/Author&gt;"
                        L"&lt;/Cite&gt;&lt;/EndNote&gt; ") << xml;
    EXPECT_NE(xml.find(L">(Foo and Bar)</w:t>"), std::wstring::npos) << xml;
}

// Without a code parameter the instruction is the type suffix, as before.
TEST(OdtToDocxFieldmarkCode, FieldWithoutCodeKeepsItsType)
{
    const std::wstring xml = part(L"word/document.xml");
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    const std::vector<std::wstring> instr = instructions(xml);
    ASSERT_EQ(instr.size(), 4u) << xml;
    EXPECT_EQ(instr[2], L"FORMTEXT ") << xml;
}

// The code parameter is read only for the UNHANDLED type; a form field keeps its type as the instruction.
TEST(OdtToDocxFieldmarkCode, FormFieldWithCodeKeepsItsType)
{
    const std::wstring xml = part(L"word/document.xml");
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    const std::vector<std::wstring> instr = instructions(xml);
    ASSERT_EQ(instr.size(), 4u) << xml;
    EXPECT_EQ(instr[3], L"FORMTEXT ") << xml;
}

TEST(OdtToDocxFieldmarkCode, HeaderFieldKeepsItsInstruction)
{
    const std::wstring xml = part(L"word/header1.xml");
    ASSERT_FALSE(xml.empty()) << "word/header1.xml is missing";
    EXPECT_TRUE(is_well_formed(xml));
    const std::vector<std::wstring> instr = instructions(xml);
    ASSERT_EQ(instr.size(), 1u) << xml;
    EXPECT_EQ(instr[0], L"STYLEREF  1 \\* MERGEFORMAT ") << xml;
}

// An unhandled field is a plain field: no form field data and no bookmark with the fieldmark name. Saving such a file
// back to ODT writes a new fieldmark, so a bookmark here came back next to it and grew by one with every save. A form
// field keeps its name and its bookmark.
TEST(OdtToDocxFieldmarkCode, UnhandledFieldHasNoNameOrBookmark)
{
    const std::wstring xml = part(L"word/document.xml");
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_EQ(xml.find(L"w:name w:val=\"__Fieldmark__1_1\""), std::wstring::npos) << xml;
    EXPECT_EQ(xml.find(L"w:name=\"__Fieldmark__1_1\""), std::wstring::npos) << xml;
    EXPECT_EQ(xml.find(L"w:name w:val=\"Bookmark\""), std::wstring::npos) << xml;
    EXPECT_EQ(xml.find(L"w:name=\"Bookmark\""), std::wstring::npos) << xml;
    EXPECT_NE(xml.find(L"<w:name w:val=\"__Fieldmark__3_1\"/>"), std::wstring::npos) << xml;
    EXPECT_NE(xml.find(L"w:name=\"__Fieldmark__3_1\""), std::wstring::npos) << xml;
    const std::vector<std::wstring> instr = instructions(xml);
    ASSERT_EQ(instr.size(), 4u) << xml;
    EXPECT_EQ(instr[0], L" = 3 \\* ROMAN  ") << xml;
}

// The same for an unhandled field in a header: the STYLEREF field keeps its instruction and gets no name or bookmark.
TEST(OdtToDocxFieldmarkCode, UnhandledHeaderFieldHasNoNameOrBookmark)
{
    const std::wstring xml = part(L"word/header1.xml");
    ASSERT_FALSE(xml.empty()) << "word/header1.xml is missing";
    EXPECT_EQ(xml.find(L"w:name w:val=\"Bookmark4\""), std::wstring::npos) << xml;
    EXPECT_EQ(xml.find(L"w:name=\"Bookmark4\""), std::wstring::npos) << xml;
    EXPECT_EQ(xml.find(L"<w:ffData>"), std::wstring::npos) << xml;
    const std::vector<std::wstring> instr = instructions(xml);
    ASSERT_EQ(instr.size(), 1u) << xml;
    EXPECT_EQ(instr[0], L"STYLEREF  1 \\* MERGEFORMAT ") << xml;
}

// The fieldmark name is written into w:ffData/w:name; characters with a meaning in XML are escaped there, as in the
// bookmark that carries the same name. A check box gets its spaces replaced by underscores, as before.
TEST(OdtToDocxFieldmarkCode, FieldNameIsEscaped)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/fieldmark_name.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";
    const std::wstring xml = read_part(dir, L"word/document.xml");
    ASSERT_FALSE(xml.empty()) << "word/document.xml is missing";
    EXPECT_TRUE(is_well_formed(xml)) << xml;
    EXPECT_NE(xml.find(L"<w:name w:val=\"A &quot;b&quot; &lt;c&gt; &amp; d\"/>"), std::wstring::npos) << xml;
    EXPECT_NE(xml.find(L">value</w:t>"), std::wstring::npos) << xml;
    EXPECT_NE(xml.find(L"<w:name w:val=\"C_&quot;1&quot;_&lt;2&gt;_&amp;_3\"/>"), std::wstring::npos) << xml;
    EXPECT_NE(xml.find(L"<w:checked/>"), std::wstring::npos) << xml;
}
