// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT conversions checked on the converted content.xml.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	// Value of one attribute of the n-th (0-based) draw:control in content.xml,
	// or an empty string if there is no such control or attribute.
	std::wstring control_attribute(const std::wstring& xml, size_t n, const std::wstring& name)
	{
		size_t pos = 0;
		for (size_t i = 0; ; ++i)
		{
			pos = xml.find(L"<draw:control ", pos);
			if (pos == std::wstring::npos)
				return L"";
			if (i == n)
				break;
			++pos;
		}
		const size_t end = xml.find(L'>', pos);
		const std::wstring tag = xml.substr(pos, end == std::wstring::npos ? std::wstring::npos : end - pos);

		const std::wstring key = L" " + name + L"=\"";
		const size_t start = tag.find(key);
		if (start == std::wstring::npos)
			return L"";
		const size_t value = start + key.size();
		const size_t quote = tag.find(L'"', value);
		return quote == std::wstring::npos ? L"" : tag.substr(value, quote - value);
	}

	std::wstring convert_content(const std::wstring& fixture)
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(fixture);
		if (dir.empty())
			return L"";
		return read_part(dir, L"content.xml");
	}

	// The control in a document without any font size must get the size of the
	// same control in a document whose text is explicitly 12 pt (the default).
	void expect_default_control_size(const std::wstring& fixture, const std::wstring& reference,
									 const std::wstring& value)
	{
		const std::wstring xml = convert_content(fixture);
		ASSERT_FALSE(xml.empty()) << "DOCX -> ODT conversion failed";
		EXPECT_TRUE(is_well_formed(xml));
		EXPECT_NE(xml.find(L"form:current-value=\"" + value + L"\""), std::wstring::npos);
		EXPECT_NE(xml.find(L"END"), std::wstring::npos);

		const std::wstring ref = convert_content(reference);
		ASSERT_FALSE(ref.empty()) << "DOCX -> ODT conversion of the reference failed";

		const std::wstring width = control_attribute(xml, 0, L"svg:width");
		const std::wstring height = control_attribute(xml, 0, L"svg:height");
		ASSERT_FALSE(width.empty()) << "no svg:width on the control";
		ASSERT_FALSE(height.empty()) << "no svg:height on the control";
		EXPECT_EQ(width, control_attribute(ref, 0, L"svg:width"));
		EXPECT_EQ(height, control_attribute(ref, 0, L"svg:height"));
	}

	// Text between `start` and `end` in xml, without tags.
	std::wstring text_without_tags(const std::wstring& xml, size_t start, size_t end)
	{
		std::wstring text;
		bool in_tag = false;
		for (size_t i = start; i < end && i < xml.size(); ++i)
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

	// Text of the paragraph that holds `marker`, without tags (empty if not found).
	std::wstring paragraph_text(const std::wstring& xml, const std::wstring& marker)
	{
		const size_t at = xml.find(marker);
		if (at == std::wstring::npos)
			return L"";
		// The last "<text:p " or "<text:p>" before the marker, not "<text:page..." or "<text:placeholder...".
		const size_t open_attrs = xml.rfind(L"<text:p ", at);
		const size_t open_plain = xml.rfind(L"<text:p>", at);
		size_t start = open_attrs;
		if (start == std::wstring::npos || (open_plain != std::wstring::npos && open_plain > start))
			start = open_plain;
		const size_t end = xml.find(L"</text:p>", at);
		if (start == std::wstring::npos || end == std::wstring::npos)
			return L"";
		return text_without_tags(xml, start, end);
	}

	struct date_field
	{
		std::wstring tag;  // start tag, empty if there is no text:date in the paragraph
		std::wstring text; // text inside, without tags
		std::wstring raw;  // content as written, with any tags
		size_t start = 0;  // offset of the start tag
	};

	// The first text:date after `marker`, if it is in the same paragraph.
	date_field date_field_after(const std::wstring& xml, const std::wstring& marker)
	{
		date_field field;
		const size_t at = xml.find(marker);
		if (at == std::wstring::npos)
			return field;
		const size_t start = xml.find(L"<text:date ", at);
		const size_t para_end = xml.find(L"</text:p>", at);
		if (start == std::wstring::npos || para_end == std::wstring::npos || start > para_end)
			return field;
		const size_t tag_end = xml.find(L'>', start);
		const size_t end = xml.find(L"</text:date>", start);
		if (tag_end == std::wstring::npos || end == std::wstring::npos || end < tag_end || end > para_end)
			return field;
		field.tag = xml.substr(start, tag_end - start + 1);
		field.text = text_without_tags(xml, tag_end + 1, end);
		field.raw = xml.substr(tag_end + 1, end - tag_end - 1);
		field.start = start;
		return field;
	}

	// Start tag of the style:style named `name`, with its content up to </style:style> (empty if not found).
	std::wstring style_element(const std::wstring& xml, const std::wstring& name)
	{
		// x2t writes style:family before style:name: find the name, then the start of its element
		const size_t at = name.empty() ? std::wstring::npos : xml.find(L" style:name=\"" + name + L"\"");
		if (at == std::wstring::npos)
			return L"";
		const size_t start = xml.rfind(L"<style:style ", at);
		if (start == std::wstring::npos || xml.find(L'>', start) < at)
			return L"";
		const size_t end = xml.find(L"</style:style>", start);
		return xml.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
	}
}

