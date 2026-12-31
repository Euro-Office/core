// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: a field with no ODF element of its own (IF, ADDIN, STYLEREF, MERGEFIELD, ...) keeps its instruction in a
// fieldmark of the type vnd.oasis.opendocument.field.UNHANDLED around its result, as LibreOffice writes it.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	const wchar_t* fixture = L"ExampleFiles/fieldmarks.docx";

	const std::wstring code_param = L"<field:param field:name=\"vnd.oasis.opendocument.field.code\" field:value=\"";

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

	// XML from the paragraph that holds `first` to the end of the paragraph that holds `last` (empty if not found).
	std::wstring paragraphs_xml(const std::wstring& content, const std::wstring& first, const std::wstring& last)
	{
		const size_t at = content.find(first);
		const size_t at_last = content.find(last);
		if (at == std::wstring::npos || at_last == std::wstring::npos)
			return L"";
		// The last "<text:p " or "<text:p>" before the marker, not "<text:page..." or "<text:placeholder...".
		const size_t open_attrs = content.rfind(L"<text:p ", at);
		const size_t open_plain = content.rfind(L"<text:p>", at);
		size_t start = open_attrs;
		if (start == std::wstring::npos || (open_plain != std::wstring::npos && open_plain > start))
			start = open_plain;
		const size_t end = content.find(L"</text:p>", at_last);
		if (start == std::wstring::npos || end == std::wstring::npos)
			return L"";
		return content.substr(start, end - start);
	}

	std::wstring paragraph_xml(const std::wstring& content, const std::wstring& marker)
	{
		return paragraphs_xml(content, marker, marker);
	}

	size_t count(const std::wstring& xml, const std::wstring& what)
	{
		size_t n = 0;
		for (size_t at = xml.find(what); at != std::wstring::npos; at = xml.find(what, at + what.size()))
			++n;
		return n;
	}

	// Code parameter values of the fieldmarks in `xml`, in document order, separated by '|'.
	std::wstring codes(const std::wstring& xml)
	{
		std::wstring result;
		for (size_t at = xml.find(code_param); at != std::wstring::npos; at = xml.find(code_param, at + 1))
		{
			const size_t from = at + code_param.size();
			if (false == result.empty())
				result += L"|";
			result += xml.substr(from, xml.find(L'"', from) - from);
		}
		return result;
	}

	// The text between the fieldmark start and end in `xml`.
	std::wstring fieldmark_text(const std::wstring& xml)
	{
		const size_t start = xml.find(L"<field:fieldmark-start ");
		const size_t end = xml.rfind(L"<field:fieldmark-end/>");
		if (start == std::wstring::npos || end == std::wstring::npos || end < start)
			return L"";
		return strip_tags(xml.substr(start, end - start));
	}

	std::wstring converted_part(const wchar_t* part)
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(fixture);
		if (dir.empty())
			return L"";
		return read_part(dir, part);
	}
}

TEST(DocxToOdt, FieldmarkKeepsInstructionOfIf)
{
	const std::wstring content = converted_part(L"content.xml");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(content));
	const std::wstring p = paragraph_xml(content, L"TAILIF");
	EXPECT_EQ(count(p, L"<field:fieldmark-start "), 1u);
	EXPECT_NE(p.find(L"field:type=\"vnd.oasis.opendocument.field.UNHANDLED\""), std::wstring::npos);
	EXPECT_NE(p.find(L"text:name=\"__Fieldmark__"), std::wstring::npos);
	EXPECT_EQ(codes(p), L"IF 1 = 1 &quot;yes&quot; &quot;no&quot;");
	EXPECT_EQ(count(p, L"<field:fieldmark-end/>"), 1u);
	EXPECT_EQ(fieldmark_text(p), L"yes");
	EXPECT_EQ(strip_tags(p), L"Field yes TAILIF end.");
}

TEST(DocxToOdt, FieldmarkKeepsInstructionOfFormula)
{
	const std::wstring content = converted_part(L"content.xml");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILFORMULA");
	EXPECT_EQ(codes(p), L"= 3 \\* ROMAN");
	EXPECT_EQ(fieldmark_text(p), L"III");
	EXPECT_EQ(strip_tags(p), L"Field III TAILFORMULA end.");
}

// An instruction of several runs with markup in it: all of it, escaped.
TEST(DocxToOdt, FieldmarkInstructionIsEscaped)
{
	const std::wstring content = converted_part(L"content.xml");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(content));
	const std::wstring p = paragraph_xml(content, L"TAILADDIN");
	EXPECT_EQ(codes(p), L"ADDIN EN.CITE &lt;EndNote&gt;&lt;Cite&gt;&lt;Author&gt;Smith &amp; Co&lt;/Author&gt;"
						L"&lt;/Cite&gt;&lt;/EndNote&gt;");
	EXPECT_EQ(fieldmark_text(p), L"(Smith 2001)");
	EXPECT_EQ(strip_tags(p), L"Field (Smith 2001) TAILADDIN end.");
}

