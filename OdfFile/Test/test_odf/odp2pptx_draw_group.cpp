// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODP draw:g -> PPTX p:grpSp (pptx_slide_context.cpp, pptx_drawings.cpp).

#include "gtest/gtest.h"

#include "common.h"

#include <cstdlib>
#include <string>

namespace
{
// Position of the p:cNvPr of the drawing with this name, or npos.
size_t find_drawing(const std::wstring& xml, const std::wstring& name)
{
    const size_t pos = xml.find(L"name=\"" + name + L"\"");
    return pos == std::wstring::npos ? pos : xml.rfind(L"<p:cNvPr", pos);
}

// The value of attribute attr of the first <tag ...> at or after pos, or -1.
long long attr_after(const std::wstring& xml, size_t pos, const std::wstring& tag, const std::wstring& attr)
{
    const size_t start = xml.find(L"<" + tag + L" ", pos);
    if (start == std::wstring::npos)
        return -1;
    const size_t end = xml.find(L">", start);
    const size_t at = xml.find(L" " + attr + L"=\"", start);
    if (at == std::wstring::npos || at > end)
        return -1;
    return std::stoll(xml.substr(at + attr.size() + 3));
}

size_t count(const std::wstring& xml, const std::wstring& what)
{
    size_t n = 0;
    for (size_t pos = xml.find(what); pos != std::wstring::npos; pos = xml.find(what, pos + 1))
        n++;
    return n;
}

class OdpToPptxGroup : public ::testing::Test
{
protected:
    static void SetUpTestSuite()
    {
        dir_ = new std::wstring(convert_odf_to_ooxml_dir(L"ExampleFiles/draw_group.odp"));
    }
    static void TearDownTestSuite()
    {
        delete dir_;
        dir_ = nullptr;
    }
    std::wstring slide(int n) const
    {
        return read_part(*dir_, L"ppt/slides/slide" + std::to_wstring(n) + L".xml");
    }
    static std::wstring* dir_;
};
std::wstring* OdpToPptxGroup::dir_ = nullptr;
}

// Slide 1: "before", group "outer" (rect A, group "inner" (ellipse B, rect C)), "after".
// Before, each draw:g was dropped and only its children were written.
TEST_F(OdpToPptxGroup, NestedGroupsAreKept)
{
    ASSERT_FALSE(dir_->empty()) << "ODP -> PPTX conversion failed";
    const std::wstring xml = slide(1);
    ASSERT_FALSE(xml.empty()) << "ppt/slides/slide1.xml is missing";
    EXPECT_TRUE(is_well_formed(xml));

    ASSERT_EQ(count(xml, L"<p:grpSp>"), 2u);
    ASSERT_EQ(count(xml, L"</p:grpSp>"), 2u);

    const size_t before = find_drawing(xml, L"before");
    const size_t outer = find_drawing(xml, L"outer");
    const size_t a = find_drawing(xml, L"A");
    const size_t inner = find_drawing(xml, L"inner");
    const size_t b = find_drawing(xml, L"B");
    const size_t c = find_drawing(xml, L"C");
    const size_t after = find_drawing(xml, L"after");
    for (size_t pos : {before, outer, a, inner, b, c, after})
        ASSERT_NE(pos, std::wstring::npos);

    EXPECT_LT(before, outer);
    EXPECT_LT(outer, a);
    EXPECT_LT(a, inner);
    EXPECT_LT(inner, b);
    EXPECT_LT(b, c);
    EXPECT_LT(c, after);

    // "outer" and "inner" are the names of the two groups, "before" and "after" are outside both.
    const size_t open1 = xml.find(L"<p:grpSp>");
    const size_t open2 = xml.find(L"<p:grpSp>", open1 + 1);
    const size_t close1 = xml.find(L"</p:grpSp>");
    const size_t close2 = xml.find(L"</p:grpSp>", close1 + 1);
    EXPECT_LT(before, open1);
    EXPECT_LT(open1, outer);
    EXPECT_LT(a, open2);
    EXPECT_LT(open2, inner);
    EXPECT_LT(c, close1);
    EXPECT_LT(close2, after);
}

