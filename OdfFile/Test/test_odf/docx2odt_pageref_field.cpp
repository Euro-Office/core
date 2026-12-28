// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: PAGEREF fields become bookmark references that show the page, except inside a table of contents.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// The start tag of the text:bookmark-ref that contains `text`, or an empty string if `text` is not inside one.
	std::wstring enclosing_bookmark_ref(const std::wstring& content, const std::wstring& text)
	{
		const size_t pos = content.find(L">" + text + L"<");
		if (pos == std::wstring::npos)
			return std::wstring();
		const size_t start = content.rfind(L"<text:bookmark-ref ", pos);
		if (start == std::wstring::npos)
			return std::wstring();
		const size_t close = content.find(L"</text:bookmark-ref>", start);
		if (close == std::wstring::npos || close < pos)
			return std::wstring();
		const size_t end = content.find(L">", start);
		return content.substr(start, end - start + 1);
	}
}

// " PAGEREF target \h " (Word), "PAGEREF target \h" (as the ODT reader writes it) and a simple field.
TEST(DocxToOdt, PageRefFieldIsPageReference)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/pageref_field.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";

	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_FALSE(content.empty()) << "content.xml is missing";
	EXPECT_TRUE(is_well_formed(content));

	for (const wchar_t* text : {L"ONE", L"TWO", L"THREE"})
	{
		const std::wstring ref = enclosing_bookmark_ref(content, text);
		EXPECT_NE(ref.find(L"text:reference-format=\"page\""), std::wstring::npos) << text << ": " << ref;
		EXPECT_NE(ref.find(L"text:ref-name=\"target\""), std::wstring::npos) << text << ": " << ref;
	}
}

// " PAGEREF target \p \h " shows "above" or "below".
TEST(DocxToOdt, PageRefFieldDirection)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/pageref_field.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";

	const std::wstring content = read_part(dir, L"content.xml");
	const std::wstring ref = enclosing_bookmark_ref(content, L"FOUR");
	EXPECT_NE(ref.find(L"text:reference-format=\"direction\""), std::wstring::npos) << ref;
	EXPECT_NE(ref.find(L"text:ref-name=\"target\""), std::wstring::npos) << ref;
}

// The page number of a table of contents entry (a PAGEREF inside the TOC field) stays text.
TEST(DocxToOdt, PageRefFieldInTocStaysText)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/pageref_field.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";

	const std::wstring content = read_part(dir, L"content.xml");
	EXPECT_NE(content.find(L">FIVE<"), std::wstring::npos);
	EXPECT_EQ(enclosing_bookmark_ref(content, L"FIVE"), std::wstring());
	EXPECT_NE(content.find(L">AFTER<"), std::wstring::npos);
}
