/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */
// A colour built without a value (<v:fill> and <v:shadow> without a colour2 attribute, for example) has no name and is
// black. Its constructor worked the RGB channels out from the type before setting the type.

#include "../../OOXML/Common/SimpleTypes_Shared.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstring>
#include <new>

TEST(VmlColourDefault, HasNoTypeAndIsBlack)
{
	// Builds the colour in memory that holds other values first, so that a member the constructor leaves out shows up.
	// colortypeRGB is the value that makes the constructor leave the channels alone.
	typedef SimpleTypes::CColorType ColorType;
	alignas(ColorType) unsigned char bytes[sizeof(ColorType)];
	std::memset(bytes, 0xA5, sizeof(bytes));
	const SimpleTypes::EColorType leftover = SimpleTypes::colortypeRGB;
	std::memcpy(bytes + offsetof(ColorType, m_eValue), &leftover, sizeof(leftover));

	ColorType* color = new (bytes) ColorType();
	EXPECT_EQ(SimpleTypes::colortypeNone, color->GetValue());
	EXPECT_EQ(0, color->Get_R());
	EXPECT_EQ(0, color->Get_G());
	EXPECT_EQ(0, color->Get_B());
	color->~ColorType();
}
