// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODF data point label settings -> DrawingML c:dLbl. A data point style can show
// or hide the label of its point (chart:data-label-number, chart:data-label-text)
// independently of its series. The fixture holds three bar charts:
// "Sales" has no series labels, its second point shows its value (the point
// style also has text properties) and its third point shows value and
// percentage; "Costs" shows values and category names, its second point hides
// its label; "Share" shows value and percentage for the whole series.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
// The chart part of the converted fixture whose series name refers to the given cell.
std::wstring chart(const std::wstring& series_name_cell)
{
	const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/chart_point_labels.ods");
	if (dir.empty())
		return L"";
	for (int i = 1; i <= 3; ++i)
	{
		const std::wstring xml = read_part(dir, L"xl/charts/chart" + std::to_wstring(i) + L".xml");
		if (xml.find(L"<c:f>" + series_name_cell + L"</c:f>") != std::wstring::npos)
			return xml;
	}
	return L"";
}

// The c:dLbl of one data point, empty when there is none.
std::wstring point_label(const std::wstring& xml, int idx)
{
	const size_t begin = xml.find(L"<c:dLbl><c:idx val=\"" + std::to_wstring(idx) + L"\"/>");
	if (begin == std::wstring::npos)
		return L"";
	const size_t end = xml.find(L"</c:dLbl>", begin);
	return end == std::wstring::npos ? L"" : xml.substr(begin, end - begin);
}

// The flags of the first series' c:dLbls, without its point labels.
std::wstring series_labels(const std::wstring& xml)
{
	size_t begin = xml.find(L"<c:dLbls>");
	if (begin == std::wstring::npos)
		return L"";
	const size_t end = xml.find(L"</c:dLbls>", begin);
	if (end == std::wstring::npos)
		return L"";
	const size_t last_point = xml.rfind(L"</c:dLbl>", end);
	if (last_point != std::wstring::npos && last_point > begin)
		begin = last_point;
	return xml.substr(begin, end - begin);
}

bool shows(const std::wstring& label, const std::wstring& flag)
{
	return label.find(L"<c:" + flag + L" val=\"1\"/>") != std::wstring::npos;
}
} // namespace

TEST(OdfToOoxmlChartPointLabels, PointShowsItsValueOnASeriesWithoutLabels)
{
	const std::wstring xml = chart(L"Sheet1!$B$1");
	ASSERT_FALSE(xml.empty()) << "conversion failed or the Sales chart is missing";
	const std::wstring label = point_label(xml, 1);
	ASSERT_FALSE(label.empty()) << "the second point has no c:dLbl";
	EXPECT_TRUE(shows(label, L"showVal"));
	EXPECT_FALSE(shows(label, L"showPercent"));
	EXPECT_FALSE(shows(series_labels(xml), L"showVal")) << "the other points must stay without labels";
}

TEST(OdfToOoxmlChartPointLabels, PointLabelKeepsItsTextProperties)
{
	const std::wstring xml = chart(L"Sheet1!$B$1");
	ASSERT_FALSE(xml.empty()) << "conversion failed or the Sales chart is missing";
	const std::wstring label = point_label(xml, 1);
	ASSERT_FALSE(label.empty()) << "the second point has no c:dLbl";
	EXPECT_NE(label.find(L"<c:txPr>"), std::wstring::npos) << "the point label lost its text properties";
	EXPECT_NE(label.find(L"sz=\"1000\""), std::wstring::npos) << "the 10pt font size of the point style is missing";
}

TEST(OdfToOoxmlChartPointLabels, PointShowsValueAndPercentage)
{
	const std::wstring xml = chart(L"Sheet1!$B$1");
	ASSERT_FALSE(xml.empty()) << "conversion failed or the Sales chart is missing";
	const std::wstring label = point_label(xml, 2);
	ASSERT_FALSE(label.empty()) << "the third point has no c:dLbl";
	EXPECT_TRUE(shows(label, L"showVal"));
	EXPECT_TRUE(shows(label, L"showPercent"));
}

TEST(OdfToOoxmlChartPointLabels, PointHidesTheSeriesLabel)
{
	const std::wstring xml = chart(L"Sheet1!$C$1");
	ASSERT_FALSE(xml.empty()) << "conversion failed or the Costs chart is missing";
	const std::wstring series = series_labels(xml);
	EXPECT_TRUE(shows(series, L"showVal"));
	EXPECT_TRUE(shows(series, L"showCatName"));
	const std::wstring label = point_label(xml, 1);
	ASSERT_FALSE(label.empty()) << "the second point has no c:dLbl";
	EXPECT_FALSE(shows(label, L"showVal"));
	EXPECT_FALSE(shows(label, L"showCatName"));
}

TEST(OdfToOoxmlChartPointLabels, SeriesShowsValueAndPercentage)
{
	const std::wstring xml = chart(L"Sheet1!$D$1");
	ASSERT_FALSE(xml.empty()) << "conversion failed or the Share chart is missing";
	const std::wstring series = series_labels(xml);
	EXPECT_TRUE(shows(series, L"showVal"));
	EXPECT_TRUE(shows(series, L"showPercent"));
}
