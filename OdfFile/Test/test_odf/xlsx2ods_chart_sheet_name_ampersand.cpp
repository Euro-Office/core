// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: the cell ranges of a chart name their sheet, and a sheet name can contain '&'. The
// XML writer leaves '&' to the caller, so the chart writer has to escape the range attributes. When
// it did not, the chart's content.xml was not well-formed and the chart was lost when the file was
// opened again.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// The value of the first attribute with the given name, as written in the XML text.
	std::wstring raw_attribute(const std::wstring& xml, const std::wstring& name)
	{
		const std::wstring key = L" " + name + L"=\"";
		const size_t pos = xml.find(key);
		if (pos == std::wstring::npos)
			return L"";
		const size_t start = pos + key.size();
		const size_t end = xml.find(L'"', start);
		if (end == std::wstring::npos)
			return L"";
		return xml.substr(start, end - start);
	}

	std::string narrow(const std::wstring& value)
	{
		return std::string(value.begin(), value.end());
	}

	class XlsxToOdsChartSheetNameAmpersand : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/chart_sheet_name_ampersand.xlsx");
			ASSERT_FALSE(dir.empty()) << "conversion failed";
			xml = read_part(dir, L"Object 1/content.xml");
			ASSERT_FALSE(xml.empty()) << "Object 1/content.xml is missing";
		}

		std::wstring xml;
	};
} // namespace

TEST_F(XlsxToOdsChartSheetNameAmpersand, ChartContentIsWellFormed)
{
	EXPECT_TRUE(is_well_formed(xml));
}

TEST_F(XlsxToOdsChartSheetNameAmpersand, RangesEscapeTheSheetName)
{
	const std::wstring sheet = L"&apos;A &amp; B&apos;";
	EXPECT_EQ(raw_attribute(xml, L"chart:label-cell-address"), sheet + L".$A$2")
		<< narrow(raw_attribute(xml, L"chart:label-cell-address"));
	EXPECT_EQ(raw_attribute(xml, L"chart:values-cell-range-address"), sheet + L".$B$2:" + sheet + L".$D$2")
		<< narrow(raw_attribute(xml, L"chart:values-cell-range-address"));

	const size_t categories = xml.find(L"<chart:categories ");
	ASSERT_NE(categories, std::wstring::npos);
	EXPECT_EQ(raw_attribute(xml.substr(categories), L"table:cell-range-address"),
			  sheet + L".$B$1:" + sheet + L".$D$1");
}
