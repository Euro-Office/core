// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: document information fields (TITLE, SUBJECT, FILENAME, AUTHOR, USERNAME, USERINITIALS) become the
// matching ODF fields instead of plain text.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	const wchar_t* fixture = L"ExampleFiles/docinfo_fields.docx";

	std::wstring strip_tags(const std::wstring& xml)
	{
		std::wstring text;
		bool in_tag = false;
		for (size_t i = 0; i < xml.size(); ++i)
		{
			if (xml[i] == L'<')
				in_tag = true;
			else if (xml[i] == L'>')
				in_tag = false;
			else if (!in_tag)
				text += xml[i];
		}
		return text;
	}

	// XML of the paragraph that holds `marker` (empty if not found).
	std::wstring paragraph_xml(const std::wstring& content, const std::wstring& marker)
	{
		const size_t at = content.find(marker);
		if (at == std::wstring::npos)
			return L"";
		// The last "<text:p " or "<text:p>" before the marker, not "<text:page..." or "<text:placeholder...".
		const size_t open_attrs = content.rfind(L"<text:p ", at);
		const size_t open_plain = content.rfind(L"<text:p>", at);
		size_t start = open_attrs;
		if (start == std::wstring::npos || (open_plain != std::wstring::npos && open_plain > start))
			start = open_plain;
		const size_t end = content.find(L"</text:p>", at);
		if (start == std::wstring::npos || end == std::wstring::npos)
			return L"";
		return content.substr(start, end - start);
	}

	// Start tag of the first `element` in `xml` (empty if there is none).
	std::wstring start_tag(const std::wstring& xml, const std::wstring& element)
	{
		size_t at = xml.find(L"<" + element);
		while (at != std::wstring::npos)
		{
			const wchar_t next = at + element.size() + 1 < xml.size() ? xml[at + element.size() + 1] : L'\0';
			if (next == L' ' || next == L'>' || next == L'/')
				return xml.substr(at, xml.find(L'>', at) - at + 1);
			at = xml.find(L"<" + element, at + 1);
		}
		return L"";
	}

	// XML inside the first `element` in `xml`.
	std::wstring element_xml(const std::wstring& xml, const std::wstring& element)
	{
		const std::wstring tag = start_tag(xml, element);
		if (tag.empty())
			return L"";
		const size_t from = xml.find(tag) + tag.size();
		const size_t to = xml.find(L"</" + element + L">", from);
		if (to == std::wstring::npos)
			return L"";
		return xml.substr(from, to - from);
	}

	// These fields hold text only: LibreOffice and the ODT reader take no child elements from them.
	std::wstring element_text(const std::wstring& xml, const std::wstring& element)
	{
		const std::wstring inner = element_xml(xml, element);
		EXPECT_EQ(inner.find(L'<'), std::wstring::npos) << "child element in " << std::string(element.begin(), element.end());
		return inner;
	}

	std::wstring converted_content()
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(fixture);
		if (dir.empty())
			return L"";
		return read_part(dir, L"content.xml");
	}
}

// { TITLE \* MERGEFORMAT } -> text:title, not fixed: the title comes from the document's metadata.
TEST(DocxToOdt, DocInfoFieldTitle)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(content));
	const std::wstring p = paragraph_xml(content, L"TAILTITLE ");
	EXPECT_EQ(start_tag(p, L"text:title"), L"<text:title>");
	EXPECT_EQ(element_text(p, L"text:title"), L"Doc Title");
	EXPECT_EQ(strip_tags(p), L"Field Doc Title TAILTITLE end.");
}

// { TITLE "New Title" } sets a title of its own: the field is fixed.
TEST(DocxToOdt, DocInfoFieldTitleWithValueIsFixed)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILTITLESET");
	EXPECT_EQ(start_tag(p, L"text:title"), L"<text:title text:fixed=\"true\">");
	EXPECT_EQ(element_text(p, L"text:title"), L"New Title");
}

TEST(DocxToOdt, DocInfoFieldSubject)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILSUBJECT");
	EXPECT_EQ(start_tag(p, L"text:subject"), L"<text:subject>");
	EXPECT_EQ(element_text(p, L"text:subject"), L"Doc Subject");
}

// FILENAME shows the name with extension, FILENAME \p the full path (ODF's default display is the full path).
TEST(DocxToOdt, DocInfoFieldFileName)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring name = paragraph_xml(content, L"TAILFILE ");
	EXPECT_EQ(start_tag(name, L"text:file-name"), L"<text:file-name text:display=\"name-and-extension\">");
	EXPECT_EQ(element_text(name, L"text:file-name"), L"report.docx");
	const std::wstring path = paragraph_xml(content, L"TAILFILEPATH");
	EXPECT_EQ(start_tag(path, L"text:file-name"), L"<text:file-name text:display=\"full\">");
	EXPECT_EQ(element_text(path, L"text:file-name"), L"C:\\docs\\report.docx");
}

