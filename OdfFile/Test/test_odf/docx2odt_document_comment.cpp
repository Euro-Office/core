// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT conversion of a comment stored in word/commentsDocument.xml.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
    // Value of an attribute of the element that starts at 'from'.
    std::wstring attribute(const std::wstring& xml, size_t from, const std::wstring& name)
    {
        const size_t end = xml.find(L">", from);
        const std::wstring marker = L" " + name + L"=\"";
        const size_t at = xml.find(marker, from);
        if (end == std::wstring::npos || at == std::wstring::npos || at > end)
            return L"";
        const size_t begin = at + marker.size();
        return xml.substr(begin, xml.find(L'"', begin) - begin);
    }

    // The style named 'name', or an empty string if it is missing.
    std::wstring named_style(const std::wstring& xml, const std::wstring& name)
    {
        for (size_t at = xml.find(L"<style:style "); at != std::wstring::npos;
             at = xml.find(L"<style:style ", at + 1))
        {
            if (attribute(xml, at, L"style:name") == name)
                return xml.substr(at, xml.find(L"</style:style>", at) - at);
        }
        return L"";
    }

TEST(DocxToOdtDocumentComment, KeepsCommentAndFirstParagraphProperties)
{
    const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/document_comment.docx");
    ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";

    const std::wstring content = read_part(dir, L"content.xml");
    const std::wstring styles = read_part(dir, L"styles.xml");
    ASSERT_FALSE(content.empty()) << "content.xml is missing";
    ASSERT_FALSE(styles.empty()) << "styles.xml is missing";

    EXPECT_NE(content.find(L"Document note"), std::wstring::npos) << content;

    const size_t at = content.find(L"Body");
    ASSERT_NE(at, std::wstring::npos) << "body paragraph not found";
    const size_t begin = content.rfind(L"<text:p", at);
    const size_t end   = content.find(L"</text:p>", at);
    ASSERT_NE(begin, std::wstring::npos) << "body paragraph start not found";
    ASSERT_NE(end, std::wstring::npos) << "body paragraph end not found";
    const std::wstring paragraph = content.substr(begin, end + 9 - begin);
    const std::wstring styleName = attribute(paragraph, 0, L"text:style-name");
    ASSERT_FALSE(styleName.empty()) << paragraph;
    const std::wstring style = named_style(content, styleName);
    ASSERT_FALSE(style.empty()) << "automatic paragraph style not found: " << styleName;
    EXPECT_EQ(attribute(style, 0, L"style:parent-style-name"), L"FirstStyle") << style;
    const size_t paragraphProperties = style.find(L"<style:paragraph-properties");
    ASSERT_NE(paragraphProperties, std::wstring::npos) << "paragraph properties not found: " << style;
    EXPECT_EQ(attribute(style, paragraphProperties, L"fo:text-align"), L"center") << style;

    const size_t layout = styles.find(L"<style:page-layout ");
    ASSERT_NE(layout, std::wstring::npos) << "page layout not found";
    const size_t properties = styles.find(L"<style:page-layout-properties", layout);
    ASSERT_NE(properties, std::wstring::npos) << "page layout properties not found";
    EXPECT_EQ(attribute(styles, properties, L"fo:page-width"), L"21.59cm") << styles;
    EXPECT_EQ(attribute(styles, properties, L"fo:page-height"), L"27.94cm") << styles;
    EXPECT_EQ(attribute(styles, properties, L"fo:margin-top"), L"2.54cm") << styles;
    EXPECT_EQ(attribute(styles, properties, L"fo:margin-right"), L"3.175cm") << styles;
    EXPECT_EQ(attribute(styles, properties, L"fo:margin-bottom"), L"2.54cm") << styles;
    EXPECT_EQ(attribute(styles, properties, L"fo:margin-left"), L"3.528cm") << styles;
}
} // namespace
