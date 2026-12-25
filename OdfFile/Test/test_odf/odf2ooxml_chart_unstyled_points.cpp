// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODF chart -> DrawingML series: only data points that have a style of their own
// become c:dPt, and only points that set their own label flags get a c:dLbl.
// A run of points without a style (<chart:data-point chart:repeated="n"/>) looks
// like the rest of the series, so writing one empty c:dPt and c:dLbl per point
// only makes the chart part larger: a long data series turns into hundreds of
// thousands of empty elements. The same holds for the c:dLbl of a point that only
// has its own colour: it repeats the series flags. A point with text properties on
// a series that shows labels gets a c:dLbl, so its label keeps its font; empty
// text properties do not count. A point label writes the series position, which
// Excel does not take from the series labels, and a number format: the one of the
// series labels when it shows the same kind (value or percentage), else the one of
// what it shows itself.

#include "gtest/gtest.h"

#include "OdfFile/Reader/Converter/oox_chart_series.h"
#include "OdfFile/Reader/Converter/oox_plot_area.h"
#include "OdfFile/Reader/Converter/oox_chart_shape.h"
#include "OdfFile/Reader/Format/style_chart_properties.h"
#include "OdfFile/Reader/Format/style_graphic_properties.h"
#include "OdfFile/Reader/Format/style_text_properties.h"
#include "OdfFile/DataTypes/chartclass.h"

#include <sstream>
#include <string>
#include <vector>

#include <boost/make_shared.hpp>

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

// A series of n values with one styled run over all of them; each point has a gradient fill of three stops, text
// properties and, when bLabel is set, a value label of its own.
void set_labelled_run(cpdoccore::oox::oox_chart_series& oSeries, size_t n, bool bLabel)
{
	using cpdoccore::odf_reader::chart::series;

	std::vector<std::wstring> values(n, L"1");
	oSeries.setValues(1, values);
	oSeries.content_.points_.push_back(series::point((unsigned int)n));
	series::point& point = oSeries.content_.points_.back();
	point.bEnabled = true;
	point.properties_ = boost::make_shared<cpdoccore::odf_reader::chart_format_properties>();
	if (bLabel)
		point.properties_->push_back(cpdoccore::odf_reader::_property(L"data-label-number", 1));
	point.text_properties_ = boost::make_shared<cpdoccore::odf_reader::text_format_properties>();
	point.text_properties_->fo_font_family_ = std::wstring(L"Liberation Sans");
	point.graphic_properties_ = boost::make_shared<cpdoccore::odf_reader::graphic_format_properties>();
	point.fill_.type = 3;
	point.fill_.gradient = cpdoccore::oox::oox_gradient_fill::create();
	for (const wchar_t* color : {L"FF0000", L"00FF00", L"0000FF"})
		point.fill_.gradient->colors.push_back({0.0, color, boost::none});
}