// AUTHOR, USERNAME and USERINITIALS keep the text they show: Word updates them only on request.
TEST(DocxToOdt, DocInfoFieldAuthorsAreFixed)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring author = paragraph_xml(content, L"TAILAUTHOR");
	EXPECT_EQ(start_tag(author, L"text:author-name"), L"<text:author-name text:fixed=\"true\">");
	EXPECT_EQ(element_text(author, L"text:author-name"), L"Jane Roe");
	const std::wstring user = paragraph_xml(content, L"TAILUSER");
	EXPECT_EQ(start_tag(user, L"text:author-name"), L"<text:author-name text:fixed=\"true\">");
	EXPECT_EQ(element_text(user, L"text:author-name"), L"John Doe");
	const std::wstring initials = paragraph_xml(content, L"TAILINITIALS");
	EXPECT_EQ(start_tag(initials, L"text:author-initials"), L"<text:author-initials text:fixed=\"true\">");
	EXPECT_EQ(element_text(initials, L"text:author-initials"), L"JR");
}

// Field names are not case-sensitive in Word.
TEST(DocxToOdt, DocInfoFieldNameInLowerCase)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILLOWER");
	EXPECT_EQ(element_text(p, L"text:title"), L"Doc Title");
}

// A formatted result: the style goes on a span around the field, the field itself holds the text.
TEST(DocxToOdt, DocInfoFieldStyleOnSpanAroundField)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILBOLD");
	EXPECT_EQ(element_text(p, L"text:title"), L"Bold Title");
	const size_t field = p.find(L"<text:title>");
	ASSERT_NE(field, std::wstring::npos);
	const size_t span = p.rfind(L"<text:span text:style-name=\"", field);
	ASSERT_NE(span, std::wstring::npos);
	EXPECT_EQ(p.find(L'>', span) + 1, field) << "no styled span right around text:title";
	EXPECT_EQ(p.find(L"</text:title></text:span>"), field + std::wstring(L"<text:title>Bold Title").size());
}

// { TITLE "" } sets no title of its own: the field is not fixed.
TEST(DocxToOdt, DocInfoFieldTitleWithEmptyValueIsNotFixed)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILTITLEEMPTY");
	EXPECT_EQ(start_tag(p, L"text:title"), L"<text:title>");
	EXPECT_EQ(element_text(p, L"text:title"), L"Doc Title");
}

// A line break in the result can't go into the field: the result stays as it is, without the field.
TEST(DocxToOdt, DocInfoFieldWithLineBreakKeepsResult)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILBREAK");
	EXPECT_EQ(start_tag(p, L"text:title"), L"");
	EXPECT_NE(p.find(L"<text:line-break/>"), std::wstring::npos);
	EXPECT_EQ(strip_tags(p), L"Field Line OneLine Two TAILBREAK end.");
}

// A field nested in the result can't go into the field either: its text stays.
TEST(DocxToOdt, DocInfoFieldWithNestedFieldKeepsResult)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILNESTED");
	EXPECT_EQ(start_tag(p, L"text:title"), L"");
	EXPECT_EQ(strip_tags(p), L"Field Title 7 TAILNESTED end.");
}

TEST(DocxToOdt, DocInfoFieldTextIsEscaped)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(content));
	const std::wstring p = paragraph_xml(content, L"TAILESCAPE");
	EXPECT_EQ(element_text(p, L"text:title"), L"A &amp; B &lt;C&gt;");
}

// AUTHORS is not AUTHOR: the field stays text.
TEST(DocxToOdt, DocInfoFieldLongerWordIsNotTyped)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILAUTHORS");
	EXPECT_EQ(start_tag(p, L"text:author-name"), L"");
	EXPECT_EQ(strip_tags(p), L"Field Many TAILAUTHORS end.");
}

// A result of several runs: the field holds all their text, spaces included.
TEST(DocxToOdt, DocInfoFieldResultOfSeveralRuns)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILMULTI");
	EXPECT_EQ(element_text(p, L"text:subject"), L"Two  spaces more");
	EXPECT_EQ(strip_tags(p), L"Field Two  spaces more TAILMULTI end.");
}

// A simple field (w:fldSimple) loses no text, and a field written for it holds text only.
TEST(DocxToOdt, DocInfoFieldSimpleKeepsText)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILSIMPLE");
	EXPECT_EQ(strip_tags(p), L"Field Simple Title TAILSIMPLE end.");
	if (false == start_tag(p, L"text:title").empty())
		EXPECT_EQ(element_text(p, L"text:title"), L"Simple Title");
}

// The names inside another instruction don't type the field: { ADDIN TITLE AUTHOR } stays text.
TEST(DocxToOdt, DocInfoFieldNameInsideOtherInstruction)
{
	const std::wstring content = converted_content();
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILADDIN");
	EXPECT_EQ(start_tag(p, L"text:title"), L"");
	EXPECT_EQ(start_tag(p, L"text:author-name"), L"");
	EXPECT_EQ(strip_tags(p), L"Field Cite TAILADDIN end.");
	EXPECT_EQ(strip_tags(paragraph_xml(content, L"NEXTPARA")), L"NEXTPARA last paragraph.");
}
