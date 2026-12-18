// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODF chart -> DrawingML series: only data points that have a style of their own
// become c:dPt, and only points that set their own label flags get a c:dLbl.
// A run of points without a style (<chart:data-point chart:repeated="n"/>) looks
// like the rest of the series, so writing one empty c:dPt and c:dLbl per point
// only makes the chart part larger: a long data series turns into hundreds of
// thousands of empty elements. The same holds for the c:dLbl of a point that only
// has its own colour: it repeats the series flags.

#include "gtest/gtest.h"

#include "OdfFile/Reader/Converter/oox_chart_series.h"
#include "OdfFile/Reader/Converter/oox_plot_area.h"
#include "OdfFile/DataTypes/chartclass.h"

#include <sstream>
#include <string>
#include <vector>

namespace
{
size_t count_of(const std::wstring& text, const std::wstring& what)
{
	size_t nCount = 0;
	for (size_t pos = text.find(what); pos != std::wstring::npos; pos = text.find(what, pos + what.size()))
		++nCount;
	return nCount;
}

// A series of n values with one styled run over all of them.
void add_styled_series(cpdoccore::oox::oox_chart& chart, int id, size_t n)
{
	using cpdoccore::odf_reader::chart::series;

	chart.add_series(id);
	std::vector<std::wstring> values(n, L"1");
	chart.series_.back()->setValues(1, values);
	chart.series_.back()->content_.points_.push_back(series::point((unsigned int)n));
	chart.series_.back()->content_.points_.back().bEnabled = true;
}

// c:dPt count of each c:ser in the order they are written.
std::vector<size_t> styled_points_per_series(const std::wstring& xml)
{
	std::vector<size_t> counts;
	for (size_t begin = xml.find(L"<c:ser>"); begin != std::wstring::npos; begin = xml.find(L"<c:ser>", begin + 1))
	{
		const size_t end = xml.find(L"</c:ser>", begin);
		counts.push_back(count_of(xml.substr(begin, end == std::wstring::npos ? std::wstring::npos : end - begin), L"<c:dPt>"));
	}
	return counts;
}
} // namespace

TEST(OdfToOoxmlChart, OnlyStyledDataPointsAreWritten)
{
	using cpdoccore::odf_reader::chart::series;

	// Three points without a style, one with a style, two without.
	cpdoccore::oox::oox_bar_series oSeries;
	oSeries.content_.points_.push_back(series::point(3));
	oSeries.content_.points_.push_back(series::point(1));
	oSeries.content_.points_.back().bEnabled = true;
	oSeries.content_.points_.push_back(series::point(2));

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	EXPECT_EQ(1u, count_of(xml, L"<c:dPt>")) << xml;
	EXPECT_NE(xml.find(L"<c:dPt><c:idx val=\"3\"/>"), std::wstring::npos) << xml;
	// The styled point sets no label flags, so it gets no c:dLbl. The series keeps its own
	// c:dLbls, which shows no labels, as before.
	EXPECT_EQ(0u, count_of(xml, L"<c:dLbl>")) << xml;
	EXPECT_EQ(1u, count_of(xml, L"<c:dLbls>")) << xml;
}

// chart:repeated on a styled point may count past the end of the series; only
// points up to the series' last value become c:dPt.
TEST(OdfToOoxmlChart, StyledRunStopsAtTheLastCachedValue)
{
	using cpdoccore::odf_reader::chart::series;

	// One point without a style, then a styled run of 10 points; the series has three values.
	cpdoccore::oox::oox_bar_series oSeries;
	std::vector<std::wstring> values = {L"1", L"2", L"3"};
	oSeries.setValues(1, values);
	oSeries.content_.points_.push_back(series::point(1));
	oSeries.content_.points_.push_back(series::point(10));
	oSeries.content_.points_.back().bEnabled = true;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	EXPECT_EQ(2u, count_of(xml, L"<c:dPt>")) << xml;
	EXPECT_NE(xml.find(L"<c:dPt><c:idx val=\"1\"/>"), std::wstring::npos) << xml;
	EXPECT_NE(xml.find(L"<c:dPt><c:idx val=\"2\"/>"), std::wstring::npos) << xml;
	EXPECT_EQ(xml.find(L"<c:dPt><c:idx val=\"3\"/>"), std::wstring::npos) << xml;
}

