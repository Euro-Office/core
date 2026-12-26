// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: one tracked insertion over three paragraphs, written as three w:ins with the same
// w:id (one per paragraph), must not repeat the xml:id of its text:changed-region. Each piece gets
// a region under an id of its own, and its change-start and change-end name that region.

#include "gtest/gtest.h"

#include "common.h"

#include <set>
#include <string>
#include <vector>

namespace
{
	// Values of the given attribute on every element that starts with the given tag, in document order.
	std::vector<std::wstring> attribute_values(const std::wstring& xml, const std::wstring& tag,
	                                           const std::wstring& attr)
	{
		std::vector<std::wstring> values;
		const std::wstring needle = attr + L"=\"";
		for (size_t pos = xml.find(tag); pos != std::wstring::npos; pos = xml.find(tag, pos + 1))
		{
			const size_t end = xml.find(L'>', pos);
			const size_t value = xml.find(needle, pos);
			if (end == std::wstring::npos || value == std::wstring::npos || value > end)
				continue;
			const size_t begin = value + needle.size();
			values.push_back(xml.substr(begin, xml.find(L'"', begin) - begin));
		}
		return values;
	}

	// The text:changed-region element with the given xml:id, or an empty string.
	std::wstring region(const std::wstring& xml, const std::wstring& id)
	{
		const size_t start = xml.find(L"<text:changed-region xml:id=\"" + id + L"\"");
		if (start == std::wstring::npos)
			return L"";
		const std::wstring close = L"</text:changed-region>";
		const size_t end = xml.find(close, start);
		return end == std::wstring::npos ? L"" : xml.substr(start, end + close.size() - start);
	}

	// The body text between the change-start and the change-end of the given id, or an empty string.
	std::wstring marked(const std::wstring& xml, const std::wstring& id)
	{
		const std::wstring start = L"<text:change-start text:change-id=\"" + id + L"\"/>";
		const size_t begin = xml.find(start);
		if (begin == std::wstring::npos)
			return L"";
		const size_t end = xml.find(L"<text:change-end text:change-id=\"" + id + L"\"/>", begin);
		return end == std::wstring::npos ? L"" : xml.substr(begin + start.size(), end - begin - start.size());
	}

	class DocxToOdtInsertionSameId : public ::testing::Test
	{
	protected:
		static void SetUpTestSuite()
		{
			const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/insertion_same_id_paragraphs.docx");
			if (!dir.empty())
				content = read_part(dir, L"content.xml");
		}
		static std::wstring content;
	};
	std::wstring DocxToOdtInsertionSameId::content;
}

TEST_F(DocxToOdtInsertionSameId, RegionIdsAreUnique)
{
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(content));

	const std::vector<std::wstring> ids = attribute_values(content, L"<text:changed-region", L"xml:id");
	// three pieces of the insertion, the deletion and the other insertion
	ASSERT_EQ(ids.size(), 5u);
	EXPECT_EQ(std::set<std::wstring>(ids.begin(), ids.end()).size(), ids.size());
	EXPECT_EQ(ids[0], L"ct3");
	// changes whose id is not repeated keep it
	EXPECT_FALSE(region(content, L"ct5").empty());
	EXPECT_FALSE(region(content, L"ct7").empty());
}

TEST_F(DocxToOdtInsertionSameId, MarksNameTheirInsertionRegion)
{
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";

	const std::vector<std::wstring> starts = attribute_values(content, L"<text:change-start", L"text:change-id");
	const std::vector<std::wstring> ends = attribute_values(content, L"<text:change-end", L"text:change-id");
	ASSERT_EQ(starts.size(), 4u);
	EXPECT_EQ(ends, starts);
	EXPECT_EQ(std::set<std::wstring>(starts.begin(), starts.end()).size(), starts.size());
	for (const std::wstring& id : starts)
	{
		const std::wstring insertion = region(content, id);
		EXPECT_NE(insertion.find(L"<text:insertion"), std::wstring::npos) << id;
	}
	EXPECT_EQ(attribute_values(content, L"<text:change ", L"text:change-id"), (std::vector<std::wstring>{L"ct5"}));
}

TEST_F(DocxToOdtInsertionSameId, EachPieceMarksItsOwnText)
{
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";

	const std::vector<std::wstring> starts = attribute_values(content, L"<text:change-start", L"text:change-id");
	ASSERT_EQ(starts.size(), 4u);
	const std::vector<std::wstring> texts = {L"Inserted one.", L"Inserted two.", L"Inserted three.", L"Other."};
	for (size_t i = 0; i < texts.size(); ++i)
	{
		const std::wstring piece = marked(content, starts[i]);
		EXPECT_NE(piece.find(texts[i]), std::wstring::npos) << starts[i];
		for (size_t j = 0; j < texts.size(); ++j)
		{
			if (j != i)
				EXPECT_EQ(piece.find(texts[j]), std::wstring::npos) << starts[i];
		}
	}
}
