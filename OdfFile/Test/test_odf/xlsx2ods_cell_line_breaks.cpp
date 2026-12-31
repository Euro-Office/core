// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: a line break inside cell text (LF) starts a new paragraph of the cell, as LibreOffice writes it.
// Written as a character, ODF reads the LF as white space and the lines run together.

#include "gtest/gtest.h"

#include "common.h"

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
			for (const std::wstring& cell : elements(xml, L"table:table-cell"))
			{
				if (!cell.empty())
					cells.push_back(cell);
			}
		}
		static std::vector<std::wstring> cells;
	};
	std::vector<std::wstring> XlsxToOdsCellLineBreaks::cells;
} // namespace

TEST_F(XlsxToOdsCellLineBreaks, PlainTextLineBreakStartsParagraph)
{
	ASSERT_EQ(cells.size(), 4u);
	EXPECT_EQ(paragraphs(cells[0]), (std::vector<std::wstring>{L"first line", L"second line"}));
}

TEST_F(XlsxToOdsCellLineBreaks, RunsKeepTheirStyleAcrossTheBreak)
{
	ASSERT_EQ(cells.size(), 4u);
	EXPECT_EQ(paragraphs(cells[1]), (std::vector<std::wstring>{L"alpha", L"beta", L"gamma"}));

	// "beta\ngamma" is one run: both lines keep its italic span style, which differs from the bold "alpha".
	const std::wstring beta = span_style(cells[1], L"beta");
	EXPECT_FALSE(beta.empty()) << narrow(cells[1]);
	EXPECT_EQ(beta, span_style(cells[1], L"gamma")) << narrow(cells[1]);
	EXPECT_NE(beta, span_style(cells[1], L"alpha")) << narrow(cells[1]);
}

TEST_F(XlsxToOdsCellLineBreaks, HyperlinkCellKeepsOneParagraph)
{
	ASSERT_EQ(cells.size(), 4u);
	// The link text stays one paragraph (the link holds the whole cell text); the break is a text:line-break.
	ASSERT_EQ(elements(cells[2], L"text:p").size(), 1u) << narrow(cells[2]);
	EXPECT_NE(cells[2].find(L"<text:a "), std::wstring::npos) << narrow(cells[2]);
	EXPECT_NE(cells[2].find(L"link<text:line-break/>text"), std::wstring::npos) << narrow(cells[2]);
}

TEST_F(XlsxToOdsCellLineBreaks, TextWithoutBreakStaysOneParagraph)
{
	ASSERT_EQ(cells.size(), 4u);
	EXPECT_EQ(paragraphs(cells[3]), (std::vector<std::wstring>{L"one line"}));
}

TEST_F(XlsxToOdsCellLineBreaks, NoLineFeedIsWrittenAsText)
{
	for (size_t i = 0; i < cells.size(); ++i)
	{
		for (const std::wstring& p : paragraphs(cells[i]))
			EXPECT_EQ(p.find(L'\n'), std::wstring::npos) << "cell " << i + 1 << ": " << narrow(p);
	}
}