// Plain-text and check-box content controls are sized from the current font
// size. A DOCX without styles.xml has no font size anywhere; the controls must
// still convert, with their value, the text around them and the default size.
TEST(DocxToOdt, TextContentControlWithoutFontSize)
{
	expect_default_control_size(L"ExampleFiles/content_control_text_no_styles.docx",
								L"ExampleFiles/content_control_text_12pt.docx", L"CCTEXT");
}

TEST(DocxToOdt, CheckBoxContentControlWithoutFontSize)
{
	expect_default_control_size(L"ExampleFiles/content_control_checkbox_no_styles.docx",
								L"ExampleFiles/content_control_checkbox_12pt.docx", L"CCBOX");
}

// A trailing line feed is removed from the control value; the rest of the value
// is kept, and the control is sized like one without the line feed.
TEST(DocxToOdt, ContentControlValueEndingInLineFeed)
{
	const std::wstring xml = convert_content(L"ExampleFiles/content_control_value_newline.docx");
	ASSERT_FALSE(xml.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(xml));

	// control1 holds "ABCDEFGHIJKLMN" plus a line feed, control2 the same text without it.
	const std::wstring value = L"form:current-value=\"ABCDEFGHIJKLMN\"";
	const size_t first = xml.find(value);
	ASSERT_NE(first, std::wstring::npos);
	EXPECT_NE(xml.find(value, first + 1), std::wstring::npos);

	const std::wstring width = control_attribute(xml, 0, L"svg:width");
	ASSERT_FALSE(width.empty()) << "no svg:width on the control";
	EXPECT_EQ(width, control_attribute(xml, 1, L"svg:width"));
}

TEST(DocxToOdt, ShortContentControlValueEndingInLineFeed)
{
	const std::wstring xml = convert_content(L"ExampleFiles/content_control_short_value_newline.docx");
	ASSERT_FALSE(xml.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(xml));
	EXPECT_NE(xml.find(L"form:current-value=\"SHORT\""), std::wstring::npos);
	EXPECT_NE(xml.find(L"END"), std::wstring::npos);
}

// A date content control without a w:id in a paragraph (what an ODF text:date is read as) becomes a fixed text:date
// that keeps the chosen date (w:fullDate) and its text, not a form control whose value is only the display text.
TEST(DocxToOdt, DateContentControlBecomesFixedDateField)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/content_control_date.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring xml = read_part(dir, L"content.xml");
	ASSERT_FALSE(xml.empty()) << "content.xml is missing";
	EXPECT_TRUE(is_well_formed(xml));

	EXPECT_EQ(xml.find(L"<draw:control "), std::wstring::npos);
	EXPECT_EQ(xml.find(L"<form:date "), std::wstring::npos);

	const date_field field = date_field_after(xml, L"Date: ");
	ASSERT_FALSE(field.tag.empty()) << "no text:date after 'Date: '";
	EXPECT_NE(field.tag.find(L"text:date-value=\"2021-02-05T00:00:00Z\""), std::wstring::npos) << field.tag;
	EXPECT_NE(field.tag.find(L"text:fixed=\"true\""), std::wstring::npos) << field.tag;
	EXPECT_EQ(field.text, L"05.02.2021");
	EXPECT_EQ(field.raw, L"05.02.2021") << "text:date holds text only";
	EXPECT_EQ(paragraph_text(xml, L"Date: "), L"Date: 05.02.2021 END");
}

// A w:fullDate that is not a date is not written as text:date-value; the field keeps its text.
TEST(DocxToOdt, DateContentControlWithoutValidDate)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/content_control_date.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring xml = read_part(dir, L"content.xml");
	ASSERT_FALSE(xml.empty()) << "content.xml is missing";

	const date_field field = date_field_after(xml, L"Bad: ");
	ASSERT_FALSE(field.tag.empty()) << "no text:date after 'Bad: '";
	EXPECT_EQ(field.tag.find(L"text:date-value"), std::wstring::npos) << field.tag;
	EXPECT_NE(field.tag.find(L"text:fixed=\"true\""), std::wstring::npos) << field.tag;
	EXPECT_EQ(field.text, L"BADDATE");
	EXPECT_EQ(field.raw, L"BADDATE") << "text:date holds text only";
	EXPECT_EQ(paragraph_text(xml, L"Bad: "), L"Bad: BADDATE TAIL");
}

