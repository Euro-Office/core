// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODF chart -> DrawingML series: only data points that have a style of their own
// become c:dPt (and their c:dLbl). A run of points without a style
// (<chart:data-point chart:repeated="n"/>) looks like the rest of the series, so
// writing one empty c:dPt and c:dLbl per point only makes the chart part larger:
// a long data series turns into hundreds of thousands of empty elements.

#include "gtest/gtest.h"

#include "OdfFile/Reader/Converter/oox_chart_series.h"

#include <sstream>
#include <string>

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
	EXPECT_EQ(xml.find(L"<c:dLbl><c:idx val=\"0\"/>"), std::wstring::npos) << xml;
	EXPECT_EQ(xml.find(L"<c:dLbl><c:idx val=\"5\"/>"), std::wstring::npos) << xml;
}
