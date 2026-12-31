/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include "gtest/gtest.h"
#include "../Metafile/Common/MetaFileUtils.h"

TEST(WmfFontTest, PreservesRegularAndBoldWeightsWithAutomaticWidth)
{
	// META_CREATEFONTINDIRECT parameters for two Arial fonts with lfWidth = 0.
	for (int weight : {400, 700})
	{
		BYTE data[] = {
			0xd8, 0xff, 0, 0, 0, 0, 0, 0,
			static_cast<BYTE>(weight & 0xff), static_cast<BYTE>(weight >> 8),
			0, 0, 0, 0, 0, 0, 0, 0, 'A', 'r', 'i', 'a', 'l', 0
		};
		MetaFile::CDataStream stream;
		stream.SetStream(data, sizeof(data));
		MetaFile::CWmfFont font;
		stream >> &font;
		EXPECT_EQ(weight, font.GetWeight());
	}
}

TEST(WmfFontTest, ExplicitWidthDoesNotChangeWeight)
{
	MetaFile::CWmfFont font;
	font.shWidth = 12;
	font.shWeight = 600;
	EXPECT_EQ(600, font.GetWeight());
}
