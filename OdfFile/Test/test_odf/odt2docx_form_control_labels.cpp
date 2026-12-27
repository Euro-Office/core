// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX conversion of form controls that a text document shows as a text box: the text of label controls
// (form:fixed-text, text in form:label) and of option buttons (form:radio) is written into the box. Before, a label
// wrote its empty current value and an option button wrote nothing, so the text was missing when the document was
// opened and gone after it was saved again.

#include "gtest/gtest.h"
#include "common.h"

#include <string>
#include <vector>

namespace
{
std::wstring document_xml()
{
    static const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/form_control_labels.odt");
    return dir.empty() ? std::wstring() : read_part(dir, L"word/document.xml");
}

bool starts_tag(const std::wstring& xml, size_t pos, const std::wstring& tag)
{
    const size_t end = pos + tag.size();
    return xml.compare(pos, tag.size(), tag) == 0 && end < xml.size() && (xml[end] == L'>' || xml[end] == L' ');
}

// The elements <outer ...>...</outer>, in document order. Fits these fixtures only: no nesting of outer.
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

// The text of an element: its <w:t> parts joined (no entity decoding, enough for these fixtures).
std::wstring joined(const std::wstring& element)
{
    std::wstring text;
    for (const auto& t : elements(element, L"w:t"))
    {
        const size_t open_end = t.find(L'>');
        text += t.substr(open_end + 1, t.size() - open_end - 1 - 6);
    }
    return text;
}

// The text box contents (w:txbxContent) whose text is exactly text.
std::vector<std::wstring> boxes_with_text(const std::wstring& xml, const std::wstring& text)
{
    std::vector<std::wstring> boxes;
    for (const auto& box : elements(xml, L"w:txbxContent"))
        if (joined(box) == text) boxes.push_back(box);
    return boxes;
}
}

TEST(OdtFormControlLabels, LabelControlShowsItsLabel)
{
    const std::wstring xml = document_xml();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_TRUE(is_well_formed(xml));
    EXPECT_FALSE(boxes_with_text(xml, L"Name label").empty()) << xml;
    EXPECT_FALSE(boxes_with_text(xml, L"Q&amp;A").empty()) << xml;
}

TEST(OdtFormControlLabels, LabelControlWithEmptyLabelShowsItsValue)
{
    const std::wstring xml = document_xml();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_FALSE(boxes_with_text(xml, L"Fallback value").empty()) << xml;
}

TEST(OdtFormControlLabels, OptionButtonShowsStateAndLabel)
{
    const std::wstring xml = document_xml();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    EXPECT_FALSE(boxes_with_text(xml, L"◉ Choice A").empty()) << xml;
    EXPECT_FALSE(boxes_with_text(xml, L"○ Choice B").empty()) << xml;
}

TEST(OdtFormControlLabels, OptionButtonIsNotWrittenAsCheckbox)
{
    const std::wstring xml = document_xml();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    for (const auto& box : elements(xml, L"w:txbxContent"))
    {
        if (box.find(L"w14:checkbox") == std::wstring::npos) continue;
        EXPECT_NE(box.find(L"Check C"), std::wstring::npos) << box;
        EXPECT_EQ(box.find(L"Choice"), std::wstring::npos) << box;
    }
}

TEST(OdtFormControlLabels, CheckboxKeepsItsContentControlAndLabel)
{
    const std::wstring xml = document_xml();
    ASSERT_FALSE(xml.empty()) << "ODT -> DOCX conversion failed";
    const std::vector<std::wstring> boxes = boxes_with_text(xml, L"☒Check C");
    ASSERT_FALSE(boxes.empty()) << xml;
    EXPECT_NE(boxes.front().find(L"<w14:checked w14:val=\"1\"/>"), std::wstring::npos) << boxes.front();
}
