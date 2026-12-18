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
