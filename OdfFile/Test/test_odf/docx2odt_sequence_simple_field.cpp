// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// DOCX -> ODT: a SEQ field written as w:fldSimple becomes text:sequence, like a complex SEQ field. The ODT reader
// writes every text:sequence as a simple field.

#include "gtest/gtest.h"

#include "common.h"

#include <string>

namespace
{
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

	bool has(const std::wstring& text, const std::wstring& part)
	{
		return text.find(part) != std::wstring::npos;
	}
}

// Paragraphs: "Figure " + simple " SEQ Figure \* ARABIC " (1, inside bookmark refFigure0) + ": ALPHA"
//             "Figure " + complex " SEQ Figure \* ARABIC " (2) + ": BETA"
//             "Table "  + simple " SEQ Table \* ARABIC " (1) + ": GAMMA"
TEST(DocxToOdt, SequenceSimpleField)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/sequence_simple_field.docx");
	ASSERT_FALSE(dir.empty()) << "DOCX -> ODT conversion failed";

	const std::wstring content = read_part(dir, L"content.xml");
	ASSERT_FALSE(content.empty()) << "content.xml is missing";
	EXPECT_TRUE(is_well_formed(content));

	const std::wstring alpha = paragraph_with(content, L": ALPHA");
	EXPECT_TRUE(has(alpha, L"<text:sequence ")) << alpha;
	EXPECT_TRUE(has(alpha, L"text:name=\"Figure\"")) << alpha;
	EXPECT_TRUE(has(alpha, L">1</text:sequence>")) << alpha;
	EXPECT_TRUE(has(alpha, L"<text:bookmark-start text:name=\"refFigure0\"/>")) << alpha;

	const std::wstring beta = paragraph_with(content, L": BETA");
	EXPECT_TRUE(has(beta, L"text:name=\"Figure\"")) << beta;
	EXPECT_TRUE(has(beta, L">2</text:sequence>")) << beta;

	const std::wstring gamma = paragraph_with(content, L": GAMMA");
	EXPECT_TRUE(has(gamma, L"text:name=\"Table\"")) << gamma;
	EXPECT_TRUE(has(gamma, L">1</text:sequence>")) << gamma;

	EXPECT_TRUE(has(content, L"<text:sequence-decl text:name=\"Figure\"")) << content;
	EXPECT_TRUE(has(content, L"<text:sequence-decl text:name=\"Table\"")) << content;
}
