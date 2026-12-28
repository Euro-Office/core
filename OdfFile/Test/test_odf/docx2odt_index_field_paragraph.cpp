// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: an index field (TOC) whose begin or end stands in a paragraph of its own adds no empty
// paragraph before or after the index, and the first entry of an index whose field begins in the same
// paragraph (Word's form, with or without links) is inside the index. Also for indexes in an endnote, a
// text box and a table cell.

#include "gtest/gtest.h"

#include "common.h"

#include <string>
#include <vector>

namespace
{
	// the text:p and text:h elements of `xml` with their text (the fixture has no nested paragraphs)
	std::vector<std::wstring> paragraph_texts(const std::wstring& xml)
	{
		std::vector<std::wstring> result;
		for (size_t pos = xml.find(L"<text:"); pos != std::wstring::npos; pos = xml.find(L"<text:", pos + 1))
		{
			const bool is_p = xml.compare(pos, 7, L"<text:p") == 0;
			const bool is_h = xml.compare(pos, 7, L"<text:h") == 0;
			const wchar_t next = pos + 7 < xml.size() ? xml[pos + 7] : L'\0';
			if ((!is_p && !is_h) || (next != L'>' && next != L' ' && next != L'/'))
				continue;
			const size_t close = xml.find(L'>', pos);
			if (close == std::wstring::npos)
				break;
			if (xml[close - 1] == L'/')
			{
				result.push_back(L"");
				continue;
			}
			const size_t end = xml.find(is_p ? L"</text:p>" : L"</text:h>", close);
			if (end == std::wstring::npos)
				break;
			std::wstring text;
			bool in_tag = false;
			for (size_t i = close + 1; i < end; i++)
			{
				if (xml[i] == L'<') in_tag = true;
				else if (xml[i] == L'>') in_tag = false;
				else if (!in_tag) text += xml[i];
			}
			result.push_back(text);
			pos = end;
		}
		return result;
	}

	// the position of the start tag of the text:p that holds `text`, or npos
	size_t paragraph_start(const std::wstring& xml, size_t text)
	{
		for (size_t pos = xml.rfind(L"<text:p", text); pos != std::wstring::npos && pos > 0; pos = xml.rfind(L"<text:p", pos - 1))
		{
			const wchar_t next = pos + 7 < xml.size() ? xml[pos + 7] : L'\0';
			if (next == L'>' || next == L' ')
				return pos;
		}
		return std::wstring::npos;
	}

	// the text:index-body elements of `xml`
	std::vector<std::wstring> index_bodies(const std::wstring& xml)
	{
		std::vector<std::wstring> result;
		for (size_t pos = xml.find(L"<text:index-body"); pos != std::wstring::npos; pos = xml.find(L"<text:index-body", pos + 1))
		{
			const size_t end = xml.find(L"</text:index-body>", pos);
			if (end == std::wstring::npos)
				break;
			result.push_back(xml.substr(pos, end - pos));
		}
		return result;
	}
}

TEST(DocxToOdtIndexField, NoEmptyParagraphAroundIndexes)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/index_field_paragraph.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_FALSE(content.empty()) << "content.xml is missing";
	EXPECT_TRUE(is_well_formed(content));

	const size_t body = content.find(L"<office:text");
	ASSERT_NE(body, std::wstring::npos);

	// A: Word's form with links, B: Word's form without links, C: begin and end in paragraphs of their own
	std::vector<std::wstring> indexes;
	for (size_t pos = content.find(L"<text:index-body", body); pos != std::wstring::npos;
		 pos = content.find(L"<text:index-body", pos + 1))
	{
		const size_t end = content.find(L"</text:index-body>", pos);
		ASSERT_NE(end, std::wstring::npos);
		indexes.push_back(content.substr(pos, end - pos));
	}
	ASSERT_EQ(indexes.size(), 3u);
	const std::vector<std::vector<std::wstring>> entries = {
		{L"A1 entry1", L"A2 entry1"}, {L"B1 entry1", L"B2 entry1"}, {L"C1 entry1", L"C2 entry1"}};
	for (size_t i = 0; i < indexes.size(); i++)
		EXPECT_EQ(paragraph_texts(indexes[i]), entries[i]) << "index " << i;

	const std::vector<std::wstring> all = paragraph_texts(content.substr(body));
	const std::vector<std::wstring> expected = {L"Before A", L"A1 entry1", L"A2 entry1", L"Before B", L"B1 entry1",
		L"B2 entry1", L"Before C", L"C1 entry1", L"C2 entry1", L"After C", L"Heading text"};
	EXPECT_EQ(all, expected);
}

TEST(DocxToOdtIndexField, NoEmptyParagraphAroundIndexesInContainers)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/index_field_containers.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_FALSE(content.empty()) << "content.xml is missing";
	EXPECT_TRUE(is_well_formed(content));

	// N: in an endnote, Word's form without links; X: in a text box, Word's form with links;
	// T: in a table cell, begin and end in paragraphs of their own
	const std::vector<std::pair<std::wstring, std::wstring>> containers = {{L"Note", L"N"}, {L"Box", L"X"}, {L"Cell", L"T"}};
	for (size_t i = 0; i < containers.size(); i++)
	{
		const std::wstring& name = containers[i].first;
		const std::wstring& id = containers[i].second;
		const size_t before = content.find(name + L" before");
		ASSERT_NE(before, std::wstring::npos) << name;
		const size_t start = paragraph_start(content, before);
		ASSERT_NE(start, std::wstring::npos) << name;
		const size_t after = content.find(name + L" after", before);
		ASSERT_NE(after, std::wstring::npos) << name;
		const size_t end = content.find(L"</text:p>", after);
		ASSERT_NE(end, std::wstring::npos) << name;
		const std::wstring part = content.substr(start, end + 9 - start);

		const std::vector<std::wstring> indexes = index_bodies(part);
		ASSERT_EQ(indexes.size(), 1u) << name;
		const std::vector<std::wstring> entries = {id + L"1 entry1", id + L"2 entry1"};
		EXPECT_EQ(paragraph_texts(indexes[0]), entries) << name;

		const std::vector<std::wstring> expected = {name + L" before", id + L"1 entry1", id + L"2 entry1", name + L" after"};
		EXPECT_EQ(paragraph_texts(part), expected) << name;
	}
}
