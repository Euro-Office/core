// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// ODT -> DOCX: the field of an index (TOC, INDEX) begins in the first paragraph of the index, as Word writes
// it, and ends in its last one. A paragraph of its own for the begin or the end is an empty line before or
// after the entries, and each save of the document as ODT kept it as one more empty paragraph. An index
// with no entries keeps its begin and end in paragraphs of their own.

#include "gtest/gtest.h"

#include "common.h"

#include <string>
#include <vector>

namespace
{
	// the w:p elements of the document, in order (the fixture has no nested paragraphs)
	std::vector<std::wstring> paragraphs(const std::wstring& xml)
	{
		std::vector<std::wstring> result;
		for (size_t pos = xml.find(L"<w:p"); pos != std::wstring::npos; pos = xml.find(L"<w:p", pos + 1))
		{
			const wchar_t next = pos + 4 < xml.size() ? xml[pos + 4] : L'\0';
			if (next != L'>' && next != L' ' && next != L'/')
				continue; // w:pPr, w:pStyle, ...
			const size_t end = xml.find(L"</w:p>", pos);
			const size_t close = xml.find(L'>', pos);
			if (close != std::wstring::npos && xml[close - 1] == L'/')
				result.push_back(xml.substr(pos, close + 1 - pos));
			else if (end != std::wstring::npos)
				result.push_back(xml.substr(pos, end + 6 - pos));
		}
		return result;
	}

	bool has_text(const std::wstring& paragraph)
	{
		return paragraph.find(L"<w:t>") != std::wstring::npos || paragraph.find(L"<w:t ") != std::wstring::npos;
	}

	// how often `what` occurs in `xml`
	size_t count(const std::wstring& xml, const std::wstring& what)
	{
		size_t n = 0;
		for (size_t pos = xml.find(what); pos != std::wstring::npos; pos = xml.find(what, pos + 1))
			n++;
		return n;
	}

	// the paragraph with a w:t of exactly `text`
	std::wstring paragraph_with(const std::vector<std::wstring>& paras, const std::wstring& text)
	{
		for (const std::wstring& p : paras)
			if (p.find(L">" + text + L"</w:t>") != std::wstring::npos)
				return p;
		return L"";
	}
}

TEST(OdtToDocxIndexField, BeginsAndEndsInEntryParagraphs)
{
	const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/index_field_paragraph.odt");
	ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";
	const std::wstring document = read_part(dir, L"word/document.xml");
	ASSERT_FALSE(document.empty()) << "word/document.xml is missing";
	EXPECT_TRUE(is_well_formed(document));

	const std::wstring begin = L"w:fldCharType=\"begin\"";
	const std::wstring end = L"w:fldCharType=\"end\"";
	const std::vector<std::wstring> paras = paragraphs(document);

	size_t begins = 0, ends = 0;
	for (const std::wstring& p : paras)
	{
		if (p.find(L"w:fldChar") == std::wstring::npos)
			continue;
		EXPECT_TRUE(has_text(p)) << "a paragraph with nothing but field characters: " << std::string(p.begin(), p.end());
		begins += p.find(begin) != std::wstring::npos;
		ends += p.find(end) != std::wstring::npos;
	}
	EXPECT_EQ(begins, 2u);
	EXPECT_EQ(ends, 2u);
	// title, 3 + 1 entries and 4 other paragraphs; no paragraph for a field begin or end
	EXPECT_EQ(paras.size(), 9u);

	const std::wstring first = paragraph_with(paras, L"First entry");
	ASSERT_FALSE(first.empty());
	EXPECT_NE(first.find(L" TOC"), std::wstring::npos);
	EXPECT_LT(first.find(begin), first.find(L">First entry<"));
	EXPECT_EQ(first.find(end), std::wstring::npos);

	EXPECT_EQ(paragraph_with(paras, L"Second entry").find(L"w:fldChar"), std::wstring::npos);

	const std::wstring last = paragraph_with(paras, L"Third entry");
	ASSERT_FALSE(last.empty());
	EXPECT_EQ(last.find(begin), std::wstring::npos);
	EXPECT_GT(last.find(end), last.find(L">Third entry<"));

	// an index with one entry: begin and end in the same paragraph
	const std::wstring only = paragraph_with(paras, L"Only entry, 1");
	ASSERT_FALSE(only.empty());
	EXPECT_NE(only.find(L" INDEX"), std::wstring::npos);
	EXPECT_LT(only.find(begin), only.find(L">Only entry, 1<"));
	EXPECT_GT(only.find(end), only.find(L">Only entry, 1<"));
}

