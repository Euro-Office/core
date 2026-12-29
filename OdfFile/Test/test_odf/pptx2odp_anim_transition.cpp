// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// PPTX -> ODP: a slide with both a transition and animations.

#include "gtest/gtest.h"

#include "common.h"

#include <string>
#include <vector>

// The text of each <draw:page> element of content.xml, in the order of the slides.
static std::vector<std::wstring> slide_pages(const std::wstring& content)
{
    std::vector<std::wstring> pages;
    const std::wstring open = L"<draw:page ";
    const std::wstring close = L"</draw:page>";
    for (size_t pos = content.find(open); pos != std::wstring::npos; pos = content.find(open, pos))
    {
        const size_t end = content.find(close, pos);
        if (end == std::wstring::npos)
            break;
        pages.push_back(content.substr(pos, end - pos));
        pos = end;
    }
    return pages;
}

// The par that holds the transition begins with the slide: smil:begin="<draw:id of the page>.begin".
static bool transition_begins_with_slide(const std::wstring& page)
{
    const std::wstring attr = L"draw:id=\"";
    const size_t at = page.find(attr);
    if (at == std::wstring::npos || at > page.find(L'>'))
        return false;
    const size_t begin = at + attr.size();
    const std::wstring id = page.substr(begin, page.find(L'"', begin) - begin);
    return !id.empty() && page.find(L"smil:begin=\"" + id + L".begin\"") != std::wstring::npos;
}

static size_t count_of(const std::wstring& text, const std::wstring& what)
{
    size_t count = 0;
    for (size_t pos = text.find(what); pos != std::wstring::npos; pos = text.find(what, pos + what.size()))
        ++count;
    return count;
}

// The transition is in the first par inside the outer par of the slide timing:
// readers take the slide transition from there.
static bool transition_in_first_par(const std::wstring& page)
{
    const size_t outer = page.find(L"<anim:par");
    if (outer == std::wstring::npos)
        return false;
    const size_t first = page.find(L"<anim:par", outer + 1);
    if (first == std::wstring::npos)
        return false;
    const size_t second = page.find(L"<anim:par", first + 1);
    const size_t transition = page.find(L"<anim:transitionFilter");
    return transition != std::wstring::npos && transition > first && transition < second;
}

// ExampleFiles/anim_transition.pptx has three slides, each with a fade transition
// and one on-click entrance effect on its text box. On slide 1 the outer time
// node is the timing root (nodeType="tmRoot"), as PowerPoint writes it; on
// slide 2 the outer time node has no node type; slide 3 is slide 1 with one more
// par in the timing root, before the main sequence. Before, the transition got a
// timing root of its own that replaced the slide's animations: all slides kept
// the transition and lost their effects.
class PptxToOdpAnimTransition : public testing::Test
{
protected:
    static void SetUpTestSuite()
    {
        const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/anim_transition.pptx");
        if (dir.empty())
            return;
        content_ = read_part(dir, L"content.xml");
        pages_ = slide_pages(content_);
    }

    static std::wstring content_;
    static std::vector<std::wstring> pages_;
};

std::wstring PptxToOdpAnimTransition::content_;
std::vector<std::wstring> PptxToOdpAnimTransition::pages_;

TEST_F(PptxToOdpAnimTransition, ContentIsWellFormed)
{
    ASSERT_FALSE(content_.empty()) << "PPTX -> ODP conversion failed or content.xml is missing";
    EXPECT_TRUE(is_well_formed(content_));
    EXPECT_EQ(3u, pages_.size());
}

// The timing root holds the transition first, then the main sequence with the effect.
TEST_F(PptxToOdpAnimTransition, TimingRootKeepsEffectsAndTransition)
{
    ASSERT_GE(pages_.size(), 1u);
    const std::wstring& page = pages_[0];

    EXPECT_EQ(1u, count_of(page, L"presentation:node-type=\"timing-root\""));
    EXPECT_EQ(1u, count_of(page, L"presentation:node-type=\"main-sequence\""));
    EXPECT_EQ(1u, count_of(page, L"presentation:node-type=\"on-click\""));
    EXPECT_EQ(1u, count_of(page, L"smil:targetElement="));
    EXPECT_EQ(1u, count_of(page, L"<anim:transitionFilter"));

    const size_t transition = page.find(L"<anim:transitionFilter");
    const size_t sequence = page.find(L"presentation:node-type=\"main-sequence\"");
    ASSERT_NE(std::wstring::npos, transition);
    ASSERT_NE(std::wstring::npos, sequence);
    EXPECT_LT(transition, sequence) << "the transition is not the first child of the timing root";
    EXPECT_TRUE(transition_in_first_par(page));
    EXPECT_TRUE(transition_begins_with_slide(page));
}

// Without a timing root node the transition is added to the slide timing, first.
TEST_F(PptxToOdpAnimTransition, TimingWithoutRootNodeKeepsEffectsAndTransition)
{
    ASSERT_GE(pages_.size(), 2u);
    const std::wstring& page = pages_[1];

    EXPECT_EQ(1u, count_of(page, L"presentation:node-type=\"main-sequence\""));
    EXPECT_EQ(1u, count_of(page, L"presentation:node-type=\"on-click\""));
    EXPECT_EQ(1u, count_of(page, L"smil:targetElement="));
    EXPECT_EQ(1u, count_of(page, L"<anim:transitionFilter"));
    EXPECT_TRUE(transition_in_first_par(page));
    EXPECT_TRUE(transition_begins_with_slide(page));
}

// A timing root that already holds a par gets the transition before that par.
TEST_F(PptxToOdpAnimTransition, TimingRootWithParKeepsTransitionFirst)
{
    ASSERT_GE(pages_.size(), 3u);
    const std::wstring& page = pages_[2];

    EXPECT_EQ(1u, count_of(page, L"presentation:node-type=\"timing-root\""));
    EXPECT_EQ(1u, count_of(page, L"presentation:node-type=\"main-sequence\""));
    EXPECT_EQ(1u, count_of(page, L"presentation:node-type=\"on-click\""));
    EXPECT_EQ(2u, count_of(page, L"smil:targetElement="));
    EXPECT_EQ(1u, count_of(page, L"<anim:transitionFilter"));
    EXPECT_TRUE(transition_in_first_par(page));
    EXPECT_TRUE(transition_begins_with_slide(page));
}