// A run without a style longer than 2^31 points used to overflow the point index:
// the styled point after it got a negative index. It lies past the series and is not written.
TEST(OdfToOoxmlChart, PointAfterAHugeUnstyledRunIsNotWritten)
{
	using cpdoccore::odf_reader::chart::series;

	cpdoccore::oox::oox_bar_series oSeries;
	std::vector<std::wstring> values = {L"1", L"2", L"3"};
	oSeries.setValues(1, values);
	oSeries.content_.points_.push_back(series::point(4000000000u));
	oSeries.content_.points_.push_back(series::point(1));
	oSeries.content_.points_.back().bEnabled = true;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	EXPECT_EQ(0u, count_of(xml, L"<c:dPt>")) << xml;
}

// Without a value cache the series' cell range gives its length.
TEST(OdfToOoxmlChart, StyledRunStopsAtTheEndOfTheRange)
{
	using cpdoccore::odf_reader::chart::series;

	cpdoccore::oox::oox_bar_series oSeries;
	oSeries.setFormula(1, L"Sheet1.$B$2:Sheet1.$B$5", L"General", true);
	oSeries.content_.points_.push_back(series::point(10));
	oSeries.content_.points_.back().bEnabled = true;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	EXPECT_NE(xml.find(L"<c:f>Sheet1!$B$2:$B$5</c:f>"), std::wstring::npos) << xml;
	EXPECT_EQ(4u, count_of(xml, L"<c:dPt>")) << xml;
	EXPECT_EQ(xml.find(L"<c:dPt><c:idx val=\"4\"/>"), std::wstring::npos) << xml;
}

// A range of several areas is as long as all its areas together.
TEST(OdfToOoxmlChart, StyledRunStopsAtTheEndOfAllAreas)
{
	using cpdoccore::odf_reader::chart::series;

	cpdoccore::oox::oox_bar_series oSeries;
	oSeries.setFormula(1, L"Sheet1.$B$2:Sheet1.$B$3 Sheet1.$D$2:Sheet1.$D$5", L"General", true);
	oSeries.content_.points_.push_back(series::point(10));
	oSeries.content_.points_.back().bEnabled = true;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	EXPECT_NE(xml.find(L"<c:f>Sheet1!$B$2:$B$3,Sheet1!$D$2:$D$5</c:f>"), std::wstring::npos) << xml;
	EXPECT_EQ(6u, count_of(xml, L"<c:dPt>")) << xml;
	EXPECT_EQ(xml.find(L"<c:dPt><c:idx val=\"6\"/>"), std::wstring::npos) << xml;
}

// A comma inside a quoted sheet name does not split the range.
TEST(OdfToOoxmlChart, CommaInAQuotedSheetNameIsNotAnArea)
{
	using cpdoccore::odf_reader::chart::series;

	cpdoccore::oox::oox_bar_series oSeries;
	oSeries.setFormula(1, L"'a,b'.$B$2:'a,b'.$B$7", L"General", true);
	oSeries.content_.points_.push_back(series::point(10));
	oSeries.content_.points_.back().bEnabled = true;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	EXPECT_NE(xml.find(L"a,b"), std::wstring::npos) << xml;
	EXPECT_NE(xml.find(L"!$B$2:$B$7</c:f>"), std::wstring::npos) << xml;
	EXPECT_EQ(6u, count_of(xml, L"<c:dPt>")) << xml;
	EXPECT_EQ(xml.find(L"<c:dPt><c:idx val=\"6\"/>"), std::wstring::npos) << xml;
}

// A quote that is never closed hides the area separators: the range is not counted
// (sheet maximum), so no styled point inside the series is dropped.
TEST(OdfToOoxmlChart, UnclosedQuoteKeepsTheStyledPoints)
{
	using cpdoccore::odf_reader::chart::series;

	cpdoccore::oox::oox_bar_series oSeries;
	oSeries.setFormula(1, L"x'y.$A$1:.$A$5 Sheet1.$B$1:Sheet1.$B$5", L"General", true);
	oSeries.content_.points_.push_back(series::point(10));
	oSeries.content_.points_.back().bEnabled = true;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	EXPECT_NE(xml.find(L"!$B$1:$B$5</c:f>"), std::wstring::npos) << xml;
	EXPECT_EQ(10u, count_of(xml, L"<c:dPt>")) << xml;
}