// A field in the result of a field: a fieldmark inside the fieldmark.
TEST(DocxToOdt, FieldmarkNestedInResult)
{
	const std::wstring content = converted_part(L"content.xml");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILNESTRES");
	EXPECT_EQ(codes(p), L"ADDIN OUTER|MERGEFIELD Inner");
	EXPECT_EQ(count(p, L"<field:fieldmark-end/>"), 2u);
	EXPECT_EQ(fieldmark_text(p), L"Outer Inner");
	// The inner fieldmark ends before the outer one: start, start, end, end.
	const size_t inner_start = p.find(L"<field:fieldmark-start ", p.find(L"<field:fieldmark-start ") + 1);
	const size_t first_end = p.find(L"<field:fieldmark-end/>");
	EXPECT_LT(inner_start, first_end);
	EXPECT_EQ(strip_tags(p), L"Field Outer Inner TAILNESTRES end.");
}

// A field in the instruction of a field: that instruction would be saved without it, so only the inner field gets a
// fieldmark. The text stays as it was.
TEST(DocxToOdt, FieldmarkNotForInstructionWithNestedField)
{
	const std::wstring content = converted_part(L"content.xml");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILNESTINSTR");
	EXPECT_EQ(codes(p), L"MERGEFIELD Gender");
	EXPECT_EQ(count(p, L"<field:fieldmark-end/>"), 1u);
	// Known limit (as in docx2odt_nested_fields.cpp): the result "M" of the field in the instruction is written as text.
	EXPECT_EQ(strip_tags(p), L"Field MSir TAILNESTINSTR end.");
}

// A result over two paragraphs: the fieldmark starts in the first and ends in the second.
TEST(DocxToOdt, FieldmarkOverTwoParagraphs)
{
	const std::wstring content = converted_part(L"content.xml");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(content));
	const std::wstring first = paragraph_xml(content, L"First part");
	const std::wstring second = paragraph_xml(content, L"TAILTWOPARAS");
	EXPECT_EQ(codes(first), L"ADDIN TWOPARAS");
	EXPECT_EQ(count(first, L"<field:fieldmark-end/>"), 0u);
	EXPECT_EQ(count(second, L"<field:fieldmark-start "), 0u);
	EXPECT_EQ(count(second, L"<field:fieldmark-end/>"), 1u);
	EXPECT_EQ(strip_tags(first), L"Field First part");
	EXPECT_EQ(strip_tags(second), L"second part TAILTWOPARAS end.");
}

// An empty instruction is no field: no fieldmark, the text stays.
TEST(DocxToOdt, FieldmarkNotForEmptyInstruction)
{
	const std::wstring content = converted_part(L"content.xml");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILEMPTY");
	EXPECT_EQ(count(p, L"<field:fieldmark"), 0u);
	EXPECT_EQ(strip_tags(p), L"Field Blank TAILEMPTY end.");
}

TEST(DocxToOdt, FieldmarkForSimpleField)
{
	const std::wstring content = converted_part(L"content.xml");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILSIMPLE");
	EXPECT_EQ(codes(p), L"MERGEFIELD Name");
	EXPECT_EQ(count(p, L"<field:fieldmark-end/>"), 1u);
	EXPECT_EQ(fieldmark_text(p), L"Simple");
	EXPECT_EQ(strip_tags(p), L"Field Simple TAILSIMPLE end.");
}

// In the result of a field that has an ODF element (here TITLE) the range can't be marked: no fieldmark, no text lost.
TEST(DocxToOdt, FieldmarkNotInsideTextField)
{
	const std::wstring content = converted_part(L"content.xml");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILINTITLE");
	EXPECT_EQ(count(p, L"<field:fieldmark"), 0u);
	EXPECT_EQ(strip_tags(p), L"Field Title Inside TAILINTITLE end.");
}

// A form field is a fieldmark of its own type in ODF, not an unhandled field.
TEST(DocxToOdt, FieldmarkNotForFormField)
{
	const std::wstring content = converted_part(L"content.xml");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILCHECKBOX");
	EXPECT_EQ(count(p, L"vnd.oasis.opendocument.field.UNHANDLED"), 0u);
	// The second of the two spaces is written as text:s.
	EXPECT_NE(p.find(L"<text:s/>TAILCHECKBOX"), std::wstring::npos);
	EXPECT_EQ(strip_tags(p), L"Field TAILCHECKBOX end.");
}