// ODF children have slide coordinates: the group maps its child space 1:1 onto the bounding box of its
// children (2cm..14cm x 2cm..7cm; 1cm = 360000 EMU).
TEST_F(OdpToPptxGroup, GroupBoxIsTheChildrenBox)
{
    ASSERT_FALSE(dir_->empty()) << "ODP -> PPTX conversion failed";
    const std::wstring xml = slide(1);
    const size_t outer = find_drawing(xml, L"outer");
    ASSERT_NE(outer, std::wstring::npos);

    const long long x = attr_after(xml, outer, L"a:off", L"x");
    const long long y = attr_after(xml, outer, L"a:off", L"y");
    const long long cx = attr_after(xml, outer, L"a:ext", L"cx");
    const long long cy = attr_after(xml, outer, L"a:ext", L"cy");
    EXPECT_EQ(attr_after(xml, outer, L"a:chOff", L"x"), x);
    EXPECT_EQ(attr_after(xml, outer, L"a:chOff", L"y"), y);
    EXPECT_EQ(attr_after(xml, outer, L"a:chExt", L"cx"), cx);
    EXPECT_EQ(attr_after(xml, outer, L"a:chExt", L"cy"), cy);

    // The reader's length conversion is not exact to the EMU (2cm comes out a few dozen EMU above 720000),
    // so the box is checked against the children's own rects and only roughly against the centimetres.
    EXPECT_LE(std::llabs(x - 720000), 720);
    EXPECT_LE(std::llabs(y - 720000), 720);
    EXPECT_LE(std::llabs(cx - 4320000), 4320);
    EXPECT_LE(std::llabs(cy - 1800000), 1800);

    // A child keeps its slide position: A is the top left child, C the bottom right one.
    const size_t a = find_drawing(xml, L"A");
    const size_t c = find_drawing(xml, L"C");
    ASSERT_NE(a, std::wstring::npos);
    ASSERT_NE(c, std::wstring::npos);
    EXPECT_EQ(attr_after(xml, a, L"a:off", L"x"), x);
    EXPECT_EQ(attr_after(xml, a, L"a:off", L"y"), y);
    EXPECT_EQ(attr_after(xml, c, L"a:off", L"x") + attr_after(xml, c, L"a:ext", L"cx"), x + cx);
    EXPECT_EQ(attr_after(xml, c, L"a:off", L"y") + attr_after(xml, c, L"a:ext", L"cy"), y + cy);
}

// The entrance effect of slide 1 targets the group (smil:targetElement="id1"). Before, the target was not
// found and the effect was dropped.
TEST_F(OdpToPptxGroup, AnimationTargetsTheGroup)
{
    ASSERT_FALSE(dir_->empty()) << "ODP -> PPTX conversion failed";
    const std::wstring xml = slide(1);
    const size_t outer = find_drawing(xml, L"outer");
    ASSERT_NE(outer, std::wstring::npos);

    const long long id = attr_after(xml, outer, L"p:cNvPr", L"id");
    ASSERT_GT(id, 0);
    const size_t target = xml.find(L"<p:spTgt ");
    ASSERT_NE(target, std::wstring::npos) << "the effect on the group is missing";
    EXPECT_EQ(attr_after(xml, target, L"p:spTgt", L"spid"), id);
}

// Slide 2: a group that holds the title placeholder. PowerPoint cannot group placeholders, so this group
// stays flat and both drawings are kept.
TEST_F(OdpToPptxGroup, GroupWithPlaceholderStaysFlat)
{
    ASSERT_FALSE(dir_->empty()) << "ODP -> PPTX conversion failed";
    const std::wstring xml = slide(2);
    ASSERT_FALSE(xml.empty()) << "ppt/slides/slide2.xml is missing";
    EXPECT_TRUE(is_well_formed(xml));

    EXPECT_EQ(count(xml, L"<p:grpSp>"), 0u);
    EXPECT_NE(xml.find(L"<p:ph type=\"title\""), std::wstring::npos);
    EXPECT_NE(find_drawing(xml, L"D"), std::wstring::npos);
}

// Slide 3: a group named "R & D" and a group whose only child (an empty frame) is not written, with an
// entrance effect on that empty group. The name is escaped, and the dropped group leaves no effect that
// targets a missing shape.
TEST_F(OdpToPptxGroup, GroupNameIsEscapedAndDroppedGroupHasNoTarget)
{
    ASSERT_FALSE(dir_->empty()) << "ODP -> PPTX conversion failed";
    const std::wstring xml = slide(3);
    ASSERT_FALSE(xml.empty()) << "ppt/slides/slide3.xml is missing";
    EXPECT_TRUE(is_well_formed(xml));

    EXPECT_EQ(count(xml, L"<p:grpSp>"), 1u);
    EXPECT_NE(find_drawing(xml, L"R &amp; D"), std::wstring::npos);
    EXPECT_EQ(find_drawing(xml, L"empty"), std::wstring::npos);

    for (size_t target = xml.find(L"<p:spTgt "); target != std::wstring::npos;
         target = xml.find(L"<p:spTgt ", target + 1))
    {
        const long long spid = attr_after(xml, target, L"p:spTgt", L"spid");
        EXPECT_NE(xml.find(L"<p:cNvPr id=\"" + std::to_wstring(spid) + L"\""), std::wstring::npos)
            << "effect targets the missing shape " << spid;
    }
}
