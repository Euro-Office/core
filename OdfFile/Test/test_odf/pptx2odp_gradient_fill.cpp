// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// PPTX -> ODP: a gradient fill is written as a named <draw:gradient> in styles.xml.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

// The display name attribute is draw:display-name, it used to be written as draw:display_name.
TEST(PptxToOdp, GradientFillDisplayName)
{
    const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/gradient_fill.pptx");
    ASSERT_FALSE(dir.empty()) << "PPTX -> ODP conversion failed";

    const std::wstring xml = read_part(dir, L"styles.xml");
    ASSERT_FALSE(xml.empty()) << "styles.xml is missing";
    EXPECT_TRUE(is_well_formed(xml));

    const size_t begin = xml.find(L"<draw:gradient ");
    ASSERT_NE(begin, std::wstring::npos) << "no gradient";
    const std::wstring gradient = xml.substr(begin, xml.find(L">", begin) - begin);

    EXPECT_NE(gradient.find(L"draw:display-name=\""), std::wstring::npos) << gradient;
    EXPECT_EQ(xml.find(L"draw:display_name"), std::wstring::npos);
}
