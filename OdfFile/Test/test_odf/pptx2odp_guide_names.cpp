// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// Operands of DrawingML guide formulas (a:gd) become draw:equation references.
// Built-in guides (wd2, hc, ss, cd4, ...) must become formulas of logwidth and
// logheight, every guide must be referenced as "?name", and every equation name
// must consist of letters and digits only: a reference "?name" ends at the
// first other character, so "?f4.1" would point to the equation "f4".

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	class PptxToOdpGuideNames : public ::testing::Test
	{
	protected:
		static void SetUpTestSuite()
		{
			const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/custom_geometry_guide_names.pptx");
			if (!dir.empty())
				content_ = read_part(dir, L"content.xml");
		}

		static std::wstring attribute(const std::wstring& key)
		{
			const size_t pos = content_.find(key);
			if (pos == std::wstring::npos)
				return L"<missing>";
			const size_t begin = pos + key.size();
			return content_.substr(begin, content_.find(L'"', begin) - begin);
		}

		// draw:formula of the draw:equation with this draw:name, or "<missing>".
		static std::wstring formula(const std::wstring& name)
		{
			return attribute(L"<draw:equation draw:name=\"" + name + L"\" draw:formula=\"");
		}

		static std::wstring content_;
	};

	std::wstring PptxToOdpGuideNames::content_;
}

TEST_F(PptxToOdpGuideNames, ContentIsWellFormed)
{
	ASSERT_FALSE(content_.empty()) << "PPTX -> ODP conversion failed or content.xml is missing";
	EXPECT_TRUE(is_well_formed(content_));
	EXPECT_EQ(formula(L"f1"), L"100");
}

TEST_F(PptxToOdpGuideNames, BuiltInGuidesBecomeFormulas)
{
	EXPECT_EQ(formula(L"f3"), L"(logwidth/2)+(logheight/2)-min(logwidth,logheight)");
	EXPECT_EQ(formula(L"f5"), L"16200000+(min(logwidth,logheight)/2)-max(logwidth,logheight)");
}

// "af2" and "gd4.1" get equation names of letters and digits; references follow them.
TEST_F(PptxToOdpGuideNames, OtherGuideNamesAreReferenced)
{
	EXPECT_EQ(content_.find(L"draw:name=\"af2\""), std::wstring::npos);
	EXPECT_EQ(content_.find(L"draw:name=\"f4.1\""), std::wstring::npos);
	EXPECT_EQ(formula(L"f100000"), L"(logwidth/2)*1/2");
	EXPECT_EQ(formula(L"f100001"), L"?f100000+0-5400000");
	EXPECT_EQ(formula(L"f4"), L"?f100001*logwidth/logheight");
}

TEST_F(PptxToOdpGuideNames, ForwardReference)
{
	EXPECT_EQ(formula(L"f6"), L"?f8+0-0");
	EXPECT_EQ(formula(L"f8"), L"25");
}

// The arc start angle needs a helper equation; it gets a name of its own and only the
// arc refers to it.
TEST_F(PptxToOdpGuideNames, ReusedGuideNameGetsItsOwnEquation)
{
	EXPECT_EQ(formula(L"f100002"), L"1*5400000/60000");
}

// The path and the text area take no formulas: built-in guides other than l, t, r, b,
// w and h get an equation of their own.
TEST_F(PptxToOdpGuideNames, PathAndTextAreaReferences)
{
	EXPECT_EQ(attribute(L"draw:enhanced-path=\""),
		L"M 0 0 G ?f100003 ?f100004 ?f100002 90 L ?f100005 ?f100006 ?f100000 ?f100001 logwidth logheight Z N ");
	EXPECT_EQ(formula(L"f100003"), L"logwidth/2");
	EXPECT_EQ(formula(L"f100004"), L"logheight/2");
	EXPECT_EQ(formula(L"f100005"), L"logwidth/2");
	EXPECT_EQ(formula(L"f100006"), L"logheight/2");
	EXPECT_EQ(attribute(L"draw:text-areas=\""), L"?f100000 0 logwidth ?f100006");
}

// Guides may refer to adjust values by name ("hf", "vf" in the preset stars, "adj1", "adj"):
// they are draw:modifiers, referenced as "$" + position. Operands may be separated by more than one
// space, and a guide name may start with a digit ("2a1").
namespace
{
	class PptxToOdpAdjustNames : public ::testing::Test
	{
	protected:
		static void SetUpTestSuite()
		{
			const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/custom_geometry_adjust_names.pptx");
			if (!dir.empty())
				content_ = read_part(dir, L"content.xml");
		}

		static std::wstring attribute(const std::wstring& key)
		{
			const size_t pos = content_.find(key);
			if (pos == std::wstring::npos)
				return L"<missing>";
			const size_t begin = pos + key.size();
			return content_.substr(begin, content_.find(L'"', begin) - begin);
		}

		static std::wstring formula(const std::wstring& name)
		{
			return attribute(L"<draw:equation draw:name=\"" + name + L"\" draw:formula=\"");
		}

		static std::wstring content_;
	};

	std::wstring PptxToOdpAdjustNames::content_;
}

TEST_F(PptxToOdpAdjustNames, NamedAdjustValuesAreModifiers)
{
	ASSERT_FALSE(content_.empty()) << "PPTX -> ODP conversion failed or content.xml is missing";
	EXPECT_TRUE(is_well_formed(content_));
	EXPECT_EQ(attribute(L"draw:modifiers=\""), L"105146 110557 50000 25000 ");
	EXPECT_EQ(formula(L"f100000"), L"(logwidth/2)*$0/100000");
	EXPECT_EQ(formula(L"f100001"), L"(logheight/2)*$1/100000");
	EXPECT_EQ(attribute(L"draw:enhanced-path=\""), L"M 0 0 L ?f100000 ?f100001 $0 logheight Z N ");
}

TEST_F(PptxToOdpAdjustNames, GuideNameStartingWithDigit)
{
	EXPECT_EQ(formula(L"f100002"), L"1000");
	EXPECT_EQ(formula(L"f100003"), L"?f100002*2/1");
	EXPECT_EQ(formula(L"f100004"), L"100000+0-?f100003");
}

// Only "adj" and "adj" + digits are adjust values; a guide named "adjm" is a guide.
TEST_F(PptxToOdpAdjustNames, GuideNameStartingWithAdj)
{
	EXPECT_EQ(formula(L"f100005"), L"max(?f100002,?f100003)");
	EXPECT_EQ(formula(L"f100006"), L"(logheight/3)*?f100005/100000");
	EXPECT_EQ(content_.find(L"$m"), std::wstring::npos);
}

// "adj1" and "adj" are the third and fourth adjust values here: their position counts, not the
// digits in the name.
TEST_F(PptxToOdpAdjustNames, AdjustValueNamesUseTheirPosition)
{
	EXPECT_EQ(formula(L"f100007"), L"$2*$3/1");
}

// A divisor guide gets two helper equations (its absolute value, then the divisor or 1). They
// have names of their own, so the guide "gd12", defined before them, keeps its equation "f12".
TEST_F(PptxToOdpAdjustNames, HelperEquationsKeepGuideNames)
{
	EXPECT_EQ(formula(L"f7"), L"7");
	EXPECT_EQ(formula(L"f12"), L"12");
	EXPECT_EQ(formula(L"f100008"), L"abs(?f7)");
	EXPECT_EQ(formula(L"f100009"), L"if(?f100008,?f7,1)");
	EXPECT_EQ(formula(L"f100010"), L"1*2/?f100009");
	EXPECT_EQ(formula(L"f100011"), L"?f12+0-0");
}
