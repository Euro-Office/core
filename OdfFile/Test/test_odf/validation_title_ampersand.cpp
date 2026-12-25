// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// The title of a data validation's input message or error alert is free text and can contain '&'.
// The XML writer leaves '&' to the caller, so both converters have to escape the title. When they
// did not, XLSX -> ODS wrote a content.xml that was not well-formed (other applications could not
// open the file, and on reopening, the cells of the sheet were lost), and ODS -> XLSX wrote a sheet
// part that was not well-formed (the validation was dropped when the file was opened).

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

	// The part of the XML text from the first element with the given name on.
	std::wstring from_element(const std::wstring& xml, const std::wstring& name)
	{
		const size_t pos = xml.find(L"<" + name + L" ");
		return pos == std::wstring::npos ? L"" : xml.substr(pos);
	}

	// Both fixtures hold one list validation on A1:A5 of sheet "Data" with the error alert title
	// "Q&A <check>" and the input message title "R&D input".
	const std::wstring error_title = L"Q&amp;A &lt;check&gt;";
	const std::wstring prompt_title = L"R&amp;D input";
} // namespace

TEST(XlsxToOdsValidationTitleAmpersand, ContentIsWellFormed)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/validation_title_ampersand.xlsx");
	ASSERT_FALSE(dir.empty()) << "conversion failed";
	const std::wstring xml = read_part(dir, L"content.xml");
	ASSERT_FALSE(xml.empty()) << "content.xml is missing";

	EXPECT_TRUE(is_well_formed(xml));

	const std::wstring error = from_element(xml, L"table:error-message");
	ASSERT_FALSE(error.empty()) << "no table:error-message";
	EXPECT_EQ(raw_attribute(error, L"table:title"), error_title) << narrow(raw_attribute(error, L"table:title"));

	const std::wstring help = from_element(xml, L"table:help-message");
	ASSERT_FALSE(help.empty()) << "no table:help-message";
	EXPECT_EQ(raw_attribute(help, L"table:title"), prompt_title) << narrow(raw_attribute(help, L"table:title"));
}

TEST(OdsToXlsxValidationTitleAmpersand, SheetIsWellFormed)
{
	const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/validation_title_ampersand.ods");
	ASSERT_FALSE(dir.empty()) << "conversion failed";
	const std::wstring xml = read_part(dir, L"xl/worksheets/sheet1.xml");
	ASSERT_FALSE(xml.empty()) << "sheet1.xml is missing";

	EXPECT_TRUE(is_well_formed(xml));

	const std::wstring validation = from_element(xml, L"x14:dataValidation");
	ASSERT_FALSE(validation.empty()) << "no x14:dataValidation";
	EXPECT_EQ(raw_attribute(validation, L"errorTitle"), error_title)
		<< narrow(raw_attribute(validation, L"errorTitle"));
	EXPECT_EQ(raw_attribute(validation, L"promptTitle"), prompt_title)
		<< narrow(raw_attribute(validation, L"promptTitle"));
}
