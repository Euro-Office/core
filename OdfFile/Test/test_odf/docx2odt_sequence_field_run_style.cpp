// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: the formatting of a SEQ field's result run is written on a text:span around text:sequence.
// text:sequence holds only text, so a span inside it loses its style.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
	bool has(const std::wstring& text, const std::wstring& part)
	{
		return text.find(part) != std::wstring::npos;
	}

	// The text:p element that contains `marker`, or an empty string.
	std::wstring paragraph_with(const std::wstring& content, const std::wstring& marker)
	{
		const size_t m = content.find(marker);
		if (m == std::wstring::npos)
			return L"";
		// The last "<text:p " or "<text:p>" before the marker, not "<text:page..." or "<text:placeholder...".
		size_t b = content.rfind(L"<text:p ", m);
		const size_t plain = content.rfind(L"<text:p>", m);
		if (b == std::wstring::npos || (plain != std::wstring::npos && plain > b))
			b = plain;
		const size_t e = content.find(L"</text:p>", m);
		if (b == std::wstring::npos || e == std::wstring::npos)
			return L"";
		return content.substr(b, e - b);
	}

	// The style name of the text:span that directly encloses the paragraph's text:sequence, or an empty string.
	std::wstring span_around_sequence(const std::wstring& paragraph, const std::wstring& number)
	{
		const size_t seq = paragraph.find(L"<text:sequence ");
		if (seq == std::wstring::npos)
			return L"";
		const size_t seq_end = paragraph.find(L">", seq);
		const std::wstring close = L">" + number + L"</text:sequence></text:span>";
		if (seq_end == std::wstring::npos || paragraph.compare(seq_end, close.size(), close) != 0)
			return L"";

		const std::wstring open = L"<text:span text:style-name=\"";
		const size_t span = paragraph.rfind(open, seq);
		if (span == std::wstring::npos)
			return L"";
		const size_t name_end = paragraph.find(L"\">", span + open.size());
		if (name_end == std::wstring::npos || name_end + 2 != seq)
			return L"";
		return paragraph.substr(span + open.size(), name_end - span - open.size());
	}

	// The style:style element of the text style `name`, or an empty string.
	std::wstring text_style(const std::wstring& content, const std::wstring& name)
	{
		const size_t n = content.find(L" style:name=\"" + name + L"\"");
		if (n == std::wstring::npos)
			return L"";
		const size_t b = content.rfind(L"<style:style ", n);
		const size_t e = content.find(L"</style:style>", n);
		if (b == std::wstring::npos || e == std::wstring::npos)
			return L"";
		const std::wstring style = content.substr(b, e - b);
		const std::wstring tag = style.substr(0, style.find(L">"));
		return has(tag, L"style:family=\"text\"") ? style : L"";
	}
}

// Paragraphs: "Figure " + simple " SEQ Figure \* ARABIC " (result run 26pt: 1) + ": DELTA"
//             "Figure " + complex " SEQ Figure \* ARABIC " (result in two bold runs: 1, 2) + ": EPSILON"
TEST(DocxToOdt, SequenceFieldResultRunStyle)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/sequence_field_run_style.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";

	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_FALSE(content.empty()) << "content.xml is missing";
	EXPECT_TRUE(is_well_formed(content));

	const std::wstring delta = paragraph_with(content, L": DELTA");
	const std::wstring delta_style = span_around_sequence(delta, L"1");
	ASSERT_FALSE(delta_style.empty()) << delta;
	EXPECT_TRUE(has(text_style(content, delta_style), L"fo:font-size=\"26pt\"")) << text_style(content, delta_style);
	EXPECT_TRUE(has(delta, L"</text:span>: DELTA") || has(delta, L"</text:span><text:span>: DELTA")) << delta;

	const std::wstring epsilon = paragraph_with(content, L": EPSILON");
	const std::wstring epsilon_style = span_around_sequence(epsilon, L"12");
	ASSERT_FALSE(epsilon_style.empty()) << epsilon;
	EXPECT_TRUE(has(text_style(content, epsilon_style), L"fo:font-weight=\"bold\"")) << text_style(content, epsilon_style);
	EXPECT_TRUE(has(epsilon, L"</text:span>: EPSILON") || has(epsilon, L"</text:span><text:span>: EPSILON")) << epsilon;
}
