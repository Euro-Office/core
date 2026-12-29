// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DrawingML guide formulas (a:gd) of a custom geometry become draw:equation
// formulas. Every guide operator must be written in the ODF formula syntax;
// operator text such as "max a b" is not a valid draw:formula.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	class PptxToOdpGuideFormulas : public ::testing::Test
	{
	protected:
		static void SetUpTestSuite()
		{
			const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/custom_geometry_guide_operators.pptx");
			if (!dir.empty())
				content_ = read_part(dir, L"content.xml");
		}

		// draw:formula of the draw:equation with this draw:name, or "<missing>".
		static std::wstring formula(const std::wstring& name)
		{
			const std::wstring key = L"<draw:equation draw:name=\"" + name + L"\" draw:formula=\"";
			const size_t pos = content_.find(key);
			if (pos == std::wstring::npos)
				return L"<missing>";
			const size_t begin = pos + key.size();
			return content_.substr(begin, content_.find(L'"', begin) - begin);
		}

		static std::wstring content_;
	};

	std::wstring PptxToOdpGuideFormulas::content_;
}

TEST_F(PptxToOdpGuideFormulas, ContentIsWellFormed)
{
	ASSERT_FALSE(content_.empty()) << "PPTX -> ODP conversion failed or content.xml is missing";
	EXPECT_TRUE(is_well_formed(content_));
	EXPECT_EQ(formula(L"f1"), L"100");
}

// "+/ a b c" is (a + b) / c; the division was dropped.
TEST_F(PptxToOdpGuideFormulas, AddDivideKeepsTheDivisor)
{
	EXPECT_EQ(formula(L"f4"), L"(?f1+?f2)/2");
}

TEST_F(PptxToOdpGuideFormulas, MaxAndMinAreFunctions)
{
	EXPECT_EQ(formula(L"f5"), L"max(?f1,?f2)");
	EXPECT_EQ(formula(L"f6"), L"min(?f1,?f2)");
}

// "mod x y z" is the length of the vector (x, y, z).
TEST_F(PptxToOdpGuideFormulas, ModIsVectorLength)
{
	EXPECT_EQ(formula(L"f7"), L"sqrt(?f1*?f1+?f2*?f2+?f3*?f3)");
}

// "pin x y z" clamps y to the range x..z.
TEST_F(PptxToOdpGuideFormulas, PinIsNestedIf)
{
	EXPECT_EQ(formula(L"f8"), L"if(?f3-?f1,?f3,if(?f1-?f2,?f2,?f1))");
}

TEST_F(PptxToOdpGuideFormulas, Cat2AndSat2UseAtan2)
{
	EXPECT_EQ(formula(L"f9"), L"?f1*cos(atan2(?f3,?f2))");
	EXPECT_EQ(formula(L"f10"), L"?f1*sin(atan2(?f3,?f2))");
}

// The angle of "tan x a" is in 60000ths of a degree, as for cos and sin.
TEST_F(PptxToOdpGuideFormulas, TanConvertsTheAngle)
{
	EXPECT_EQ(formula(L"f11"), L"?f1*tan(pi*(2700000)/10800000)");
}

// An arc angle given as a guide whose name starts with a digit ("3cd4" = 270 degrees) is a
// guide, not the number 3: it gets a helper equation. A negative number stays a number.
TEST_F(PptxToOdpGuideFormulas, ArcAngleGuideStartingWithDigit)
{
	EXPECT_EQ(formula(L"f100000"), L"1*16200000/60000");
	EXPECT_NE(content_.find(L"M 0 0 G ?f1 ?f2 ?f100000 -90 L "), std::wstring::npos);
}
