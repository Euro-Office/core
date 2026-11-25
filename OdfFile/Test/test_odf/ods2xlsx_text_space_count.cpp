// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS -> XLSX conversion of text:s (ODF 1.3 part 3, 6.1.3): text:c spaces, read from the file. The count is
// limited as LibreOffice limits it (xmloff XMLCharContext): at most 65535 spaces, one for a count below 1.
// text:c="2147483647" used to ask for an 8 GiB string, and x2t failed on it or ran out of memory.

#include "gtest/gtest.h"

#include "common.h"

#include <string>
#include <vector>

namespace
{
const size_t max_spaces = 65535;

// The text of each shared string of the converted file, tags removed, in order.
std::vector<std::wstring> shared_strings(const std::wstring& file)
{
    std::vector<std::wstring> out;
    const std::wstring dir = convert_odf_to_ooxml_dir(file);
    if (dir.empty())
        return out;
    const std::wstring xml = read_part(dir, L"xl/sharedStrings.xml");
    size_t pos = 0;
    while ((pos = xml.find(L"<si>", pos)) != std::wstring::npos)
    {
        const size_t end = xml.find(L"</si>", pos);
        if (end == std::wstring::npos)
            break;
        std::wstring text;
        bool in_tag = false;
        for (size_t i = pos + 4; i < end; ++i)
        {
            if (xml[i] == L'<')
                in_tag = true;
            else if (xml[i] == L'>')
                in_tag = false;
            else if (!in_tag)
                text += xml[i];
        }
        out.push_back(text);
        pos = end;
    }
    return out;
}

std::wstring spaced(const std::wstring& marker, size_t spaces)
{
    return marker + std::wstring(spaces, L' ') + marker;
}
}

TEST(OdsToXlsxTextSpaceCount, CountsUpToTheLimitAreKept)
{
    const std::vector<std::wstring> strings = shared_strings(L"ExampleFiles/text_s_counts.ods");
    ASSERT_EQ(strings.size(), 5u) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(strings[0], spaced(L"c3", 3));
    EXPECT_EQ(strings[1], spaced(L"c1", 1)); // no text:c
    EXPECT_EQ(strings[2], spaced(L"c0", 1)); // text:c="0"
    EXPECT_EQ(strings[3], spaced(L"max", max_spaces));
    EXPECT_EQ(strings[4], spaced(L"over", max_spaces)); // text:c="65536"
}

TEST(OdsToXlsxTextSpaceCount, MillionSpacesAreLimited)
{
    const std::vector<std::wstring> strings = shared_strings(L"ExampleFiles/text_s_count_1000000.ods");
    ASSERT_EQ(strings.size(), 1u) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(strings[0], L"a" + std::wstring(max_spaces, L' ') + L"b");
}

TEST(OdsToXlsxTextSpaceCount, LargestCountIsLimited)
{
    const std::vector<std::wstring> strings = shared_strings(L"ExampleFiles/text_s_count_2147483647.ods");
    ASSERT_EQ(strings.size(), 1u) << "ODS -> XLSX conversion failed";
    EXPECT_EQ(strings[0], L"a" + std::wstring(max_spaces, L' ') + L"b");
}
