// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

#include "gtest/gtest.h"

#include <algorithm>
#include <cmath>

// Windows' minwindef.h defines near and far as empty macros
#define near
#define far

#include "../MathUtils.h"

TEST(MathUtils, PerspectivexBuildsWithNearFarMacros)
{
	ASC::matrix4<float> m;
	ASC::perspectivex(m, 1.0f, 1.0f, 1.0f, 3.0f);
	EXPECT_FLOAT_EQ(-2.0f, m._array[10]);
	EXPECT_FLOAT_EQ(-3.0f, m._array[14]);
}
