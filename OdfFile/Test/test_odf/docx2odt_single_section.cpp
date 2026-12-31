// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: the last section of a document becomes the master page "Standard" before the body is converted.
// A first section with the same properties, as the only section of a document is, takes that master page instead
// of an identical copy.

#include "gtest/gtest.h"

#include "common.h"

#include <string>
#include <vector>

namespace
{
	std::wstring attribute(const std::wstring& tag, const std::wstring& name)
	{
		const std::wstring key = L" " + name + L"=\"";
		const size_t start = tag.find(key);
		if (start == std::wstring::npos)
			return L"";
		const size_t end = tag.find(L'"', start + key.size());
		return end == std::wstring::npos ? L"" : tag.substr(start + key.size(), end - start - key.size());
	}

	// The values of one attribute of all elements "name", in document order.
	std::vector<std::wstring> attributes(const std::wstring& xml, const std::wstring& name, const std::wstring& attr)
	{
		std::vector<std::wstring> values;
		for (size_t start = xml.find(L"<" + name + L" "); start != std::wstring::npos;
			 start = xml.find(L"<" + name + L" ", start + 1))
		{
			const size_t gt = xml.find(L'>', start);
			if (gt == std::wstring::npos)
				break;
			const std::wstring value = attribute(xml.substr(start, gt + 1 - start), attr);
			if (!value.empty())
				values.push_back(value);
		}
		return values;
	}
}

// One section with a header: one master page, "Standard", with that header, and the body names no other.
TEST(DocxToOdtSingleSection, FirstParagraphTakesStandard)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/single_section.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring styles = read_part(dir, L"styles.xml");
	const std::wstring content = read_part(dir, L"content.xml");

	const std::vector<std::wstring> masters = attributes(styles, L"style:master-page", L"style:name");
	ASSERT_EQ(masters.size(), 1u) << styles.substr(styles.find(L"<office:master-styles"));
	EXPECT_EQ(masters[0], L"Standard");
	EXPECT_NE(styles.find(L"HEADER-SINGLE"), std::wstring::npos);

	for (const std::wstring& name : attributes(content, L"style:style", L"style:master-page-name"))
		EXPECT_EQ(name, L"Standard");
	EXPECT_NE(content.find(L"SINGLE-ONE"), std::wstring::npos);
}

// The first and the last section have the same properties, a continuous section with two columns is between
// them: the first paragraph takes "Standard" too.
TEST(DocxToOdtSingleSection, FirstSectionLikeTheLastTakesStandard)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/first_section_as_last.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring content = read_part(dir, L"content.xml");

	const std::vector<std::wstring> named = attributes(content, L"style:style", L"style:master-page-name");
	ASSERT_FALSE(named.empty()) << content;
	EXPECT_EQ(named[0], L"Standard");
	EXPECT_NE(content.find(L"fo:column-count=\"2\""), std::wstring::npos);
}

// Two sections keep a master page each: the first paragraph names the first one, the second section the other.
TEST(DocxToOdtSingleSection, TwoSectionsKeepTheirMasterPages)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/two_sections.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring styles = read_part(dir, L"styles.xml");
	const std::wstring content = read_part(dir, L"content.xml");

	const std::vector<std::wstring> named = attributes(content, L"style:style", L"style:master-page-name");
	ASSERT_EQ(named.size(), 2u) << content;
	EXPECT_NE(named[0], named[1]);
	EXPECT_NE(styles.find(L"HEADER-FIRST"), std::wstring::npos);
	EXPECT_NE(styles.find(L"HEADER-SECOND"), std::wstring::npos);
}
