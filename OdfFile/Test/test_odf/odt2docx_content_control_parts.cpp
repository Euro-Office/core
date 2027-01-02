// SPDX-FileCopyrightText: 2027 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX conversion of content controls: every part with a control must be
// valid XML. Parts must declare every prefix they use, also outside the body,
// and the properties of a control must be escaped.

#include "gtest/gtest.h"

#include "common.h"

#include "DesktopEditor/xml/include/xmlutils.h"

#include <string>

namespace
{
// The first of word/<name>1.xml, word/<name>2.xml, ... that contains the text.
std::wstring numbered_part(const std::wstring& dir, const std::wstring& name, const std::wstring& text)
{
    for (int i = 1; i <= 9; ++i)
    {
        const std::wstring part = read_part(dir, L"word/" + name + std::to_wstring(i) + L".xml");
        if (part.find(text) != std::wstring::npos)
            return part;
    }
    return L"";
}

// The element and attribute names whose prefix is not declared where they are
// used. The reader has the prefix in such a name, but knows no namespace for it.
std::wstring undeclared_names(const std::wstring& xml)
{
    std::wstring names;
    XmlUtils::CXmlLiteReader reader;
    if (!reader.FromString(xml))
        return L"<not read>";

    const auto check = [&]()
    {
        const std::wstring name = reader.GetName();
        if (name.find(L':') != std::wstring::npos && reader.GetNamespacePrefix().empty())
            names += name + L" ";
    };
    XmlUtils::XmlNodeType type = XmlUtils::XmlNodeType_None;
    while (reader.Read(type))
    {
        if (type != XmlUtils::XmlNodeType_Element)
            continue;
        check();
        for (bool more = reader.MoveToFirstAttribute(); more; more = reader.MoveToNextAttribute())
            check();
        reader.MoveToElement();
    }
    return names;
}

// The control with this tag, from the tag to its end. Empty if it is lost.
std::wstring control(const std::wstring& part, const std::wstring& tag)
{
    const size_t start = part.find(L"<w:tag w:val=\"" + tag + L"\"/>");
    return start == std::wstring::npos ? L"" : part.substr(start, part.find(L"</w:sdt>", start) - start);
}
} // namespace

TEST(OdtToDocxContentControlParts, UndeclaredNamesAreFound)
{
    EXPECT_EQ(undeclared_names(L"<a xmlns:x=\"u\"><x:b x:c=\"1\"/></a>"), L"");
    EXPECT_EQ(undeclared_names(L"<a><x:b/></a>"), L"x:b ");
    EXPECT_EQ(undeclared_names(L"<a><b x:c=\"1\"/></a>"), L"x:c ");
    EXPECT_EQ(undeclared_names(L"<a><x:b/><c xmlns:x=\"u\"/></a>"), L"x:b ");
}

TEST(OdtToDocxContentControlParts, NamespacesDeclared)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/content_control_parts.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";

    const struct
    {
        std::wstring part, tag, text;
    } controls[] = {
        {read_part(dir, L"word/document.xml"), L"body", L"InBody"},
        {numbered_part(dir, L"header", L"InHeader"), L"header", L"InHeader"},
        {numbered_part(dir, L"header", L"InHeader"), L"header-check", L"<w14:checkbox>"},
        {numbered_part(dir, L"footer", L"InFooter"), L"footer", L"InFooter"},
        {read_part(dir, L"word/footnotes.xml"), L"footnote", L"InFootnote"},
        {read_part(dir, L"word/footnotes.xml"), L"footnote-check", L"<w14:checkbox>"},
        {read_part(dir, L"word/endnotes.xml"), L"endnote", L"InEndnote"},
    };
    for (const auto& c : controls)
    {
        SCOPED_TRACE(std::string(c.tag.begin(), c.tag.end()));
        EXPECT_NE(control(c.part, c.tag).find(c.text), std::wstring::npos) << "the control or its content is lost";
        EXPECT_EQ(undeclared_names(c.part), L"");
    }
}

// Spanish and Portuguese date formats have quoted text. Unescaped, it made
// document.xml malformed, and the document was empty when opened.
TEST(OdtToDocxContentControlParts, DatePropertiesEscaped)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/content_control_date_format.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring document = read_part(dir, L"word/document.xml");
    EXPECT_TRUE(is_well_formed(document));
    EXPECT_NE(document.find(L"AfterDates"), std::wstring::npos);

    const std::wstring date = control(document, L"date");
    EXPECT_NE(date.find(L"<w:dateFormat w:val=\"D &quot;de&quot; MMMM &quot;de&quot; YYYY\"/>"), std::wstring::npos) << date;
    EXPECT_NE(date.find(L"2 de enero de 2027"), std::wstring::npos) << date;

    // No property can end its attribute or open an element.
    const std::wstring odd = control(document, L"odd");
    EXPECT_NE(odd.find(L"w:fullDate=\"&quot;&lt;d&amp;\""), std::wstring::npos) << odd;
    EXPECT_NE(odd.find(L"<w:lid w:val=\"&quot;&lt;l&amp;\"/>"), std::wstring::npos) << odd;
    EXPECT_NE(document.find(L"<w:lock w:val=\"&quot;&lt;k&amp;\"/>"), std::wstring::npos);
}