// Categories longer than the values keep the styled points up to the last category.
TEST(OdfToOoxmlChart, StyledRunStopsAtTheLastCategory)
{
	using cpdoccore::odf_reader::chart::series;

	cpdoccore::oox::oox_bar_series oSeries;
	std::vector<std::wstring> values = {L"1", L"2", L"3"};
	oSeries.setValues(1, values);
	oSeries.setFormula(0, L"Sheet1.$A$2:Sheet1.$A$7", L"", false);
	oSeries.content_.points_.push_back(series::point(10));
	oSeries.content_.points_.back().bEnabled = true;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	EXPECT_EQ(6u, count_of(xml, L"<c:dPt>")) << xml;
	EXPECT_EQ(xml.find(L"<c:dPt><c:idx val=\"6\"/>"), std::wstring::npos) << xml;
}

// The value cache can be shorter than the series (data below row 2 fills only part of it), so the
// referenced range still counts: a cache of 3 on a range of 6 rows keeps the styled points up to the 6th.
TEST(OdfToOoxmlChart, StyledRunUsesTheRangeWhenTheCacheIsShorter)
{
	using cpdoccore::odf_reader::chart::series;

	cpdoccore::oox::oox_bar_series oSeries;
	oSeries.setFormula(1, L"Sheet1.$B$5:Sheet1.$B$10", L"General", true);
	std::vector<std::wstring> values = {L"1", L"2", L"3"};
	oSeries.setValues(1, values);
	oSeries.content_.points_.push_back(series::point(10));
	oSeries.content_.points_.back().bEnabled = true;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	EXPECT_NE(xml.find(L"<c:f>Sheet1!$B$5:$B$10</c:f>"), std::wstring::npos) << xml.substr(0, 2000);
	EXPECT_EQ(6u, count_of(xml, L"<c:dPt>"));
	EXPECT_NE(xml.find(L"<c:dPt><c:idx val=\"5\"/>"), std::wstring::npos);
	EXPECT_EQ(xml.find(L"<c:dPt><c:idx val=\"6\"/>"), std::wstring::npos);
}

// A series written on its own (no chart around it) writes at most the chart budget of styled points.
TEST(OdfToOoxmlChart, SeriesWritesAtMostTheChartBudget)
{
	using cpdoccore::odf_reader::chart::series;

	const size_t n = cpdoccore::oox::c_nMaxChartStyledPoints + 8000;
	cpdoccore::oox::oox_bar_series oSeries;
	std::vector<std::wstring> values(n, L"1");
	oSeries.setValues(1, values);
	oSeries.content_.points_.push_back(series::point((unsigned int)n));
	oSeries.content_.points_.back().bEnabled = true;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	EXPECT_EQ(cpdoccore::oox::c_nMaxChartStyledPoints, count_of(xml, L"<c:dPt>"));
	EXPECT_NE(xml.find(L"<c:dPt><c:idx val=\"" + std::to_wstring(cpdoccore::oox::c_nMaxChartStyledPoints - 1) + L"\"/>"), std::wstring::npos);
	EXPECT_EQ(xml.find(L"<c:dPt><c:idx val=\"" + std::to_wstring(cpdoccore::oox::c_nMaxChartStyledPoints) + L"\"/>"), std::wstring::npos);
}

// The budget holds for the whole chart: series that are each below it, in one or in several chart
// groups of the plot area, share it in the order they are written.
TEST(OdfToOoxmlChart, AllSeriesOfAChartShareOneBudget)
{
	const size_t n = 20000;
	ASSERT_LT(n, cpdoccore::oox::c_nMaxChartStyledPoints);
	ASSERT_GT(2 * n, cpdoccore::oox::c_nMaxChartStyledPoints);

	cpdoccore::oox::oox_plot_area oPlotArea;
	oPlotArea.add_chart(cpdoccore::odf_types::chart_class::bar);
	add_styled_series(*oPlotArea.charts_.back(), 0, n);
	add_styled_series(*oPlotArea.charts_.back(), 1, n);
	oPlotArea.add_chart(cpdoccore::odf_types::chart_class::line);
	add_styled_series(*oPlotArea.charts_.back(), 2, n);

	std::wstringstream oStream;
	oPlotArea.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	const std::vector<size_t> counts = styled_points_per_series(xml);
	ASSERT_EQ(3u, counts.size());
	EXPECT_EQ(n, counts[0]);
	EXPECT_EQ(cpdoccore::oox::c_nMaxChartStyledPoints - n, counts[1]);
	EXPECT_EQ(0u, counts[2]);
	EXPECT_EQ(cpdoccore::oox::c_nMaxChartStyledPoints, count_of(xml, L"<c:dPt>"));
}