TEST(OdtToDocxIndexField, EmptyIndexKeepsItsFieldBalanced)
{
	const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/index_field_empty.odt");
	ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";
	const std::wstring document = read_part(dir, L"word/document.xml");
	ASSERT_FALSE(document.empty()) << "word/document.xml is missing";
	EXPECT_TRUE(is_well_formed(document));

	const std::wstring begin = L"w:fldCharType=\"begin\"";
	const std::wstring separate = L"w:fldCharType=\"separate\"";
	const std::wstring end = L"w:fldCharType=\"end\"";

	// a table of contents with no entries: its field begins and ends between the paragraphs around it
	const size_t before = document.find(L">Before contents<");
	const size_t between = document.find(L">Between indexes<");
	ASSERT_NE(before, std::wstring::npos);
	ASSERT_NE(between, std::wstring::npos);
	ASSERT_LT(before, between);
	const std::wstring toc = document.substr(before, between - before);
	EXPECT_EQ(count(toc, begin), 1u);
	EXPECT_EQ(count(toc, separate), 1u);
	EXPECT_EQ(count(toc, end), 1u);
	EXPECT_NE(toc.find(L" TOC"), std::wstring::npos);
	EXPECT_LT(toc.find(begin), toc.find(end));

	// the index after it still takes the begin and the end of its field in its one entry
	const std::wstring only = paragraph_with(paragraphs(document), L"Only entry, 1");
	ASSERT_FALSE(only.empty());
	EXPECT_NE(only.find(L" INDEX"), std::wstring::npos);
	EXPECT_LT(only.find(begin), only.find(L">Only entry, 1<"));
	EXPECT_GT(only.find(end), only.find(L">Only entry, 1<"));
	EXPECT_EQ(count(document, begin), 2u);
	EXPECT_EQ(count(document, end), 2u);
}

// An index can hold another index: an entry of a table of contents with a text box that holds an alphabetical
// index. The inner index ended the state of the outer one, so the outer index lost the end of its sdt, which
// left document.xml malformed, and everything after it was lost on open.
TEST(OdtToDocxIndexField, NestedIndexKeepsTheOuterIndex)
{
	const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/index_field_nested.odt");
	ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";
	const std::wstring document = read_part(dir, L"word/document.xml");
	ASSERT_FALSE(document.empty()) << "word/document.xml is missing";
	EXPECT_TRUE(is_well_formed(document));

	// the table of contents is one sdt; the alphabetical index has none
	EXPECT_EQ(count(document, L"<w:sdt>"), 1u);
	EXPECT_EQ(count(document, L"</w:sdt>"), 1u);
	EXPECT_EQ(count(document, L"<w:sdtContent>"), 1u);
	EXPECT_EQ(count(document, L"</w:sdtContent>"), 1u);
	// one field per index, each begun and ended
	EXPECT_EQ(count(document, L"w:fldCharType=\"begin\""), 2u);
	EXPECT_EQ(count(document, L"w:fldCharType=\"end\""), 2u);

	const size_t toc = document.find(L" TOC");
	const size_t inner = document.find(L">Inner entry, 3<");
	const size_t last = document.find(L">Entry three 3<");
	const size_t sdtEnd = document.find(L"</w:sdt>");
	const size_t heading = document.find(L">Heading after<");
	const size_t after = document.find(L">After the index<");
	ASSERT_NE(toc, std::wstring::npos);
	ASSERT_NE(inner, std::wstring::npos);
	ASSERT_NE(last, std::wstring::npos);
	ASSERT_NE(sdtEnd, std::wstring::npos);
	ASSERT_NE(heading, std::wstring::npos) << "the text after the index is lost";
	ASSERT_NE(after, std::wstring::npos) << "the text after the index is lost";
	EXPECT_NE(document.find(L" INDEX"), std::wstring::npos);
	EXPECT_LT(toc, inner);
	EXPECT_LT(inner, last);
	EXPECT_LT(last, sdtEnd);
	EXPECT_LT(sdtEnd, heading);
	EXPECT_LT(heading, after);

	// the outer entry goes on after the text box, and each field ends in its own index: the alphabetical
	// index's in its entry, the table of contents' in its last entry, inside the sdt
	const size_t tail = document.find(L"> 2</w:t>");
	const size_t firstEnd = document.find(L"w:fldCharType=\"end\"");
	const size_t lastEnd = document.rfind(L"w:fldCharType=\"end\"");
	ASSERT_NE(tail, std::wstring::npos) << "the text of the outer entry after the text box is lost";
	EXPECT_LT(inner, tail);
	EXPECT_LT(tail, last);
	EXPECT_LT(inner, firstEnd);
	EXPECT_LT(firstEnd, tail);
	EXPECT_LT(last, lastEnd);
	EXPECT_LT(lastEnd, sdtEnd);
}

