// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: tracked changes whose w:id is reused must not repeat the xml:id of a
// text:changed-region. The fixture has a deletion id reused in a second paragraph (5), an insertion
// and a deletion with one id (9), and an insertion inside a hyperlink inside an insertion with the
// same id (11). Each change gets a region under an id of its own, and its marks name that region.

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

	class DocxToOdtChangeSameId : public ::testing::Test
	{
	protected:
		static void SetUpTestSuite()
		{
			const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/change_same_id.docx");
			if (!dir.empty())
				content = read_part(dir, L"content.xml");
		}
		static std::wstring content;
	};
	std::wstring DocxToOdtChangeSameId::content;
}

TEST_F(DocxToOdtChangeSameId, RegionIdsAreUnique)
{
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(content));

	const std::vector<std::wstring> ids = attribute_values(content, L"<text:changed-region", L"xml:id");
	// two deletions with id 5, an insertion and a deletion with id 9, two nested insertions with id 11
	ASSERT_EQ(ids.size(), 6u);
	EXPECT_EQ(std::set<std::wstring>(ids.begin(), ids.end()).size(), ids.size());
	// the first change with an id keeps it
	EXPECT_FALSE(region(content, L"ct5").empty());
	EXPECT_FALSE(region(content, L"ct9").empty());
	EXPECT_FALSE(region(content, L"ct11").empty());
}

TEST_F(DocxToOdtChangeSameId, EachDeletionHasItsOwnRegion)
{
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";

	const std::vector<std::wstring> changes = attribute_values(content, L"<text:change ", L"text:change-id");
	ASSERT_EQ(changes.size(), 3u);
	EXPECT_EQ(std::set<std::wstring>(changes.begin(), changes.end()).size(), changes.size());
	const std::vector<std::wstring> texts = {L"gone one", L"gone two", L"old"};
	for (size_t i = 0; i < texts.size(); ++i)
	{
		const std::wstring deletion = region(content, changes[i]);
		EXPECT_NE(deletion.find(L"<text:deletion"), std::wstring::npos) << changes[i];
		EXPECT_NE(deletion.find(texts[i]), std::wstring::npos) << changes[i];
	}
}

TEST_F(DocxToOdtChangeSameId, InsertionAndDeletionWithOneIdDiffer)
{
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";

	const std::vector<std::wstring> starts = attribute_values(content, L"<text:change-start", L"text:change-id");
	const std::vector<std::wstring> changes = attribute_values(content, L"<text:change ", L"text:change-id");
	ASSERT_EQ(starts.size(), 3u);
	ASSERT_EQ(changes.size(), 3u);
	EXPECT_EQ(starts[0], L"ct9");
	EXPECT_NE(changes[2], starts[0]);
	EXPECT_NE(region(content, starts[0]).find(L"<text:insertion"), std::wstring::npos);
	EXPECT_NE(marked(content, starts[0]).find(L"New."), std::wstring::npos);
}

TEST_F(DocxToOdtChangeSameId, NestedInsertionEndsFirst)
{
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";

	const std::vector<std::wstring> starts = attribute_values(content, L"<text:change-start", L"text:change-id");
	const std::vector<std::wstring> ends = attribute_values(content, L"<text:change-end", L"text:change-id");
	ASSERT_EQ(starts.size(), 3u);
	EXPECT_EQ(starts[1], L"ct11");
	EXPECT_NE(starts[2], starts[1]);
	// the inner insertion ends before the outer one
	EXPECT_EQ(ends, (std::vector<std::wstring>{starts[0], starts[2], starts[1]}));
	for (size_t i = 1; i < starts.size(); ++i)
		EXPECT_NE(region(content, starts[i]).find(L"<text:insertion"), std::wstring::npos) << starts[i];

	const std::wstring outer = marked(content, starts[1]);
	EXPECT_NE(outer.find(L"Outer "), std::wstring::npos);
	EXPECT_NE(outer.find(L"Link"), std::wstring::npos);
	EXPECT_NE(outer.find(L" tail"), std::wstring::npos);
	const std::wstring inner = marked(content, starts[2]);
	EXPECT_NE(inner.find(L"Link"), std::wstring::npos);
	EXPECT_EQ(inner.find(L"Outer "), std::wstring::npos);
	EXPECT_EQ(inner.find(L" tail"), std::wstring::npos);
}
