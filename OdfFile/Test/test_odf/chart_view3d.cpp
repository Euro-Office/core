// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODF 3D chart -> DrawingML c:view3D. The rotation comes from the plot area's
// dr3d:transform, which LibreOffice and MS Office write as "matrix (...)"
// with a space before the bracket, and the camera vectors dr3d:vpn, dr3d:vup
// and dr3d:vrp. A 3D line chart without c:view3D is drawn without its series.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

#include "DesktopEditor/common/Directory.h"
#include "OfficeUtils/src/OfficeUtils.h"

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

std::string narrow(const std::wstring& text)
{
	return std::string(text.begin(), text.end());
}

// XLSX -> ODS (our writer) -> XLSX (our reader)
class XlsxOdsXlsxView3D : public ::testing::Test
{
protected:
	void round_trip(const std::wstring& xlsx)
	{
		const std::wstring odsDir = convert_ooxml_to_odf_dir(xlsx);
		ASSERT_FALSE(odsDir.empty()) << "XLSX -> ODS conversion failed";
		for (const std::wstring& path : NSDirectory::GetFiles(odsDir, true)) //the chart object
		{
			if (path.find(L"Object") != std::wstring::npos && path.find(L"content.xml") != std::wstring::npos)
				NSFile::CFileBinary::ReadAllTextUtf8(path, m_sObject);
		}
		ASSERT_FALSE(m_sObject.empty()) << "no chart object in the ODS";

		m_sTempDir = NSDirectory::CreateDirectoryWithUniqueName(L"ExampleFiles");
		ASSERT_FALSE(m_sTempDir.empty());
		const std::wstring ods = m_sTempDir + FILE_SEPARATOR_STR + L"view3d.ods";
		COfficeUtils oCOfficeUtils(NULL);
		ASSERT_EQ(S_OK, oCOfficeUtils.CompressFileOrDirectory(odsDir, ods, true));

		const std::wstring xlsxDir = convert_odf_to_ooxml_dir(ods);
		ASSERT_FALSE(xlsxDir.empty()) << "ODS -> XLSX conversion failed";
		m_sView = view3d(read_part(xlsxDir, L"xl/charts/chart1.xml"));
		ASSERT_FALSE(m_sView.empty()) << "no c:view3D after the round trip";
	}
	void TearDown() override
	{
		if (!m_sTempDir.empty())
			NSDirectory::DeleteDirectory(m_sTempDir);
	}

	std::wstring m_sTempDir;
	std::wstring m_sObject;
	std::wstring m_sView;
};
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

TEST(OdfToOoxmlChartView3D, LineChartTurnedToRotY90)
{
	// LibreOffice, rotX 60 / rotY 90: the matrix is elevation times rotation with a cosine of 0
	const std::wstring xml = convert_chart_part(L"ExampleFiles/chart_line_3d_rot_y_90.ods");
	ASSERT_FALSE(xml.empty()) << "conversion failed or xl/charts/chart1.xml is missing";
	const std::wstring view = view3d(xml);
	ASSERT_FALSE(view.empty()) << "no c:view3D";
	EXPECT_NE(view.find(L"<c:rotX val=\"60\"/>"), std::wstring::npos) << narrow(view);
	EXPECT_NE(view.find(L"<c:rotY val=\"90\"/>"), std::wstring::npos) << narrow(view);
}

TEST(OdfToOoxmlChartView3D, BarChartRightAngledTurnedToRotY270)
{
	// LibreOffice, right-angled axes, rotX 30 / rotY 270: the X and Z angles of the matrix must not mix
	const std::wstring xml = convert_chart_part(L"ExampleFiles/chart_bar_3d_rot_y_270.ods");
	ASSERT_FALSE(xml.empty()) << "conversion failed or xl/charts/chart1.xml is missing";
	const std::wstring view = view3d(xml);
	ASSERT_FALSE(view.empty()) << "no c:view3D";
	EXPECT_NE(view.find(L"<c:rotX val=\"30\"/>"), std::wstring::npos) << narrow(view);
	EXPECT_NE(view.find(L"<c:rotY val=\"270\"/>"), std::wstring::npos) << narrow(view);
	EXPECT_NE(view.find(L"<c:rAngAx val=\"1\"/>"), std::wstring::npos) << narrow(view);
}

TEST(OdfToOoxmlChartView3D, PieChartTurnedByAngleOffset)
{
	// LibreOffice keeps the turn of a 3D pie in chart:angle-offset (0 = rotY 90), not in the matrix
	const std::wstring xml = convert_chart_part(L"ExampleFiles/chart_pie_3d_angle_offset.ods");
	ASSERT_FALSE(xml.empty()) << "conversion failed or xl/charts/chart1.xml is missing";
	const std::wstring view = view3d(xml);
	ASSERT_FALSE(view.empty()) << "no c:view3D";
	EXPECT_NE(view.find(L"<c:rotX val=\"30\"/>"), std::wstring::npos) << narrow(view);
	EXPECT_NE(view.find(L"<c:rotY val=\"90\"/>"), std::wstring::npos) << narrow(view);
}

TEST(OdfToOoxmlChartView3D, LineChartOfTheOldWriter)
{
	// dr3d:vpn and dr3d:vup (0 0 0): saved by our writer before it followed LibreOffice, rotX 30 / rotY 40
	const std::wstring xml = convert_chart_part(L"ExampleFiles/chart_line_3d_old_writer.ods");
	ASSERT_FALSE(xml.empty()) << "conversion failed or xl/charts/chart1.xml is missing";
	const std::wstring view = view3d(xml);
	ASSERT_FALSE(view.empty()) << "no c:view3D";
	EXPECT_NE(view.find(L"<c:rotX val=\"30\"/>"), std::wstring::npos) << narrow(view);
	EXPECT_NE(view.find(L"<c:rotY val=\"40\"/>"), std::wstring::npos) << narrow(view);
	// the old writer kept no perspective: the OOXML default, not one made from its fixed dr3d:vrp
	EXPECT_NE(view.find(L"<c:perspective val=\"30\"/>"), std::wstring::npos) << narrow(view);
}

