// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODF 3D chart -> DrawingML c:view3D. The rotation comes from the plot area's
// dr3d:transform, which LibreOffice and MS Office write as "matrix (...)"
// with a space before the bracket, and the camera vectors dr3d:vpn, dr3d:vup
// and dr3d:vrp. A 3D line chart without c:view3D is drawn without its series.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
std::wstring convert_chart_part(const std::wstring& fixture)
{
	const std::wstring dir = convert_odf_to_ooxml_dir(fixture);
	if (dir.empty())
		return L"";
	return read_part(dir, L"xl/charts/chart1.xml");
}

std::wstring view3d(const std::wstring& xml)
{
	const size_t begin = xml.find(L"<c:view3D>");
	if (begin == std::wstring::npos)
		return L"";
	const size_t end = xml.find(L"</c:view3D>", begin);
	if (end == std::wstring::npos)
		return L"";
	return xml.substr(begin, end - begin);
}
} // namespace

TEST(OdfToOoxmlChartView3D, LineChartMatrixWithSpace)
{
	const std::wstring xml = convert_chart_part(L"ExampleFiles/chart_line_3d_matrix_space.ods");
	ASSERT_FALSE(xml.empty()) << "conversion failed or xl/charts/chart1.xml is missing";
	ASSERT_NE(xml.find(L"<c:line3DChart>"), std::wstring::npos);
	const std::wstring view = view3d(xml);
	ASSERT_FALSE(view.empty()) << "no c:view3D";
	EXPECT_NE(view.find(L"<c:rotX val=\"15\"/>"), std::wstring::npos) << std::string(view.begin(), view.end());
	EXPECT_NE(view.find(L"<c:rotY val=\"20\"/>"), std::wstring::npos) << std::string(view.begin(), view.end());
	EXPECT_NE(view.find(L"<c:rAngAx val=\"0\"/>"), std::wstring::npos);
	EXPECT_NE(view.find(L"<c:perspective val=\"30\"/>"), std::wstring::npos) << std::string(view.begin(), view.end());
}

TEST(OdfToOoxmlChartView3D, PieChartCameraWithTrailingSpace)
{
	// dr3d:vrp="(x y z )": the space before the bracket must not drop the camera distance
	const std::wstring xml = convert_chart_part(L"ExampleFiles/chart_pie_3d_matrix_space.ods");
	ASSERT_FALSE(xml.empty()) << "conversion failed or xl/charts/chart1.xml is missing";
	ASSERT_NE(xml.find(L"<c:pie3DChart>"), std::wstring::npos);
	const std::wstring view = view3d(xml);
	ASSERT_FALSE(view.empty()) << "no c:view3D";
	EXPECT_NE(view.find(L"<c:rotX val=\"30\"/>"), std::wstring::npos) << std::string(view.begin(), view.end());
	EXPECT_NE(view.find(L"<c:rotY val=\"0\"/>"), std::wstring::npos) << std::string(view.begin(), view.end());
	EXPECT_NE(view.find(L"<c:perspective val=\"26\"/>"), std::wstring::npos) << std::string(view.begin(), view.end());
}

TEST(OdfToOoxmlChartView3D, BarChartRightAngledAxes)
{
	const std::wstring xml = convert_chart_part(L"ExampleFiles/chart_bar_3d_right_angled_axes.ods");
	ASSERT_FALSE(xml.empty()) << "conversion failed or xl/charts/chart1.xml is missing";
	ASSERT_NE(xml.find(L"<c:bar3DChart>"), std::wstring::npos);
	const std::wstring view = view3d(xml);
	ASSERT_FALSE(view.empty()) << "no c:view3D";
	EXPECT_NE(view.find(L"<c:rAngAx val=\"1\"/>"), std::wstring::npos) << std::string(view.begin(), view.end());
	EXPECT_EQ(view.find(L"<c:perspective"), std::wstring::npos) << std::string(view.begin(), view.end());
	EXPECT_NE(view.find(L"<c:rotX val=\"16\"/>"), std::wstring::npos) << std::string(view.begin(), view.end());
	EXPECT_NE(view.find(L"<c:rotY val=\"19\"/>"), std::wstring::npos) << std::string(view.begin(), view.end());
}

TEST(OdfToOoxmlChartView3D, MatrixWithoutSpaceAndShortCameraVector)
{
	// "matrix(" without a space, and dr3d:vup="(0 1 0)": a vector of 7 characters must be read,
	// otherwise the camera is dropped and the view becomes rotX 5, rotY 355
	const std::wstring xml = convert_chart_part(L"ExampleFiles/chart_line_3d_short_camera.ods");
	ASSERT_FALSE(xml.empty()) << "conversion failed or xl/charts/chart1.xml is missing";
	const std::wstring view = view3d(xml);
	ASSERT_FALSE(view.empty()) << "no c:view3D";
	EXPECT_NE(view.find(L"<c:rotX val=\"15\"/>"), std::wstring::npos) << std::string(view.begin(), view.end());
	EXPECT_NE(view.find(L"<c:rotY val=\"20\"/>"), std::wstring::npos) << std::string(view.begin(), view.end());
	EXPECT_NE(view.find(L"<c:perspective val=\"30\"/>"), std::wstring::npos) << std::string(view.begin(), view.end());
}

TEST(OdfToOoxmlChartView3D, NonFiniteMatrixAndCameraDistance)
{
	// "nan" in dr3d:transform and dr3d:vrp: angles fall back to 0, the camera to the far end (perspective 0)
	const std::wstring xml = convert_chart_part(L"ExampleFiles/chart_line_3d_nan_matrix.ods");
	ASSERT_FALSE(xml.empty()) << "conversion failed or xl/charts/chart1.xml is missing";
	const std::wstring view = view3d(xml);
	ASSERT_FALSE(view.empty()) << "no c:view3D";
	EXPECT_NE(view.find(L"<c:rotX val=\"0\"/>"), std::wstring::npos) << std::string(view.begin(), view.end());
	EXPECT_NE(view.find(L"<c:rotY val=\"0\"/>"), std::wstring::npos) << std::string(view.begin(), view.end());
	EXPECT_NE(view.find(L"<c:perspective val=\"0\"/>"), std::wstring::npos) << std::string(view.begin(), view.end());
}

TEST(OdfToOoxmlChartView3D, MalformedTransformAndCameraDistance)
{
	// dr3d:transform="matrix (1 2 3" and dr3d:vrp="( a b c )": the chart converts without c:view3D,
	// the rest of the document is not lost
	const std::wstring xml = convert_chart_part(L"ExampleFiles/chart_line_3d_malformed.ods");
	ASSERT_FALSE(xml.empty()) << "conversion failed or xl/charts/chart1.xml is missing";
	EXPECT_NE(xml.find(L"<c:line3DChart>"), std::wstring::npos);
	EXPECT_EQ(xml.find(L"<c:view3D>"), std::wstring::npos);
}
