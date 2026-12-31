// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// Animation targets on paragraphs of a text box, ODF -> PPTX
// (paragraph xml:id in pptx_slide_context, p:txEl in pptx_animation_context).

#include "gtest/gtest.h"

#include "common.h"

#include <iterator>
#include <regex>
#include <set>
#include <string>

namespace
{
    // The fixture: text box "Box" (draw:id "box") with the paragraph "Intro" (id1) and a two-item list
    // (id2, id3); the main sequence has four on-click appear effects on id1, id2, id3 and on the box.
    class OdpToPptxAnimParagraphTarget : public ::testing::Test
    {
    protected:
        static void SetUpTestSuite()
        {
            const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/anim_paragraph_target.odp");
            if (!dir.empty())
                slide_ = read_part(dir, L"ppt/slides/slide1.xml");
        }

        static size_t count(const std::wstring& what)
        {
            size_t n = 0;
            for (size_t pos = slide_.find(what); pos != std::wstring::npos; pos = slide_.find(what, pos + 1))
                n++;
            return n;
        }

        static std::wstring slide_;
    };
    std::wstring OdpToPptxAnimParagraphTarget::slide_;
}

TEST_F(OdpToPptxAnimParagraphTarget, SlideIsWellFormed)
{
    ASSERT_FALSE(slide_.empty()) << "ODP -> PPTX conversion failed";
    EXPECT_TRUE(is_well_formed(slide_));
    EXPECT_EQ(count(L"<a:p>"), 3u) << "the text box has three paragraphs";
}

// Each effect keeps its target: three on one paragraph each, one on the whole shape.
TEST_F(OdpToPptxAnimParagraphTarget, EveryEffectKeepsItsTarget)
{
    ASSERT_FALSE(slide_.empty());
    EXPECT_EQ(count(L"<p:spTgt "), 4u) << "an effect was dropped";
    EXPECT_EQ(count(L"<p:txEl>"), 3u);
    EXPECT_EQ(count(L"<p:pRg st=\"0\" end=\"0\"/>"), 1u) << "effect on the first paragraph";
    EXPECT_EQ(count(L"<p:pRg st=\"1\" end=\"1\"/>"), 1u) << "effect on the first list item";
    EXPECT_EQ(count(L"<p:pRg st=\"2\" end=\"2\"/>"), 1u) << "effect on the second list item";
    const std::wregex wholeShape(L"<p:spTgt spid=\"[0-9]+\"/>");
    EXPECT_EQ(std::distance(std::wsregex_iterator(slide_.begin(), slide_.end(), wholeShape), std::wsregex_iterator()), 1)
        << "effect on the whole text box";
}

// All targets point at the text box, whose own id is not replaced by a paragraph id.
TEST_F(OdpToPptxAnimParagraphTarget, TargetsAreTheTextBox)
{
    ASSERT_FALSE(slide_.empty());
    std::wsmatch m;
    ASSERT_TRUE(std::regex_search(slide_, m, std::wregex(L"<p:cNvPr id=\"([0-9]+)\" name=\"Box\"")));
    const std::wstring boxId = m[1];

    std::set<std::wstring> spids;
    const std::wregex spTgt(L"<p:spTgt spid=\"([0-9]+)\"");
    for (std::wsregex_iterator it(slide_.begin(), slide_.end(), spTgt), end; it != end; ++it)
        spids.insert((*it)[1]);
    EXPECT_EQ(spids, std::set<std::wstring>{boxId});
}

namespace
{
    // The fixture: text box "Box" with the paragraphs "A", an empty paragraph without a style (pe), "B" (pb)
    // and a last empty paragraph without a style (pz); four on-click appear effects on pe, pb, pz and on the
    // box. The empty paragraphs get no a:p, so the text body has two.
    class OdpToPptxAnimEmptyParagraphTarget : public ::testing::Test
    {
    protected:
        static void SetUpTestSuite()
        {
            const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/anim_paragraph_target_empty.odp");
            if (!dir.empty())
                slide_ = read_part(dir, L"ppt/slides/slide1.xml");
        }

        static size_t count(const std::wstring& what)
        {
            size_t n = 0;
            for (size_t pos = slide_.find(what); pos != std::wstring::npos; pos = slide_.find(what, pos + 1))
                n++;
            return n;
        }

        static std::wstring slide_;
    };
    std::wstring OdpToPptxAnimEmptyParagraphTarget::slide_;
}

// p:pRg counts the a:p of the text body: an effect on a paragraph that has no a:p must not take the index
// of the next paragraph or point past the last one.
TEST_F(OdpToPptxAnimEmptyParagraphTarget, EffectsOnEmptyParagraphsDoNotMoveToOtherParagraphs)
{
    ASSERT_FALSE(slide_.empty()) << "ODP -> PPTX conversion failed";
    EXPECT_TRUE(is_well_formed(slide_));
    EXPECT_EQ(count(L"<a:p>"), 2u) << "the empty paragraphs get no a:p";
    EXPECT_EQ(count(L"<p:pRg st=\"1\" end=\"1\"/>"), 1u) << "only the effect on B targets the second a:p";
    EXPECT_EQ(count(L"<p:pRg st=\"2\""), 0u) << "an effect points past the last a:p";
    EXPECT_EQ(count(L"<p:txEl>"), 1u);
    const std::wregex wholeShape(L"<p:spTgt spid=\"[0-9]+\"/>");
    EXPECT_EQ(std::distance(std::wsregex_iterator(slide_.begin(), slide_.end(), wholeShape), std::wsregex_iterator()), 1)
        << "effect on the whole text box";
}
