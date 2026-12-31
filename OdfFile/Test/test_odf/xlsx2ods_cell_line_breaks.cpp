// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: a line break inside cell text (LF) starts a new paragraph of the cell, as LibreOffice writes it.
// Written as a character, ODF reads the LF as white space and the lines run together.

#include "gtest/gtest.h"

#include "common.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
	// Inner XML of every element <name ...>...</name> in xml, in document order; an empty element gives "".
	std::vector<std::wstring> elements(const std::wstring& xml, const std::wstring& name)
	{
		std::vector<std::wstring> result;
		const std::wstring open = L"<" + name;
		const std::wstring close = L"</" + name + L">";
		size_t pos = 0;
		while ((pos = xml.find(open, pos)) != std::wstring::npos)
		{
			const size_t after = pos + open.size();
			if (after >= xml.size() || (xml[after] != L' ' && xml[after] != L'>' && xml[after] != L'/'))
			{
				pos = after;
				continue;
			}
			const size_t tag_end = xml.find(L'>', pos);
			if (tag_end == std::wstring::npos)
				break;
			if (xml[tag_end - 1] == L'/')
			{
				result.push_back(L"");
				pos = tag_end;
				continue;
			}
			const size_t end = xml.find(close, tag_end);
			if (end == std::wstring::npos)
				break;
			result.push_back(xml.substr(tag_end + 1, end - tag_end - 1));
			pos = end + close.size();
		}
		return result;
	}

	std::wstring plain_text(const std::wstring& xml)
	{
		std::wstring text;
		bool in_tag = false;
		for (wchar_t c : xml)
		{
			if (c == L'<')
				in_tag = true;
			else if (c == L'>')
				in_tag = false;
			else if (!in_tag)
				text += c;
		}
		return text;
	}

	// Plain text of each paragraph of the cell.
	std::vector<std::wstring> paragraphs(const std::wstring& cell)
	{
		std::vector<std::wstring> result;
		for (const std::wstring& p : elements(cell, L"text:p"))
			result.push_back(plain_text(p));
		return result;
	}

	// Style name of the span whose text is exactly text, "" if there is none.
	std::wstring span_style(const std::wstring& cell, const std::wstring& text)
	{
		const size_t pos = cell.find(L">" + text + L"</text:span>");
		if (pos == std::wstring::npos)
			return L"";
		const size_t start = cell.rfind(L"<text:span ", pos);
		if (start == std::wstring::npos)
			return L"";
		const std::wstring tag = cell.substr(start, pos - start);
		const std::wstring key = L"text:style-name=\"";
		const size_t name = tag.find(key);
		if (name == std::wstring::npos)
			return L"";
		const size_t name_end = tag.find(L'"', name + key.size());
		return tag.substr(name + key.size(), name_end - name - key.size());
	}

	std::string narrow(const std::wstring& s)
	{
		return std::string(s.begin(), s.end());
	}

	class XlsxToOdsCellLineBreaks : public ::testing::Test
	{
	protected:
		static void SetUpTestSuite()
		{
			const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/cell_text_line_breaks.xlsx");
			ASSERT_FALSE(dir.empty()) << "conversion failed";
			const std::wstring xml = read_part(dir, L"content.xml");
			ASSERT_FALSE(xml.empty()) << "content.xml is missing";
			content = xml;
			for (const std::wstring& cell : elements(xml, L"table:table-cell"))
			{
				if (!cell.empty())
					cells.push_back(cell);
			}
		}
		static std::vector<std::wstring> cells;
		static std::wstring content;
	};
	std::vector<std::wstring> XlsxToOdsCellLineBreaks::cells;
	std::wstring XlsxToOdsCellLineBreaks::content;

	// Values of every office:string-value attribute in xml, as written (character references not resolved).
	std::vector<std::wstring> string_values(const std::wstring& xml)
	{
		std::vector<std::wstring> result;
		const std::wstring key = L" office:string-value=\"";
		size_t pos = 0;
		while ((pos = xml.find(key, pos)) != std::wstring::npos)
		{
			pos += key.size();
			const size_t end = xml.find(L'"', pos);
			if (end == std::wstring::npos)
				break;
			result.push_back(xml.substr(pos, end - pos));
			pos = end + 1;
		}
		return result;
	}
} // namespace

TEST_F(XlsxToOdsCellLineBreaks, PlainTextLineBreakStartsParagraph)
{
	ASSERT_EQ(cells.size(), 10u);
	EXPECT_EQ(paragraphs(cells[0]), (std::vector<std::wstring>{L"first line", L"second line"}));
}

TEST_F(XlsxToOdsCellLineBreaks, RunsKeepTheirStyleAcrossTheBreak)
{
	ASSERT_EQ(cells.size(), 10u);
	EXPECT_EQ(paragraphs(cells[1]), (std::vector<std::wstring>{L"alpha", L"beta", L"gamma"}));

	// "beta\ngamma" is one run: both lines keep its italic span style, which differs from the bold "alpha".
	const std::wstring beta = span_style(cells[1], L"beta");
	EXPECT_FALSE(beta.empty()) << narrow(cells[1]);
	EXPECT_EQ(beta, span_style(cells[1], L"gamma")) << narrow(cells[1]);
	EXPECT_NE(beta, span_style(cells[1], L"alpha")) << narrow(cells[1]);
}

