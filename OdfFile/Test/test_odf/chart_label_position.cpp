// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODF chart:label-position -> DrawingML c:dLblPos. DrawingML accepts only some
// positions per chart type, and an editor draws no label at a position the
// chart type does not accept. The fixture holds seven charts whose series show
// value labels: horizontal bars "right", a line "top", a pie "outside",
// stacked columns "top", clustered columns "inside", a scatter chart "outside"
// and an area chart "top".

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
// The chart part of the converted fixture that contains both markers.
std::wstring chart(const std::wstring& marker1, const std::wstring& marker2)
{
	const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/chart_label_position.ods");
	if (dir.empty())
		return L"";
	for (int i = 1; i <= 7; ++i)
	{
		const std::wstring xml = read_part(dir, L"xl/charts/chart" + std::to_wstring(i) + L".xml");
		if (xml.find(marker1) != std::wstring::npos && xml.find(marker2) != std::wstring::npos)
			return xml;
	}
	return L"";
}
} // namespace

TEST(OdfToOoxmlChartLabelPosition, HorizontalBarRightIsOutsideEnd)
{
	const std::wstring xml = chart(L"<c:barDir val=\"bar\"/>", L"<c:grouping val=\"clustered\"/>");
	ASSERT_FALSE(xml.empty()) << "conversion failed or the horizontal bar chart is missing";
	EXPECT_NE(xml.find(L"<c:dLblPos val=\"outEnd\"/>"), std::wstring::npos);
	EXPECT_EQ(xml.find(L"<c:dLblPos val=\"r\"/>"), std::wstring::npos);
}

TEST(OdfToOoxmlChartLabelPosition, LineTopIsTop)
{
	const std::wstring xml = chart(L"<c:lineChart>", L"<c:dLbls>");
	ASSERT_FALSE(xml.empty()) << "conversion failed or the line chart is missing";
	EXPECT_NE(xml.find(L"<c:dLblPos val=\"t\"/>"), std::wstring::npos);
	EXPECT_EQ(xml.find(L"<c:dLblPos val=\"outEnd\"/>"), std::wstring::npos);
}

TEST(OdfToOoxmlChartLabelPosition, PieOutsideIsOutsideEnd)
{
	const std::wstring xml = chart(L"<c:pieChart>", L"<c:dLbls>");
	ASSERT_FALSE(xml.empty()) << "conversion failed or the pie chart is missing";
	EXPECT_NE(xml.find(L"<c:dLblPos val=\"outEnd\"/>"), std::wstring::npos);
	EXPECT_EQ(xml.find(L"<c:dLblPos val=\"ctr\"/>"), std::wstring::npos);
}

TEST(OdfToOoxmlChartLabelPosition, StackedColumnTopFallsBackToCenter)
{
	const std::wstring xml = chart(L"<c:barDir val=\"col\"/>", L"<c:grouping val=\"stacked\"/>");
	ASSERT_FALSE(xml.empty()) << "conversion failed or the stacked column chart is missing";
	EXPECT_NE(xml.find(L"<c:dLblPos val=\"ctr\"/>"), std::wstring::npos);
	EXPECT_EQ(xml.find(L"<c:dLblPos val=\"outEnd\"/>"), std::wstring::npos);
}

TEST(OdfToOoxmlChartLabelPosition, ColumnInsideIsInsideEnd)
{
	const std::wstring xml = chart(L"<c:barDir val=\"col\"/>", L"<c:grouping val=\"clustered\"/>");
	ASSERT_FALSE(xml.empty()) << "conversion failed or the clustered column chart is missing";
	EXPECT_NE(xml.find(L"<c:dLblPos val=\"inEnd\"/>"), std::wstring::npos);
	EXPECT_EQ(xml.find(L"<c:dLblPos val=\"ctr\"/>"), std::wstring::npos);
}

TEST(OdfToOoxmlChartLabelPosition, ScatterOutsideFallsBackToRight)
{
	const std::wstring xml = chart(L"<c:scatterChart>", L"<c:dLbls>");
	ASSERT_FALSE(xml.empty()) << "conversion failed or the scatter chart is missing";
	EXPECT_NE(xml.find(L"<c:dLblPos val=\"r\"/>"), std::wstring::npos);
	EXPECT_EQ(xml.find(L"<c:dLblPos val=\"ctr\"/>"), std::wstring::npos);
	EXPECT_EQ(xml.find(L"<c:dLblPos val=\"outEnd\"/>"), std::wstring::npos);
}

TEST(OdfToOoxmlChartLabelPosition, AreaWritesNoPosition)
{
	const std::wstring xml = chart(L"<c:areaChart>", L"<c:dLbls>");
	ASSERT_FALSE(xml.empty()) << "conversion failed or the area chart is missing";
	EXPECT_EQ(xml.find(L"<c:dLblPos"), std::wstring::npos);
}