// Three indexes, each in a text box of an entry of the one around it: an illustration index, a table of
// contents in it and another table of contents in that one. Each index writes its own sdt and field and
// closes both after its own entries, and an inner index starts from its own source only: the caption
// sequence of the illustration index is not a part of the tables of contents.
TEST(OdtToDocxIndexField, NestedIndexesCloseTheirOwnSdt)
{
	const std::wstring dir = convert_odf_to_ooxml_dir(L"ExampleFiles/index_field_nested_toc.odt");
	ASSERT_FALSE(dir.empty()) << "ODT -> DOCX conversion failed";
	const std::wstring document = read_part(dir, L"word/document.xml");
	ASSERT_FALSE(document.empty()) << "word/document.xml is missing";
	EXPECT_TRUE(is_well_formed(document));

	const std::wstring end = L"w:fldCharType=\"end\"";
	EXPECT_EQ(count(document, L"<w:sdt>"), 3u);
	EXPECT_EQ(count(document, L"</w:sdt>"), 3u);
	EXPECT_EQ(count(document, L"<w:sdtContent>"), 3u);
	EXPECT_EQ(count(document, L"</w:sdtContent>"), 3u);
	EXPECT_EQ(count(document, L"w:fldCharType=\"begin\""), 3u);
	EXPECT_EQ(count(document, end), 3u);
	EXPECT_EQ(count(document, L" TOC"), 3u);
	// only the field of the illustration index names its caption sequence
	EXPECT_EQ(count(document, L"Sketch"), 1u);

	const size_t outerOne = document.find(L">Outer one 1<");
	const size_t middleOne = document.find(L">Middle one 1<");
	const size_t innerOne = document.find(L">Inner one 1<");
	const size_t middleTail = document.find(L"> middle tail</w:t>");
	const size_t middleThree = document.find(L">Middle three 3<");
	const size_t outerTail = document.find(L"> outer tail</w:t>");
	const size_t outerThree = document.find(L">Outer three 3<");
	const size_t heading = document.find(L">Heading after<");
	const size_t after = document.find(L">After the index<");
	for (const size_t pos : {outerOne, middleOne, innerOne, middleTail, middleThree, outerTail, outerThree})
		ASSERT_NE(pos, std::wstring::npos) << "an entry or the text after a text box is lost";
	ASSERT_NE(heading, std::wstring::npos) << "the text after the index is lost";
	ASSERT_NE(after, std::wstring::npos) << "the text after the index is lost";

	EXPECT_LT(document.find(L"Sketch"), outerOne);
	EXPECT_LT(outerOne, middleOne);
	EXPECT_LT(middleOne, middleTail);
	EXPECT_LT(middleTail, middleThree);
	EXPECT_LT(middleThree, outerTail);
	EXPECT_LT(outerTail, outerThree);
	EXPECT_LT(outerThree, heading);
	EXPECT_LT(heading, after);
	// the text box of the inner index is a text box in a text box: it may be written after the middle one,
	// but within the outer entry that holds them
	EXPECT_LT(middleOne, innerOne);
	EXPECT_LT(innerOne, outerThree);

	// each index ends its field and then its sdt after its last entry, before the text that follows it
	const struct { size_t last; size_t next; const char* name; } indexes[] = {
		{innerOne, outerThree, "inner"}, {middleThree, outerTail, "middle"}, {outerThree, heading, "outer"}};
	for (const auto& index : indexes)
	{
		const size_t fieldEnd = document.find(end, index.last);
		const size_t sdtEnd = document.find(L"</w:sdt>", index.last);
		EXPECT_LT(fieldEnd, sdtEnd) << index.name;
		EXPECT_LT(sdtEnd, index.next) << index.name;
	}
}