TEST(OdfToOoxmlChartView3D, LineChartOfTheOldWriterTurnedInLibreOffice)
{
	// an old file whose view LibreOffice changed to rotX 30 / rotY 40: LibreOffice keeps the camera (0 0 0)
	// but writes its own matrix form, with an angle about Z
	const std::wstring xml = convert_chart_part(L"ExampleFiles/chart_line_3d_old_writer_turned.ods");
	ASSERT_FALSE(xml.empty()) << "conversion failed or xl/charts/chart1.xml is missing";
	const std::wstring view = view3d(xml);
	ASSERT_FALSE(view.empty()) << "no c:view3D";
	EXPECT_NE(view.find(L"<c:rotX val=\"30\"/>"), std::wstring::npos) << narrow(view);
	EXPECT_NE(view.find(L"<c:rotY val=\"40\"/>"), std::wstring::npos) << narrow(view);
}

TEST(OdfToOoxmlChartView3D, LineChartTurnedAboutZ)
{
	// LibreOffice's 3D view dialog, X 34 / Y 31 / Z -16 under its default camera: LibreOffice reads 44 / 343
	const std::wstring xml = convert_chart_part(L"ExampleFiles/chart_line_3d_turned_about_z.ods");
	ASSERT_FALSE(xml.empty()) << "conversion failed or xl/charts/chart1.xml is missing";
	const std::wstring view = view3d(xml);
	ASSERT_FALSE(view.empty()) << "no c:view3D";
	EXPECT_NE(view.find(L"<c:rotX val=\"44\"/>"), std::wstring::npos) << narrow(view);
	EXPECT_NE(view.find(L"<c:rotY val=\"343\"/>"), std::wstring::npos) << narrow(view);
}

TEST(OdfToOoxmlChartView3D, PieChartOfTheOldWriter)
{
	// the old writer added 90 to rotX of a pie: rotX 30 was written as 120
	const std::wstring xml = convert_chart_part(L"ExampleFiles/chart_pie_3d_old_writer.ods");
	ASSERT_FALSE(xml.empty()) << "conversion failed or xl/charts/chart1.xml is missing";
	const std::wstring view = view3d(xml);
	ASSERT_FALSE(view.empty()) << "no c:view3D";
	EXPECT_NE(view.find(L"<c:rotX val=\"30\"/>"), std::wstring::npos) << narrow(view);
	EXPECT_NE(view.find(L"<c:rotY val=\"0\"/>"), std::wstring::npos) << narrow(view);
}

TEST_F(XlsxOdsXlsxView3D, LineChartKeepsItsView)
{
	round_trip(L"ExampleFiles/chart_line_3d_view.xlsx");
	EXPECT_NE(m_sView.find(L"<c:rotX val=\"30\"/>"), std::wstring::npos) << narrow(m_sView);
	EXPECT_NE(m_sView.find(L"<c:rotY val=\"40\"/>"), std::wstring::npos) << narrow(m_sView);
	EXPECT_NE(m_sView.find(L"<c:rAngAx val=\"0\"/>"), std::wstring::npos) << narrow(m_sView);
	EXPECT_NE(m_sView.find(L"<c:perspective val=\"60\"/>"), std::wstring::npos) << narrow(m_sView);
}

TEST_F(XlsxOdsXlsxView3D, LineChartSeenFromBelowAndBehindKeepsItsView)
{
	round_trip(L"ExampleFiles/chart_line_3d_view_turned.xlsx");
	EXPECT_NE(m_sView.find(L"<c:rotX val=\"-20\"/>"), std::wstring::npos) << narrow(m_sView);
	EXPECT_NE(m_sView.find(L"<c:rotY val=\"200\"/>"), std::wstring::npos) << narrow(m_sView);
	EXPECT_NE(m_sView.find(L"<c:perspective val=\"30\"/>"), std::wstring::npos) << narrow(m_sView);
}

TEST_F(XlsxOdsXlsxView3D, RightAngledBarChartKeepsItsView)
{
	round_trip(L"ExampleFiles/chart_bar_3d_view_right_angled.xlsx");
	EXPECT_NE(m_sView.find(L"<c:rotX val=\"15\"/>"), std::wstring::npos) << narrow(m_sView);
	EXPECT_NE(m_sView.find(L"<c:rotY val=\"20\"/>"), std::wstring::npos) << narrow(m_sView);
	EXPECT_NE(m_sView.find(L"<c:rAngAx val=\"1\"/>"), std::wstring::npos) << narrow(m_sView);
}

TEST_F(XlsxOdsXlsxView3D, PieChartKeepsItsView)
{
	round_trip(L"ExampleFiles/chart_pie_3d_view.xlsx");
	// as LibreOffice writes it: the turn in chart:angle-offset, the camera on the Z axis
	EXPECT_NE(m_sObject.find(L"chart:angle-offset=\"0\""), std::wstring::npos);
	EXPECT_NE(m_sObject.find(L"dr3d:vpn=\"(0 0 1)\""), std::wstring::npos);
	EXPECT_NE(m_sView.find(L"<c:rotX val=\"30\"/>"), std::wstring::npos) << narrow(m_sView);
	EXPECT_NE(m_sView.find(L"<c:rotY val=\"90\"/>"), std::wstring::npos) << narrow(m_sView);
	EXPECT_NE(m_sView.find(L"<c:perspective val=\"30\"/>"), std::wstring::npos) << narrow(m_sView);
}
