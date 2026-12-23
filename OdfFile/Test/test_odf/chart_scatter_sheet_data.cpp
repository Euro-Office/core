// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODS scatter chart -> DrawingML c:scatterChart. The fixture's chart object has
// no local table (MS Office writes ODS charts this way): its two series take
// their x values (Sheet1 A2:A5 and D2:D5, each series its own chart:domain) and
// y values (B2:B5, C2:C5) from the sheet only. Without c:xVal and c:yVal the
// chart shows no data at all; with the first series' x range for both, the
// second series is drawn at the wrong x positions.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
std::wstring scatter_chart()
{
	const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/chart_scatter_sheet_data.ods");
	if (dir.empty())
		return L"";
	return read_part(dir, L"xl/charts/chart1.xml");
}

size_t count(const std::wstring& xml, const std::wstring& what)
{
	size_t n = 0;
	for (size_t pos = xml.find(what); pos != std::wstring::npos; pos = xml.find(what, pos + what.size()))
		++n;
	return n;
}
} // namespace

TEST(OdfToOoxmlChartScatter, SeriesWithoutLocalTableKeepTheirSheetRanges)
{
	const std::wstring xml = scatter_chart();
	ASSERT_FALSE(xml.empty()) << "ODS -> XLSX conversion failed or xl/charts/chart1.xml is missing";
	EXPECT_TRUE(is_well_formed(xml));
	ASSERT_NE(xml.find(L"<c:scatterChart>"), std::wstring::npos);
	EXPECT_EQ(count(xml, L"<c:ser>"), 2u);

	EXPECT_EQ(count(xml, L"<c:xVal><c:numRef><c:f>Sheet1!$A$2:$A$5</c:f>"), 1u);
	EXPECT_EQ(count(xml, L"<c:xVal><c:numRef><c:f>Sheet1!$D$2:$D$5</c:f>"), 1u);
	EXPECT_EQ(count(xml, L"<c:yVal><c:numRef><c:f>Sheet1!$B$2:$B$5</c:f>"), 1u);
	EXPECT_EQ(count(xml, L"<c:yVal><c:numRef><c:f>Sheet1!$C$2:$C$5</c:f>"), 1u);
}