// The first element <name>...</name> of xml, or an empty string.
std::wstring first_element(const std::wstring& xml, const std::wstring& name)
{
	const size_t begin = xml.find(L"<" + name + L">");
	const size_t end = xml.find(L"</" + name + L">", begin);
	if (begin == std::wstring::npos || end == std::wstring::npos) return L"";
	return xml.substr(begin, end + name.size() + 3 - begin);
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

// What a styled point writes (its c:dPt with fill and marker, and the c:txPr of its label) counts against the
// chart's text budget, so a long font name or many gradient stops cannot make the chart part grow with every point.
// The styled points stop when the budget cannot pay for the next point, and the chart writes no more styled points
// after that. The cost of a point is taken from the output of a series with the full budget.
TEST(OdfToOoxmlChart, StyledPointTextCountsAgainstTheChartBudget)
{
	cpdoccore::oox::oox_bar_series oFull;
	set_labelled_run(oFull, 100, true);
	std::wstringstream oFullStream;
	oFull.oox_serialize(oFullStream);
	const std::wstring full = oFullStream.str();
	ASSERT_EQ(100u, count_of(full, L"<c:dPt>"));
	const std::wstring point = first_element(full, L"c:dPt");
	ASSERT_NE(point.find(L"<a:gs "), std::wstring::npos) << point;
	const size_t nPoint = point.size() + first_element(first_element(full, L"c:dLbl"), L"c:txPr").size();

	cpdoccore::oox::oox_bar_series oSeries;
	set_labelled_run(oSeries, 100, true);
	cpdoccore::oox::oox_styled_point_budget budget;
	budget.text = 10 * nPoint + nPoint / 2;
	oSeries.styledPointBudget_ = &budget;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	EXPECT_EQ(10u, count_of(xml, L"<c:dPt>"));
	EXPECT_EQ(10u, count_of(xml, L"<c:dLbl>"));
	EXPECT_NE(xml.find(L"<c:dLbl><c:idx val=\"9\"/><c:txPr>"), std::wstring::npos);
	EXPECT_EQ(xml.find(L"<c:dLbl><c:idx val=\"10\"/>"), std::wstring::npos);
	EXPECT_EQ(nPoint / 2, budget.text);
	EXPECT_EQ(0u, budget.points);
}

// A point that gets no label of its own pays only for its c:dPt: its text properties are not written.
TEST(OdfToOoxmlChart, PointTextWithoutALabelIsNotCharged)
{
	cpdoccore::oox::oox_bar_series oFull;
	set_labelled_run(oFull, 100, false);
	std::wstringstream oFullStream;
	oFull.oox_serialize(oFullStream);
	const size_t nPoint = first_element(oFullStream.str(), L"c:dPt").size();
	ASSERT_GT(nPoint, 0u);

	cpdoccore::oox::oox_bar_series oSeries;
	set_labelled_run(oSeries, 100, false);
	cpdoccore::oox::oox_styled_point_budget budget;
	budget.text = 100 * nPoint;
	oSeries.styledPointBudget_ = &budget;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	EXPECT_EQ(100u, count_of(xml, L"<c:dPt>"));
	EXPECT_EQ(0u, count_of(xml, L"<c:dLbl>"));
	EXPECT_EQ(0u, budget.text);
	EXPECT_EQ(cpdoccore::oox::c_nMaxChartStyledPoints - 100, budget.points);
}

// A point whose style has text properties but no label flags keeps its label font when the series shows labels:
// it gets a c:dLbl with its c:txPr and the series flags, and its c:txPr counts against the chart budget.
TEST(OdfToOoxmlChart, PointTextGetsALabelWhenTheSeriesShowsLabels)
{
	cpdoccore::oox::oox_bar_series oSeries;
	oSeries.content_.properties_ = boost::make_shared<cpdoccore::odf_reader::chart_format_properties>();
	oSeries.content_.properties_->push_back(cpdoccore::odf_reader::_property(L"data-label-number", 1));
	oSeries.parse_properties();
	set_labelled_run(oSeries, 3, false);
	cpdoccore::oox::oox_styled_point_budget budget;
	const size_t nText = budget.text;
	oSeries.styledPointBudget_ = &budget;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	EXPECT_EQ(3u, count_of(xml, L"<c:dPt>")) << xml;
	ASSERT_EQ(3u, count_of(xml, L"<c:dLbl>")) << xml;
	const std::wstring label = first_element(xml, L"c:dLbl");
	EXPECT_NE(label.find(L"<c:dLbl><c:idx val=\"0\"/><c:txPr>"), std::wstring::npos) << label;
	EXPECT_NE(label.find(L"Liberation Sans"), std::wstring::npos) << label;
	EXPECT_NE(label.find(L"<c:showVal val=\"1\"/>"), std::wstring::npos) << label;
	EXPECT_EQ(3 * (first_element(xml, L"c:dPt").size() + first_element(label, L"c:txPr").size()), nText - budget.text);
}

// A point that only has its own colour gets no label of its own, also when the series shows labels: its label would
// repeat the series flags. It pays only for its c:dPt.
TEST(OdfToOoxmlChart, ColourOnlyPointGetsNoLabelWhenTheSeriesShowsLabels)
{
	cpdoccore::oox::oox_bar_series oSeries;
	oSeries.content_.properties_ = boost::make_shared<cpdoccore::odf_reader::chart_format_properties>();
	oSeries.content_.properties_->push_back(cpdoccore::odf_reader::_property(L"data-label-number", 1));
	oSeries.parse_properties();
	set_labelled_run(oSeries, 3, false);
	oSeries.content_.points_.back().text_properties_.reset();
	cpdoccore::oox::oox_styled_point_budget budget;
	const size_t nText = budget.text;
	oSeries.styledPointBudget_ = &budget;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	EXPECT_EQ(3u, count_of(xml, L"<c:dPt>")) << xml;
	EXPECT_EQ(0u, count_of(xml, L"<c:dLbl>")) << xml;
	EXPECT_NE(xml.find(L"<c:showVal val=\"1\"/>"), std::wstring::npos) << xml;
	EXPECT_EQ(3 * first_element(xml, L"c:dPt").size(), nText - budget.text);
}

// An empty <style:text-properties/> sets nothing: the ODS export writes one for every data point, so on a series that
// shows labels it must not give every point a label of its own. The points pay only for their c:dPt.
TEST(OdfToOoxmlChart, EmptyPointTextGetsNoLabelWhenTheSeriesShowsLabels)
{
	cpdoccore::oox::oox_bar_series oSeries;
	oSeries.content_.properties_ = boost::make_shared<cpdoccore::odf_reader::chart_format_properties>();
	oSeries.content_.properties_->push_back(cpdoccore::odf_reader::_property(L"data-label-number", 1));
	oSeries.parse_properties();
	set_labelled_run(oSeries, 3, false);
	oSeries.content_.points_.back().text_properties_ = boost::make_shared<cpdoccore::odf_reader::text_format_properties>();
	cpdoccore::oox::oox_styled_point_budget budget;
	const size_t nText = budget.text;
	oSeries.styledPointBudget_ = &budget;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	EXPECT_EQ(3u, count_of(xml, L"<c:dPt>")) << xml;
	EXPECT_EQ(0u, count_of(xml, L"<c:dLbl>")) << xml;
	EXPECT_NE(xml.find(L"<c:showVal val=\"1\"/>"), std::wstring::npos) << xml;
	EXPECT_EQ(3 * first_element(xml, L"c:dPt").size(), nText - budget.text);
}

// A point that sets its own label flags still gets its label, but empty text properties write no c:txPr into it, so
// the label keeps the text properties of the series labels.
TEST(OdfToOoxmlChart, EmptyPointTextWritesNoTextPropertiesIntoAPointLabel)
{
	cpdoccore::oox::oox_bar_series oSeries;
	set_labelled_run(oSeries, 3, true);
	oSeries.content_.points_.back().text_properties_ = boost::make_shared<cpdoccore::odf_reader::text_format_properties>();

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	EXPECT_EQ(3u, count_of(xml, L"<c:dLbl>")) << xml;
	EXPECT_EQ(0u, count_of(xml, L"<c:txPr>")) << xml;
}

// Excel takes neither the number format nor the position of a point label from the series labels, so every point
// label repeats the series c:numFmt (before its c:txPr) and c:dLblPos (after it), as CT_DLbl orders them. Both count
// against the chart budget.
TEST(OdfToOoxmlChart, PointLabelRepeatsTheSeriesNumberFormatAndPosition)
{
	cpdoccore::oox::oox_bar_series oSeries;
	oSeries.labelPosGroup_ = cpdoccore::oox::oox_data_labels::labelPosBar;
	oSeries.content_.properties_ = boost::make_shared<cpdoccore::odf_reader::chart_format_properties>();
	oSeries.content_.properties_->push_back(cpdoccore::odf_reader::_property(L"data-label-number", 1));
	oSeries.content_.properties_->push_back(cpdoccore::odf_reader::_property(L"num_format", std::wstring(L"0.00")));
	oSeries.content_.properties_->push_back(cpdoccore::odf_reader::_property(L"label-position", 5));	// inside
	oSeries.parse_properties();
	set_labelled_run(oSeries, 3, false);
	cpdoccore::oox::oox_styled_point_budget budget;
	const size_t nText = budget.text;
	oSeries.styledPointBudget_ = &budget;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	ASSERT_EQ(3u, count_of(xml, L"<c:dLbl>")) << xml;
	EXPECT_EQ(4u, count_of(xml, L"<c:numFmt formatCode=\"0.00\"")) << xml;
	EXPECT_EQ(4u, count_of(xml, L"<c:dLblPos val=\"inEnd\"/>")) << xml;
	const std::wstring label = first_element(xml, L"c:dLbl");
	const size_t numFmt = label.find(L"<c:numFmt ");
	const size_t txPr = label.find(L"<c:txPr>");
	const size_t dLblPos = label.find(L"<c:dLblPos ");
	const size_t showLegendKey = label.find(L"<c:showLegendKey ");
	EXPECT_NE(label.find(L"<c:dLbl><c:idx val=\"0\"/><c:numFmt "), std::wstring::npos) << label;
	EXPECT_LT(numFmt, txPr) << label;
	EXPECT_LT(txPr, dLblPos) << label;
	EXPECT_LT(dLblPos, showLegendKey) << label;
	const size_t nSettings = (txPr - numFmt) + (showLegendKey - label.find(L"</c:txPr>") - 9);
	EXPECT_EQ(3 * (first_element(xml, L"c:dPt").size() + first_element(label, L"c:txPr").size() + nSettings),
			  nText - budget.text);
}

namespace
{
// A series with value format "0.00" and percentage format "0%" whose labels show dataLabelNumber (1 value,
// 2 percentage), and a run of three points whose labels show pointLabelNumber.
void set_series_and_point_label_kinds(cpdoccore::oox::oox_chart_series& oSeries, int dataLabelNumber, int pointLabelNumber)
{
	oSeries.content_.properties_ = boost::make_shared<cpdoccore::odf_reader::chart_format_properties>();
	oSeries.content_.properties_->push_back(cpdoccore::odf_reader::_property(L"data-label-number", dataLabelNumber));
	oSeries.content_.properties_->push_back(cpdoccore::odf_reader::_property(L"num_format", std::wstring(L"0.00")));
	oSeries.content_.properties_->push_back(cpdoccore::odf_reader::_property(L"percentage_num_format", std::wstring(L"0%")));
	oSeries.parse_properties();
	set_labelled_run(oSeries, 3, false);
	oSeries.content_.points_.back().properties_->push_back(cpdoccore::odf_reader::_property(L"data-label-number", pointLabelNumber));
}

// The c:numFmt element of xml, or an empty string.
std::wstring num_fmt_element(const std::wstring& xml)
{
	const size_t begin = xml.find(L"<c:numFmt ");
	if (begin == std::wstring::npos) return L"";
	return xml.substr(begin, xml.find(L"/>", begin) + 2 - begin);
}
} // namespace

// A point that shows its value on a series that shows percentages takes the value format, not the percentage format
// of the series labels (Excel would show a value of 10 as 1000%). What it writes counts against the chart budget.
TEST(OdfToOoxmlChart, PointShowingTheValueTakesTheValueFormatOnAPercentageSeries)
{
	cpdoccore::oox::oox_pie_series oSeries;
	set_series_and_point_label_kinds(oSeries, 2, 1);
	cpdoccore::oox::oox_styled_point_budget budget;
	const size_t nText = budget.text;
	oSeries.styledPointBudget_ = &budget;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	ASSERT_EQ(3u, count_of(xml, L"<c:dLbl>")) << xml;
	const std::wstring label = first_element(xml, L"c:dLbl");
	EXPECT_NE(label.find(L"<c:showVal val=\"1\"/>"), std::wstring::npos) << label;
	EXPECT_EQ(3u, count_of(xml, L"<c:numFmt formatCode=\"0.00\"")) << xml;
	EXPECT_EQ(1u, count_of(xml, L"<c:numFmt formatCode=\"0%\"")) << xml;
	EXPECT_NE(xml.find(L"<c:dLbls><c:numFmt formatCode=\"0%\""), std::wstring::npos) << xml;
	EXPECT_EQ(3 * (first_element(xml, L"c:dPt").size() + first_element(label, L"c:txPr").size() +
				   num_fmt_element(label).size()),
			  nText - budget.text);
}

// A point that shows its percentage on a series that shows values takes the percentage format. What it writes counts
// against the chart budget.
TEST(OdfToOoxmlChart, PointShowingThePercentageTakesThePercentageFormatOnAValueSeries)
{
	cpdoccore::oox::oox_pie_series oSeries;
	set_series_and_point_label_kinds(oSeries, 1, 2);
	cpdoccore::oox::oox_styled_point_budget budget;
	const size_t nText = budget.text;
	oSeries.styledPointBudget_ = &budget;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	ASSERT_EQ(3u, count_of(xml, L"<c:dLbl>")) << xml;
	const std::wstring label = first_element(xml, L"c:dLbl");
	EXPECT_NE(label.find(L"<c:showPercent val=\"1\"/>"), std::wstring::npos) << label;
	EXPECT_EQ(3u, count_of(xml, L"<c:numFmt formatCode=\"0%\"")) << xml;
	EXPECT_EQ(1u, count_of(xml, L"<c:numFmt formatCode=\"0.00\"")) << xml;
	EXPECT_NE(xml.find(L"<c:dLbls><c:numFmt formatCode=\"0.00\""), std::wstring::npos) << xml;
	EXPECT_EQ(3 * (first_element(xml, L"c:dPt").size() + first_element(label, L"c:txPr").size() +
				   num_fmt_element(label).size()),
			  nText - budget.text);
}

// A point that shows its percentage on a series that shows values "0.00" and has no percentage format writes no
// number format: with the value format Excel would show 25 % as 0.25. Nothing is charged for it.
TEST(OdfToOoxmlChart, PercentagePointWritesNoFormatWhenTheSeriesHasNoPercentageFormat)
{
	cpdoccore::oox::oox_pie_series oSeries;
	oSeries.content_.properties_ = boost::make_shared<cpdoccore::odf_reader::chart_format_properties>();
	oSeries.content_.properties_->push_back(cpdoccore::odf_reader::_property(L"data-label-number", 1));
	oSeries.content_.properties_->push_back(cpdoccore::odf_reader::_property(L"num_format", std::wstring(L"0.00")));
	oSeries.parse_properties();
	set_labelled_run(oSeries, 3, false);
	oSeries.content_.points_.back().properties_->push_back(cpdoccore::odf_reader::_property(L"data-label-number", 2));
	cpdoccore::oox::oox_styled_point_budget budget;
	const size_t nText = budget.text;
	oSeries.styledPointBudget_ = &budget;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	ASSERT_EQ(3u, count_of(xml, L"<c:dLbl>")) << xml;
	const std::wstring label = first_element(xml, L"c:dLbl");
	EXPECT_NE(label.find(L"<c:showPercent val=\"1\"/>"), std::wstring::npos) << label;
	EXPECT_EQ(L"", num_fmt_element(label)) << label;
	EXPECT_EQ(1u, count_of(xml, L"<c:numFmt ")) << xml;
	EXPECT_NE(xml.find(L"<c:dLbls><c:numFmt formatCode=\"0.00\""), std::wstring::npos) << xml;
	EXPECT_EQ(3 * (first_element(xml, L"c:dPt").size() + first_element(label, L"c:txPr").size()), nText - budget.text);
}

// A series that shows no labels but has a percentage format "0%": its labels are created only for the points that
// show their percentage, and those labels still take the percentage format. What they write counts against the
// chart budget.
TEST(OdfToOoxmlChart, PercentagePointTakesThePercentageFormatOfASeriesWithoutLabels)
{
	cpdoccore::oox::oox_pie_series oSeries;
	oSeries.content_.properties_ = boost::make_shared<cpdoccore::odf_reader::chart_format_properties>();
	oSeries.content_.properties_->push_back(cpdoccore::odf_reader::_property(L"percentage_num_format", std::wstring(L"0%")));
	oSeries.content_.text_properties_ = boost::make_shared<cpdoccore::odf_reader::text_format_properties>();
	oSeries.parse_properties();
	set_labelled_run(oSeries, 3, false);
	oSeries.content_.points_.back().properties_->push_back(cpdoccore::odf_reader::_property(L"data-label-number", 2));
	cpdoccore::oox::oox_styled_point_budget budget;
	const size_t nText = budget.text;
	oSeries.styledPointBudget_ = &budget;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	ASSERT_EQ(3u, count_of(xml, L"<c:dLbl>")) << xml;
	const std::wstring label = first_element(xml, L"c:dLbl");
	EXPECT_NE(label.find(L"<c:showPercent val=\"1\"/>"), std::wstring::npos) << label;
	EXPECT_EQ(L"<c:numFmt formatCode=\"0%\" sourceLinked=\"0\"/>", num_fmt_element(label)) << label;
	EXPECT_EQ(3u, count_of(xml, L"<c:numFmt ")) << xml;
	EXPECT_EQ(std::wstring::npos, xml.find(L"<c:dLbls><c:numFmt ")) << xml;
	EXPECT_EQ(3 * (first_element(xml, L"c:dPt").size() + first_element(label, L"c:txPr").size() +
				   num_fmt_element(label).size()),
			  nText - budget.text);
}

// A series without text properties gets its labels before its points are written. When it shows no labels but has a
// percentage format "0%" linked to the source, a point that shows its percentage takes that format and the link.
TEST(OdfToOoxmlChart, PercentagePointTakesTheLinkedPercentageFormatOfASeriesWithoutTextProperties)
{
	cpdoccore::oox::oox_pie_series oSeries;
	oSeries.content_.properties_ = boost::make_shared<cpdoccore::odf_reader::chart_format_properties>();
	oSeries.content_.properties_->push_back(cpdoccore::odf_reader::_property(L"percentage_num_format", std::wstring(L"0%")));
	oSeries.content_.properties_->push_back(cpdoccore::odf_reader::_property(L"link-data-style-to-source", true));
	oSeries.parse_properties();
	set_labelled_run(oSeries, 3, false);
	oSeries.content_.points_.back().properties_->push_back(cpdoccore::odf_reader::_property(L"data-label-number", 2));
	cpdoccore::oox::oox_styled_point_budget budget;
	const size_t nText = budget.text;
	oSeries.styledPointBudget_ = &budget;

	std::wstringstream oStream;
	oSeries.oox_serialize(oStream);
	const std::wstring xml = oStream.str();

	ASSERT_EQ(3u, count_of(xml, L"<c:dLbl>")) << xml;
	const std::wstring label = first_element(xml, L"c:dLbl");
	EXPECT_NE(label.find(L"<c:showPercent val=\"1\"/>"), std::wstring::npos) << label;
	EXPECT_EQ(L"<c:numFmt formatCode=\"0%\" sourceLinked=\"1\"/>", num_fmt_element(label)) << label;
	EXPECT_EQ(3u, count_of(xml, L"<c:numFmt ")) << xml;
	EXPECT_EQ(std::wstring::npos, xml.find(L"<c:dLbls><c:numFmt ")) << xml;
	EXPECT_EQ(3 * (first_element(xml, L"c:dPt").size() + first_element(label, L"c:txPr").size() +
				   num_fmt_element(label).size()),
			  nText - budget.text);
}
