// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX of tracked changes whose author or date holds characters that XML escapes.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
size_t count_of(const std::wstring& text, const std::wstring& what)
{
    size_t n = 0;
    for (size_t pos = text.find(what); pos != std::wstring::npos; pos = text.find(what, pos + what.size()))
        ++n;
    return n;
}
}

// The fixture has a tracked insertion whose dc:creator is  A&B "Q" <x> O'Brien  and a tracked
// deletion in the attribute form (office:chg-author, office:chg-date-time) whose date holds '"' and
// '<'. The deletion holds a text box with styled text, so its w:del is written both around the
// anchor run and around the run inside the text box. Each value must be escaped exactly once.
TEST(OdtToDocxTrackedChangeAuthor, AuthorAndDateEscapedOnce)
{
    const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/tracked_change_author_escape.odt");
    ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";

    const std::wstring document = read_part(dir, L"word/document.xml");
    ASSERT_FALSE(document.empty()) << "word/document.xml is missing";
    EXPECT_TRUE(is_well_formed(document)) << document.substr(0, 3000);

    for (const wchar_t* twice : {L"&amp;amp;", L"&amp;quot;", L"&amp;lt;", L"&amp;gt;", L"&amp;apos;"})
        EXPECT_EQ(document.find(twice), std::wstring::npos) << "escaped twice: " << twice;

    // The insertion spans two paragraphs. How many w:ins it becomes is not what this test is about,
    // so it only asks that there is one and that every w:ins carries the escaped author and date.
    const size_t insertions = count_of(document, L"<w:ins w:date=\"2026-01-01T00:00:00\" "
                                                 L"w:author=\"A&amp;B &quot;Q&quot; &lt;x&gt; O&apos;Brien\"");
    EXPECT_GE(insertions, 1u) << document.substr(0, 3000);
    EXPECT_EQ(insertions, count_of(document, L"<w:ins "));

    const std::wstring deletion = L"<w:del w:date=\"2026-01-02T00:00:00&quot;&lt;x\" w:author=\"C&amp;D\"";
    EXPECT_EQ(count_of(document, deletion), 2u) << document.substr(0, 3000);
    EXPECT_EQ(count_of(document, L"<w:del "), 2u);
    EXPECT_NE(document.find(L"<w:delText>BoxWord</w:delText>"), std::wstring::npos);
}
