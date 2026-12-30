/*
 * SPDX-FileCopyrightText: 2026 Euro-Office contributors
 * SPDX-License-Identifier: AGPL-3.0-only
 */

#include "../Common/SimpleTypes_Base.h"
#include "../XlsxFormat/Worksheets/WorksheetChildOther.h"
#include "../XlsbFormat/Biff12_records/Margins.h"

#include <gtest/gtest.h>

TEST(XlsxToXlsb, PageMarginsInInches)
{
	OOX::Spreadsheet::CPageMargins margins;
	margins.m_oLeft.Init();
	margins.m_oLeft->SetValue(0.7);
	margins.m_oRight.Init();
	margins.m_oRight->SetValue(0.8);
	margins.m_oTop.Init();
	margins.m_oTop->SetValue(0.75);
	margins.m_oBottom.Init();
	margins.m_oBottom->SetValue(0.65);
	margins.m_oHeader.Init();
	margins.m_oHeader->SetValue(0.3);
	margins.m_oFooter.Init();
	margins.m_oFooter->SetValue(0.25);

	const auto record = margins.toBin();
	const auto* result = static_cast<const XLSB::Margins*>(record.get());
	ASSERT_NE(result, nullptr);
	EXPECT_DOUBLE_EQ(result->xnumLeft.data.value, 0.7);
	EXPECT_DOUBLE_EQ(result->xnumRight.data.value, 0.8);
	EXPECT_DOUBLE_EQ(result->xnumTop.data.value, 0.75);
	EXPECT_DOUBLE_EQ(result->xnumBottom.data.value, 0.65);
	EXPECT_DOUBLE_EQ(result->xnumHeader.data.value, 0.3);
	EXPECT_DOUBLE_EQ(result->xnumFooter.data.value, 0.25);
}
