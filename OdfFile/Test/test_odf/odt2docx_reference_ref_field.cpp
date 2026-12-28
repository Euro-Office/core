// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX conversion of text:reference-ref (a reference to a reference mark) and of the reference marks
// themselves. The field becomes a REF field that keeps the text it showed, and each mark becomes a bookmark that
// the field points to. Before, neither element was converted: the text of the field was lost.

#include "gtest/gtest.h"
#include "common.h"

#include <string>
#include <vector>

namespace
{
std::wstring document()
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/reference_ref_field.odt");
    return dir.empty() ? std::wstring() : read_part(dir, L"word/document.xml");
}

bool starts_tag(const std::wstring& xml, size_t pos, const std::wstring& tag)
{
    const size_t end = pos + tag.size();
    return xml.compare(pos, tag.size(), tag) == 0 && end < xml.size() &&
           (xml[end] == L'>' || xml[end] == L' ' || xml[end] == L'/');
}

// The elements <outer ...>...</outer>, in document order. Fits this fixture only: no nesting of outer.
std::vector<std::wstring> elements(const std::wstring& xml, const std::wstring& outer)
{
    std::vector<std::wstring> items;
    const std::wstring open = L"<" + outer, close = L"</" + outer + L">";
    size_t pos = 0;
    while ((pos = xml.find(open, pos)) != std::wstring::npos)
    {
        if (!starts_tag(xml, pos, open)) { pos += open.size(); continue; }
        const size_t end = xml.find(close, pos);
        if (end == std::wstring::npos) break;
        items.push_back(xml.substr(pos, end + close.size() - pos));
        pos = end;
    }
    return items;
}

// The text of an element: its <inner> parts joined (no entity decoding, enough for this fixture).
std::wstring joined(const std::wstring& element, const std::wstring& inner)
{
    std::wstring text;
    for (const auto& t : elements(element, inner))
    {
        const size_t open_end = t.find(L'>');
        text += t.substr(open_end + 1, t.size() - open_end - 1 - inner.size() - 3);
    }
    return text;
}

// The paragraph whose text is exactly text, or an empty string.
std::wstring paragraph(const std::wstring& xml, const std::wstring& text)
{
    for (const auto& p : elements(xml, L"w:p"))
        if (joined(p, L"w:t") == text) return p;
    return std::wstring();
}

// The w:id of the bookmarkStart named name, or an empty string.
std::wstring bookmark_id(const std::wstring& xml, const std::wstring& name)
{
    const size_t name_pos = xml.find(L"w:name=\"" + name + L"\"");
    if (name_pos == std::wstring::npos) return std::wstring();
    const size_t start = xml.rfind(L"<w:bookmarkStart ", name_pos);
    const size_t id = xml.find(L"w:id=\"", start);
    if (start == std::wstring::npos || id == std::wstring::npos || id > name_pos) return std::wstring();
    return xml.substr(id + 6, xml.find(L'"', id + 6) - id - 6);
}
}

TEST(OdtToDocxReferenceRef, FieldTextStaysInItsParagraph)
{
    const std::wstring xml = document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(xml));
    EXPECT_FALSE(paragraph(xml, L"Result: 30 units").empty()) << xml;
    EXPECT_FALSE(paragraph(xml, L"On page 1.").empty()) << xml;
    EXPECT_FALSE(paragraph(xml, L"See above end").empty()) << xml;
    EXPECT_FALSE(paragraph(xml, L"Missing Error: Reference source not found end").empty()) << xml;
}

TEST(OdtToDocxReferenceRef, FieldIsARefToTheMarkBookmark)
{
    const std::wstring xml = document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_EQ(joined(paragraph(xml, L"Result: 30 units"), L"w:instrText"), L"REF Ref_total_value \\h") << xml;
    EXPECT_EQ(joined(paragraph(xml, L"See above end"), L"w:instrText"), L"REF Ref_point \\h \\p") << xml;
}

// The switches LibreOffice writes for each reference format; a page reference is a PAGEREF field.
TEST(OdtToDocxReferenceRef, FormatsMapLikeLibreOffice)
{
    const std::wstring xml = document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_EQ(joined(paragraph(xml, L"On page 1."), L"w:instrText"), L"PAGEREF Ref_point \\h") << xml;
    EXPECT_EQ(joined(paragraph(xml, L"Num 2 a"), L"w:instrText"), L"REF Ref_total_value \\h \\r") << xml;
    EXPECT_EQ(joined(paragraph(xml, L"Num 3 b"), L"w:instrText"), L"REF Ref_total_value \\h \\n") << xml;
    EXPECT_EQ(joined(paragraph(xml, L"Num 4 c"), L"w:instrText"), L"REF Ref_total_value \\h \\w") << xml;
    EXPECT_EQ(joined(paragraph(xml, L"Num 5 d"), L"w:instrText"), L"REF Ref_total_value \\h \\n") << xml;
}

// A field whose target does not exist keeps its text and still points to the would-be bookmark.
TEST(OdtToDocxReferenceRef, MissingTargetKeepsText)
{
    const std::wstring xml = document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    const std::wstring p = paragraph(xml, L"Missing Error: Reference source not found end");
    EXPECT_EQ(joined(p, L"w:instrText"), L"REF Ref_gone \\h") << xml;
    EXPECT_EQ(xml.find(L"w:name=\"Ref_gone\""), std::wstring::npos) << xml;
}

// All of the shown text is kept, not only its last text node.
TEST(OdtToDocxReferenceRef, ShownTextWithSpaceElementIsKept)
{
    const std::wstring xml = document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_FALSE(paragraph(xml, L"Caption Fig. 1 end").empty()) << xml;
}

TEST(OdtToDocxReferenceRef, MarksBecomeBookmarks)
{
    const std::wstring xml = document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    const std::wstring range = bookmark_id(xml, L"Ref_total_value");
    const std::wstring point = bookmark_id(xml, L"Ref_point");
    ASSERT_FALSE(range.empty()) << xml;
    ASSERT_FALSE(point.empty()) << xml;
    EXPECT_NE(range, point);
    EXPECT_NE(xml.find(L"<w:bookmarkEnd w:id=\"" + range + L"\"/>"), std::wstring::npos) << xml;
    EXPECT_NE(xml.find(L"<w:bookmarkEnd w:id=\"" + point + L"\"/>"), std::wstring::npos) << xml;
    // The range mark encloses the text it marks.
    const std::wstring total = paragraph(xml, L"Total: 30");
    EXPECT_LT(total.find(L"w:name=\"Ref_total_value\""), total.find(L">30<")) << total;
    EXPECT_GT(total.find(L"<w:bookmarkEnd w:id=\"" + range + L"\"/>"), total.find(L">30<")) << total;
}

TEST(OdtToDocxReferenceRef, UnnamedMarksAreSkipped)
{
    const std::wstring xml = document();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    const std::wstring p = paragraph(xml, L"Blank mark range end");
    ASSERT_FALSE(p.empty()) << xml;
    EXPECT_EQ(p.find(L"<w:bookmarkStart"), std::wstring::npos) << p;
    EXPECT_EQ(p.find(L"<w:bookmarkEnd"), std::wstring::npos) << p;
}
