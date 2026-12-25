// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: the marker of a line, radar or scatter series goes on the series style, where the
// fill colours the symbol. A point gets a style of its own only when it has a c:dPt or when the
// marker differs from the series. A styled data point counts as formatted on its own, so styling
// every point made the chart show one legend entry per point after the file was opened again.

#include "gtest/gtest.h"

#include "common.h"

#include <cwctype>
#include <string>
#include <vector>

namespace
{
	std::wstring attribute(const std::wstring& tag, const std::wstring& name)
	{
		const std::wstring key = L" " + name + L"=\"";
		const size_t pos = tag.find(key);
		if (pos == std::wstring::npos)
			return L"";
		const size_t start = pos + key.size();
		const size_t end = tag.find(L'"', start);
		if (end == std::wstring::npos)
			return L"";
		return tag.substr(start, end - start);
	}

	// Start tags of all elements with the given name, in document order.
	std::vector<std::wstring> start_tags(const std::wstring& xml, const std::wstring& name)
	{
		std::vector<std::wstring> tags;
		const std::wstring open = L"<" + name + L" ";
		size_t pos = 0;
		while ((pos = xml.find(open, pos)) != std::wstring::npos)
		{
			const size_t end = xml.find(L'>', pos);
			if (end == std::wstring::npos)
				break;
			tags.push_back(xml.substr(pos, end - pos + 1));
			pos = end;
		}
		return tags;
	}

	// The text of each chart:series element, in document order.
	std::vector<std::wstring> series_elements(const std::wstring& xml)
	{
		std::vector<std::wstring> series;
		size_t pos = 0;
		while ((pos = xml.find(L"<chart:series ", pos)) != std::wstring::npos)
		{
			const size_t tag_end = xml.find(L'>', pos);
			if (tag_end == std::wstring::npos)
				break;
			size_t end = tag_end + 1;
			if (xml[tag_end - 1] != L'/')
			{
				end = xml.find(L"</chart:series>", tag_end);
				if (end == std::wstring::npos)
					break;
			}
			series.push_back(xml.substr(pos, end - pos));
			pos = end;
		}
		return series;
	}

	// The start tag of the given properties element (style:graphic-properties, style:chart-properties)
	// of a chart style.
	std::wstring style_properties(const std::wstring& xml, const std::wstring& style_name, const std::wstring& element)
	{
		const std::wstring key = L"style:name=\"" + style_name + L"\"";
		const size_t pos = xml.find(key);
		if (pos == std::wstring::npos)
			return L"";
		const size_t end = xml.find(L"</style:style>", pos);
		const std::vector<std::wstring> tags =
			start_tags(xml.substr(pos, end == std::wstring::npos ? std::wstring::npos : end - pos),
					   element);
		return tags.empty() ? L"" : tags.front();
	}

	std::wstring graphic_properties(const std::wstring& xml, const std::wstring& style_name)
	{
		return style_properties(xml, style_name, L"style:graphic-properties");
	}

	std::wstring chart_properties(const std::wstring& xml, const std::wstring& style_name)
	{
		return style_properties(xml, style_name, L"style:chart-properties");
	}

	std::wstring lower(std::wstring value)
	{
		for (wchar_t& c : value)
			c = static_cast<wchar_t>(std::towlower(c));
		return value;
	}

	std::string narrow(const std::wstring& value)
	{
		return std::string(value.begin(), value.end());
	}

	class XlsxToOdsChartMarkerPoints : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/chart_line_marker_points.xlsx");
			ASSERT_FALSE(dir.empty()) << "conversion failed";
			xml = read_part(dir, L"Object 1/content.xml");
			ASSERT_FALSE(xml.empty()) << "Object 1/content.xml is missing";
			series = series_elements(xml);
			ASSERT_EQ(series.size(), 4u);
		}

		std::wstring xml;
		std::vector<std::wstring> series;
	};
} // namespace

TEST_F(XlsxToOdsChartMarkerPoints, MarkerLikeTheSeriesLeavesThePointsUnstyled)
{
	for (const std::wstring& point : start_tags(series[0], L"chart:data-point"))
		EXPECT_TRUE(attribute(point, L"chart:style-name").empty()) << narrow(point);

	// The marker is not lost: the series style carries its symbol and fill.
	const std::wstring style = attribute(start_tags(series[0], L"chart:series").front(), L"chart:style-name");
	EXPECT_EQ(lower(attribute(graphic_properties(xml, style), L"draw:fill-color")), L"#004586");
	EXPECT_EQ(attribute(chart_properties(xml, style), L"chart:symbol-name"), L"square");
}

TEST_F(XlsxToOdsChartMarkerPoints, OnlyThePointWithItsOwnFillIsStyled)
{
	const std::vector<std::wstring> points = start_tags(series[1], L"chart:data-point");
	ASSERT_EQ(points.size(), 3u);

	EXPECT_TRUE(attribute(points[0], L"chart:style-name").empty()) << narrow(points[0]);
	EXPECT_EQ(attribute(points[0], L"chart:repeated"), L"1");
	EXPECT_TRUE(attribute(points[2], L"chart:style-name").empty()) << narrow(points[2]);
	EXPECT_EQ(attribute(points[2], L"chart:repeated"), L"1");

	const std::wstring style = attribute(points[1], L"chart:style-name");
	ASSERT_FALSE(style.empty()) << narrow(points[1]);
	EXPECT_EQ(lower(attribute(graphic_properties(xml, style), L"draw:fill-color")), L"#00ff00");
}

TEST_F(XlsxToOdsChartMarkerPoints, MarkerWithItsOwnFillStaysOnThePoints)
{
	const std::vector<std::wstring> points = start_tags(series[2], L"chart:data-point");
	ASSERT_EQ(points.size(), 1u);
	EXPECT_EQ(attribute(points[0], L"chart:repeated"), L"3");

	const std::wstring style = attribute(points[0], L"chart:style-name");
	ASSERT_FALSE(style.empty()) << narrow(points[0]);
	EXPECT_EQ(lower(attribute(graphic_properties(xml, style), L"draw:fill-color")), L"#7e0021");
}

TEST_F(XlsxToOdsChartMarkerPoints, MarkerWithoutShapePropertiesLeavesThePointsUnstyled)
{
	// c:marker with only c:symbol and c:size: the series style takes the symbol and its size.
	for (const std::wstring& point : start_tags(series[3], L"chart:data-point"))
		EXPECT_TRUE(attribute(point, L"chart:style-name").empty()) << narrow(point);

	const std::wstring style = attribute(start_tags(series[3], L"chart:series").front(), L"chart:style-name");
	const std::wstring properties = chart_properties(xml, style);
	EXPECT_EQ(attribute(properties, L"chart:symbol-name"), L"arrow-up");
	EXPECT_EQ(attribute(properties, L"chart:symbol-width"), L"9pt");
	EXPECT_EQ(lower(attribute(graphic_properties(xml, style), L"draw:fill-color")), L"#ffd320");
}
