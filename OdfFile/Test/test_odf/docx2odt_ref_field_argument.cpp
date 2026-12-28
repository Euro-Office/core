// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: the bookmark name of a REF field, with and without a space before the field name. The ODT reader
// writes text:bookmark-ref as "REF name \h", Word as " REF name \h ".

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// Start tag of the text:bookmark-ref element whose content holds `result`, or an empty string.
	std::wstring bookmark_ref_tag(const std::wstring& content, const std::wstring& result)
	{
		const size_t r = content.find(result);
		if (r == std::wstring::npos)
			return L"";
		const size_t b = content.rfind(L"<text:bookmark-ref", r);
		if (b == std::wstring::npos)
			return L"";
		const size_t e = content.find(L"</text:bookmark-ref>", b);
		const size_t gt = content.find(L'>', b);
		if (e == std::wstring::npos || gt == std::wstring::npos || e < r)
			return L"";
		return content.substr(b, gt - b + 1);
	}

	bool has(const std::wstring& tag, const std::wstring& attr)
	{
		return tag.find(attr) != std::wstring::npos;
	}
}

// Bookmarks "target", "refFigure" and "pTarget"; fields:
//   ONE   "REF target \h"       THREE "REF pTarget \h"     FIVE "REF target \h \n"
//   TWO   "REF refFigure \h"    FOUR  " REF target \h "    SIX  "REF target \h \p"
// FIVE and SIX are the instructions the ODT reader writes for reference-format number and direction.
TEST(DocxToOdt, RefFieldArgument)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/ref_field_argument.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";

	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_FALSE(content.empty()) << "content.xml is missing";
	EXPECT_TRUE(is_well_formed(content));

	const std::wstring one = bookmark_ref_tag(content, L"ONE");
	EXPECT_TRUE(has(one, L"text:ref-name=\"target\"")) << one;
	EXPECT_TRUE(has(one, L"text:reference-format=\"text\"")) << one;

	// The first letter of the name is no switch: "r" is not \r (number), "p" is not \p (direction).
	const std::wstring two = bookmark_ref_tag(content, L"TWO");
	EXPECT_TRUE(has(two, L"text:ref-name=\"refFigure\"")) << two;
	EXPECT_TRUE(has(two, L"text:reference-format=\"text\"")) << two;

	const std::wstring three = bookmark_ref_tag(content, L"THREE");
	EXPECT_TRUE(has(three, L"text:ref-name=\"pTarget\"")) << three;
	EXPECT_TRUE(has(three, L"text:reference-format=\"text\"")) << three;

	const std::wstring four = bookmark_ref_tag(content, L"FOUR");
	EXPECT_TRUE(has(four, L"text:ref-name=\"target\"")) << four;
	EXPECT_TRUE(has(four, L"text:reference-format=\"text\"")) << four;

	const std::wstring five = bookmark_ref_tag(content, L"FIVE");
	EXPECT_TRUE(has(five, L"text:ref-name=\"target\"")) << five;
	EXPECT_TRUE(has(five, L"text:reference-format=\"number\"")) << five;

	const std::wstring six = bookmark_ref_tag(content, L"SIX");
	EXPECT_TRUE(has(six, L"text:ref-name=\"target\"")) << six;
	EXPECT_TRUE(has(six, L"text:reference-format=\"direction\"")) << six;
}
