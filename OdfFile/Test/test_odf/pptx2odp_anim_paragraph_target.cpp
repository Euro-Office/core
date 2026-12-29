// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// Animation targets on paragraphs of a text box, PPTX -> ODP
// (p:txEl/p:pRg in PptxConverter, paragraph xml:id from odp_conversion_context).

#include "gtest/gtest.h"

#include "common.h"

#include <regex>
#include <string>
#include <vector>

namespace
{
    // The fixture: text box "Box" (sp id 2) with the paragraph "Intro" and the bulleted paragraphs "One" and
    // "Two"; the main sequence has five on-click appear effects: p:pRg 0, 1 and 2, the whole box, and p:pRg 5
    // (the box has no sixth paragraph).
    class PptxToOdpAnimParagraphTarget : public ::testing::Test
    {
    protected:
        static void SetUpTestSuite()
        {
            const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/anim_paragraph_target.pptx");
            if (!dir.empty())
                content_ = read_part(dir, L"content.xml");
        }

        // xml:id of the text box, or an empty string.
        static std::wstring frame_id()
        {
            std::wsmatch m;
            if (std::regex_search(content_, m, std::wregex(L"<draw:frame xml:id=\"([^\"]+)\"[^>]* draw:name=\"Box\"")))
                return m[1];
            return std::wstring();
        }

        // xml:id of the text:p whose text is the given text, or an empty string.
        static std::wstring paragraph_id(const std::wstring& text)
        {
            const std::wregex paragraph(L"<text:p( [^>]*)?>(.*?)</text:p>");
            const std::wregex tag(L"<[^>]*>");
            const std::wregex id(L" xml:id=\"([^\"]+)\"");
            for (std::wsregex_iterator it(content_.begin(), content_.end(), paragraph), end; it != end; ++it)
            {
                if (std::regex_replace((*it)[2].str(), tag, L"") != text)
                    continue;
                const std::wstring attributes = (*it)[1];
                std::wsmatch m;
                return std::regex_search(attributes, m, id) ? m[1].str() : std::wstring();
            }
            return std::wstring();
        }

        static std::wstring content_;
    };
    std::wstring PptxToOdpAnimParagraphTarget::content_;
}

TEST_F(PptxToOdpAnimParagraphTarget, ContentIsWellFormed)
{
    ASSERT_FALSE(content_.empty()) << "PPTX -> ODP conversion failed";
    EXPECT_TRUE(is_well_formed(content_));
    EXPECT_FALSE(frame_id().empty()) << "the text box has no xml:id";
}

// Each paragraph an effect targets gets an id of its own.
TEST_F(PptxToOdpAnimParagraphTarget, TargetedParagraphsHaveIds)
{
    ASSERT_FALSE(content_.empty());
    const std::wstring box = frame_id();
    const std::wstring intro = paragraph_id(L"Intro"), one = paragraph_id(L"One"), two = paragraph_id(L"Two");
    EXPECT_FALSE(intro.empty()) << "paragraph Intro has no xml:id";
    EXPECT_FALSE(one.empty()) << "paragraph One has no xml:id";
    EXPECT_FALSE(two.empty()) << "paragraph Two has no xml:id";
    EXPECT_NE(intro, one);
    EXPECT_NE(one, two);
    EXPECT_NE(intro, two);
    EXPECT_NE(intro, box);
}

// The effects on paragraphs 0, 1 and 2 target those paragraphs, the effect on the box and the
// effect on a paragraph the box does not have target the box.
TEST_F(PptxToOdpAnimParagraphTarget, EffectsTargetTheirParagraph)
{
    ASSERT_FALSE(content_.empty());
    std::vector<std::wstring> targets;
    const std::wregex target(L"smil:targetElement=\"([^\"]*)\"");
    for (std::wsregex_iterator it(content_.begin(), content_.end(), target), end; it != end; ++it)
        targets.push_back((*it)[1]);

    const std::wstring box = frame_id();
    const std::vector<std::wstring> expected = {
        paragraph_id(L"Intro"), paragraph_id(L"One"), paragraph_id(L"Two"), box, box};
    EXPECT_EQ(targets, expected);
}