// Fields with an ODF element of their own get none.
TEST(DocxToOdt, FieldmarkNotForFieldsWithOwnElement)
{
	const std::wstring content = converted_part(L"content.xml");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring page = paragraph_xml(content, L"TAILPAGE");
	EXPECT_EQ(count(page, L"<field:fieldmark"), 0u);
	EXPECT_NE(page.find(L"<text:page-number"), std::wstring::npos);
	const std::wstring title = paragraph_xml(content, L"TAILTITLE ");
	EXPECT_EQ(count(title, L"<field:fieldmark"), 0u);
	EXPECT_NE(title.find(L"<text:title"), std::wstring::npos);
	// Every fieldmark that starts also ends, and the names differ.
	EXPECT_EQ(count(content, L"<field:fieldmark-start "), count(content, L"<field:fieldmark-end/>"));
	for (size_t at = content.find(L"text:name=\"__Fieldmark__"); at != std::wstring::npos;
		 at = content.find(L"text:name=\"__Fieldmark__", at + 1))
	{
		const std::wstring name = content.substr(at, content.find(L'"', at + 11) - at + 1);
		EXPECT_EQ(count(content, name), 1u) << std::string(name.begin(), name.end());
	}
	EXPECT_EQ(strip_tags(paragraph_xml(content, L"NEXTPARA")), L"NEXTPARA last paragraph.");
}

// STYLEREF in a header: the fieldmark goes into styles.xml.
TEST(DocxToOdt, FieldmarkForStyleRefInHeader)
{
	const std::wstring styles = converted_part(L"styles.xml");
	ASSERT_FALSE(styles.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(styles));
	const std::wstring p = paragraph_xml(styles, L"TAILHEADER");
	EXPECT_EQ(codes(p), L"STYLEREF &quot;Heading 1&quot;");
	EXPECT_EQ(fieldmark_text(p), L"Chapter One");
	EXPECT_EQ(strip_tags(p), L"Header Chapter One TAILHEADER end.");
}

// A second separator in a field starts no second fieldmark.
TEST(DocxToOdt, FieldmarkOnceForTwoSeparators)
{
	const std::wstring content = converted_part(L"content.xml");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILTWOSEP");
	EXPECT_EQ(codes(p), L"ADDIN TWOSEP");
	EXPECT_EQ(count(p, L"<field:fieldmark-start "), 1u);
	EXPECT_EQ(count(p, L"<field:fieldmark-end/>"), 1u);
	EXPECT_EQ(strip_tags(p), L"Field One Two TAILTWOSEP end.");
}

// The separator ends a paragraph and a table follows: the fieldmark starts in the separator's paragraph, not in the
// first table cell, so that start and end are in the same text.
TEST(DocxToOdt, FieldmarkStartsAtTheSeparator)
{
	const std::wstring content = converted_part(L"content.xml");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(content));
	EXPECT_EQ(codes(paragraph_xml(content, L"SEPTABLE ")), L"ADDIN SEPTABLE");
	EXPECT_EQ(count(paragraph_xml(content, L"CELLTEXT"), L"<field:fieldmark"), 0u);
	const std::wstring tail = paragraph_xml(content, L"TAILSEPTABLE");
	EXPECT_EQ(count(tail, L"<field:fieldmark-start "), 0u);
	EXPECT_EQ(count(tail, L"<field:fieldmark-end/>"), 1u);
	EXPECT_EQ(strip_tags(tail), L"TAILSEPTABLE end.");
}

// SHAPE fields get no fieldmark (LibreOffice skips them too).
TEST(DocxToOdt, FieldmarkNotForShape)
{
	const std::wstring content = converted_part(L"content.xml");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILSHAPE");
	EXPECT_EQ(count(p, L"<field:fieldmark"), 0u);
	EXPECT_EQ(strip_tags(p), L"Field Shaped TAILSHAPE end.");
}

// A simple field without a result does not take the next run as its result.
TEST(DocxToOdt, EmptySimpleFieldDoesNotTakeTheNextRun)
{
	const std::wstring content = converted_part(L"content.xml");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring page = paragraph_xml(content, L"TAILEMPTYPAGE");
	EXPECT_EQ(count(page, L"<text:page-number"), 0u);
	EXPECT_EQ(strip_tags(page), L"Field TAILEMPTYPAGE end.");
}

// An unknown simple field without a result gets an empty fieldmark that ends where it starts.
TEST(DocxToOdt, FieldmarkForEmptySimpleFieldIsClosed)
{
	const std::wstring content = converted_part(L"content.xml");
	ASSERT_FALSE(content.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring p = paragraph_xml(content, L"TAILEMPTYSIMPLE");
	EXPECT_EQ(codes(p), L"MERGEFIELD Empty");
	EXPECT_EQ(count(p, L"<field:fieldmark-start "), 1u);
	EXPECT_EQ(count(p, L"<field:fieldmark-end/>"), 1u);
	EXPECT_EQ(fieldmark_text(p), L"");
	EXPECT_EQ(strip_tags(p), L"Field TAILEMPTYSIMPLE end.");
	EXPECT_EQ(count(content, L"<field:fieldmark-start "), count(content, L"<field:fieldmark-end/>"));
}