TEST_F(XlsxToOdsCellLineBreaks, HyperlinkCellKeepsOneParagraph)
{
	ASSERT_EQ(cells.size(), 10u);
	// The link text stays one paragraph (the link holds the whole cell text). LibreOffice reads only the characters
	// of a text:a in a cell, so the break stays a character inside the link.
	ASSERT_EQ(elements(cells[2], L"text:p").size(), 1u) << narrow(cells[2]);
	EXPECT_NE(cells[2].find(L"<text:a "), std::wstring::npos) << narrow(cells[2]);
	EXPECT_NE(cells[2].find(L"link\ntext</text:a>"), std::wstring::npos) << narrow(cells[2]);
}

TEST_F(XlsxToOdsCellLineBreaks, TextWithoutBreakStaysOneParagraph)
{
	ASSERT_EQ(cells.size(), 10u);
	EXPECT_EQ(paragraphs(cells[3]), (std::vector<std::wstring>{L"one line"}));
}

TEST_F(XlsxToOdsCellLineBreaks, CarriageReturnLineFeedIsOneBreak)
{
	ASSERT_EQ(cells.size(), 10u);
	EXPECT_EQ(paragraphs(cells[4]), (std::vector<std::wstring>{L"windows", L"line end"}));
}

TEST_F(XlsxToOdsCellLineBreaks, LoneCarriageReturnIsABreak)
{
	ASSERT_EQ(cells.size(), 10u);
	EXPECT_EQ(paragraphs(cells[5]), (std::vector<std::wstring>{L"old mac", L"line end"}));
}

TEST_F(XlsxToOdsCellLineBreaks, EmptyLinesBecomeEmptyParagraphs)
{
	ASSERT_EQ(cells.size(), 10u);
	// One paragraph per line, as LibreOffice writes a cell: the empty line and the line after the last break included.
	EXPECT_EQ(paragraphs(cells[6]), (std::vector<std::wstring>{L"above", L"", L"below", L""}));
}

TEST_F(XlsxToOdsCellLineBreaks, FormulaResultLineBreakStartsParagraph)
{
	ASSERT_EQ(cells.size(), 10u);
	EXPECT_NE(cells[7].find(L"<text:p"), std::wstring::npos) << narrow(cells[7]);
	EXPECT_EQ(paragraphs(cells[7]), (std::vector<std::wstring>{L"result", L"of formula"}));
}

// LibreOffice splits a formula result only at LF (ScXMLExport::WriteMultiLineFormulaResult); a CR stays a character.
// This test checks the paragraph split only. The CR is still written raw inside text:p, where a parser reads it as
// white space; readers take the result from office:string-value, which keeps it as &#xD;.
TEST_F(XlsxToOdsCellLineBreaks, CarriageReturnInFormulaResultStaysText)
{
	ASSERT_EQ(cells.size(), 10u);
	EXPECT_EQ(paragraphs(cells[8]), (std::vector<std::wstring>{L"carriage\rreturn"}));
}

TEST_F(XlsxToOdsCellLineBreaks, CarriageReturnLineFeedInFormulaResultBreaksAtLineFeed)
{
	ASSERT_EQ(cells.size(), 10u);
	EXPECT_EQ(paragraphs(cells[9]), (std::vector<std::wstring>{L"windows\r", L"result"}));
}

TEST_F(XlsxToOdsCellLineBreaks, NoLineEndIsWrittenAsText)
{
	for (size_t i = 0; i < cells.size(); ++i)
	{
		if (i == 2 || i >= 8)
			continue; // the hyperlink cell and the formula results with a CR, see their tests
		for (const std::wstring& p : paragraphs(cells[i]))
			EXPECT_EQ(p.find_first_of(L"\r\n"), std::wstring::npos) << "cell " << i + 1 << ": " << narrow(p);
	}
}

// The cached text of a formula result keeps its line ends in office:string-value, which LibreOffice reads back as
// the result. An XML parser reads a raw CR, LF or TAB in an attribute as a space, so they are written as character
// references, as LibreOffice does.
TEST_F(XlsxToOdsCellLineBreaks, FormulaResultLineEndsAreCharacterReferencesInStringValue)
{
	const std::vector<std::wstring> values = string_values(content);
	const auto has = [&values](const std::wstring& v)
	{ return std::find(values.begin(), values.end(), v) != values.end(); };
	EXPECT_TRUE(has(L"result&#xA;of formula")) << values.size() << " string values";
	EXPECT_TRUE(has(L"carriage&#xD;return")) << values.size() << " string values";
	EXPECT_TRUE(has(L"windows&#xD;&#xA;result")) << values.size() << " string values";
}

TEST_F(XlsxToOdsCellLineBreaks, NoRawLineEndInStringValue)
{
	for (const std::wstring& v : string_values(content))
		EXPECT_EQ(v.find_first_of(L"\r\n\t"), std::wstring::npos) << narrow(v);
}