// A date content control without a w:id in a header (an ODF text:date in a header or footer) stays in the header
// (styles.xml) with its date. As a form control, its form was written to content.xml, away from the control, and the
// date was lost.
TEST(DocxToOdt, HeaderDateContentControlKeepsItsDate)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/content_control_date.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";
	const std::wstring styles = read_part(dir, L"styles.xml");
	ASSERT_FALSE(styles.empty()) << "styles.xml is missing";
	EXPECT_TRUE(is_well_formed(styles));
	EXPECT_EQ(styles.find(L"<draw:control "), std::wstring::npos);

	const date_field field = date_field_after(styles, L"Printed ");
	ASSERT_FALSE(field.tag.empty()) << "no text:date after 'Printed '";
	EXPECT_NE(field.tag.find(L"text:date-value=\"2009-08-25T00:00:00\""), std::wstring::npos) << field.tag;
	EXPECT_NE(field.tag.find(L"text:fixed=\"true\""), std::wstring::npos) << field.tag;
	EXPECT_EQ(field.text, L"25/08/09");
	EXPECT_EQ(field.raw, L"25/08/09") << "text:date holds text only";
	EXPECT_EQ(paragraph_text(styles, L"Printed "), L"Printed 25/08/09 HEND");

	const std::wstring content = read_part(dir, L"content.xml");
	EXPECT_EQ(content.find(L"<form:date "), std::wstring::npos);
}

// The formatting of the date's run goes on a span around the text:date, and a date inside a hyperlink keeps its text
// and the text after the control.
TEST(DocxToOdt, DateContentControlFormattingAndHyperlink)
{
	const std::wstring xml = convert_content(L"ExampleFiles/content_control_date.docx");
	ASSERT_FALSE(xml.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(xml));

	const date_field bold = date_field_after(xml, L"Bold: ");
	ASSERT_FALSE(bold.tag.empty()) << "no text:date after 'Bold: '";
	EXPECT_EQ(bold.raw, L"01.03.2022") << "text:date holds text only";
	EXPECT_EQ(paragraph_text(xml, L"Bold: "), L"Bold: 01.03.2022 BTAIL");

	const size_t span = xml.rfind(L"<text:span ", bold.start);
	ASSERT_NE(span, std::wstring::npos) << "no span around the bold date";
	EXPECT_EQ(xml.find(L"</text:span>", span), xml.find(L"</text:span>", bold.start)) << "span closed before the date";
	const std::wstring span_tag = xml.substr(span, xml.find(L'>', span) - span);
	const size_t name = span_tag.find(L" text:style-name=\"");
	ASSERT_NE(name, std::wstring::npos) << span_tag;
	const size_t value = name + 18;
	const std::wstring style = style_element(xml, span_tag.substr(value, span_tag.find(L'"', value) - value));
	EXPECT_NE(style.find(L"fo:font-weight=\"bold\""), std::wstring::npos) << span_tag << " / " << style;

	const date_field link = date_field_after(xml, L"Link: ");
	ASSERT_FALSE(link.tag.empty()) << "no text:date after 'Link: '";
	EXPECT_NE(link.tag.find(L"text:date-value=\"2023-04-02T00:00:00Z\""), std::wstring::npos) << link.tag;
	EXPECT_EQ(link.raw, L"02.04.2023") << "text:date holds text only";
	EXPECT_EQ(paragraph_text(xml, L"Link: "), L"Link: 02.04.2023 LTAIL");
	EXPECT_EQ(paragraph_text(xml, L"NEXT"), L"NEXT");
}

// A date picked with track changes on is a deleted run with the old date and an inserted run with the new one. The
// date field takes the inserted text and leaves the deleted text out.
TEST(DocxToOdt, DateContentControlWithTrackedChange)
{
	const std::wstring xml = convert_content(L"ExampleFiles/content_control_date.docx");
	ASSERT_FALSE(xml.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(xml));

	const date_field field = date_field_after(xml, L"Ins: ");
	ASSERT_FALSE(field.tag.empty()) << "no text:date after 'Ins: '";
	EXPECT_NE(field.tag.find(L"text:date-value=\"2024-06-06T00:00:00Z\""), std::wstring::npos) << field.tag;
	EXPECT_EQ(field.raw, L"06.06.2024") << "text:date holds the inserted text only";
	EXPECT_EQ(paragraph_text(xml, L"Ins: "), L"Ins: 06.06.2024 ITAIL");
	EXPECT_EQ(xml.find(L"01.01.2020"), std::wstring::npos) << "the deleted date is left out";
}

// A date content control with a w:id, as an ODF form:date is read, stays a form control with its name and value; only
// a date control without a w:id (an ODF text:date) becomes a date field.
TEST(DocxToOdt, FormDateControlStaysFormControl)
{
	const std::wstring xml = convert_content(L"ExampleFiles/content_control_form_date.docx");
	ASSERT_FALSE(xml.empty()) << "DOCX -> ODT conversion failed";
	EXPECT_TRUE(is_well_formed(xml));

	EXPECT_EQ(xml.find(L"<text:date"), std::wstring::npos);
	EXPECT_NE(xml.find(L"<draw:control "), std::wstring::npos);

	const size_t form = xml.find(L"<form:date ");
	ASSERT_NE(form, std::wstring::npos) << "no form:date";
	const std::wstring tag = xml.substr(form, xml.find(L'>', form) - form);
	EXPECT_NE(tag.find(L"form:name=\"Date Field 1\""), std::wstring::npos) << tag;
	EXPECT_NE(tag.find(L"form:current-value=\"2025-11-21\""), std::wstring::npos) << tag;
	EXPECT_NE(xml.find(L"FEND"), std::wstring::npos);
}
