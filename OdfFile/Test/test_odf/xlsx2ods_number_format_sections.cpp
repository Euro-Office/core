// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// XLSX -> ODS: a number format with sections (positive;negative;zero) keeps every
// section, its colour and its own sign, written as LibreOffice writes it: one
// sub-style <name>P<n> per section but the last, the last section as the style
// itself, and a style:map per sub-style.

#include "gtest/gtest.h"

#include "common.h"

#include <chrono>
#include <string>
#include <vector>

namespace
{
	struct DataStyle
	{
		std::wstring name;
		std::wstring xml;
	};

	std::wstring attribute(const std::wstring& xml, const std::wstring& name)
	{
		const std::wstring key = L" " + name + L"=\"";
		const size_t pos = xml.find(key);
		if (pos == std::wstring::npos)
			return L"";
		const size_t start = pos + key.size();
		return xml.substr(start, xml.find(L'"', start) - start);
	}

	// Every number:number-style, number:currency-style and number:percentage-style of styles.xml.
	std::vector<DataStyle> data_styles(const std::wstring& xml)
	{
		std::vector<DataStyle> styles;
		for (const std::wstring kind : {L"number-style", L"currency-style", L"percentage-style"})
		{
			const std::wstring open = L"<number:" + kind;
			const std::wstring close = L"</number:" + kind + L">";
			for (size_t pos = xml.find(open); pos != std::wstring::npos; pos = xml.find(open, pos + 1))
			{
				const size_t tag_end = xml.find(L'>', pos);
				const bool empty = tag_end != std::wstring::npos && xml[tag_end - 1] == L'/';
				const size_t end = empty ? tag_end + 1 : xml.find(close, pos) + close.size();
				const std::wstring element = xml.substr(pos, end - pos);
				styles.push_back({attribute(element.substr(0, element.find(L'>') + 1), L"style:name"), element});
			}
		}
		return styles;
	}

	const DataStyle* find_style(const std::vector<DataStyle>& styles, const std::wstring& name)
	{
		for (const DataStyle& style : styles)
			if (style.name == name)
				return &style;
		return nullptr;
	}

	// The style that maps the given condition to a sub-style and contains every given piece of XML.
	const DataStyle* find_mapped(const std::vector<DataStyle>& styles, const std::wstring& condition,
								 const std::vector<std::wstring>& pieces)
	{
		for (const DataStyle& style : styles)
		{
			if (style.xml.find(L"style:condition=\"" + condition + L"\"") == std::wstring::npos)
				continue;
			bool all = true;
			for (const std::wstring& piece : pieces)
				all = all && style.xml.find(piece) != std::wstring::npos;
			if (all)
				return &style;
		}
		return nullptr;
	}

	std::wstring map_target(const DataStyle& style, const std::wstring& condition)
	{
		const size_t pos = style.xml.find(L"style:condition=\"" + condition + L"\"");
		if (pos == std::wstring::npos)
			return L"";
		const size_t end = style.xml.find(L"/>", pos);
		return attribute(style.xml.substr(pos - 1, end - pos + 1), L"style:apply-style-name");
	}

	std::vector<DataStyle> converted_styles()
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/number_format_sections.xlsx");
		if (dir.empty())
			return {};
		const std::wstring xml = read_part(dir, L"styles.xml");
		EXPECT_TRUE(is_well_formed(xml));
		return data_styles(xml);
	}

	const std::wstring kRed = L"fo:color=\"#ff0000\"";
	const std::wstring kMinus = L"<number:text>-</number:text>";
}

// #,##0.00;[Red]\-#,##0.00 and 0.00;[Red]"-"0.00 (as the ODS reader writes it): the negative section is red and keeps
// its minus sign in front of the number.
TEST(XlsxToOdsNumberFormatSections, RedNegativeSection)
{
	const std::vector<DataStyle> styles = converted_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	int found = 0;
	for (const DataStyle& style : styles)
	{
		// negatives in parentheses: the format of BareCurrencySignIsText
		if (style.xml.find(kRed) == std::wstring::npos || style.xml.find(L"number:decimal-places=\"2\"") == std::wstring::npos ||
			map_target(style, L"value()&gt;=0").empty() || style.xml.find(L"<number:percentage-style") == 0 ||
			style.xml.find(L"<number:text>)</number:text>") != std::wstring::npos ||
			style.xml.find(L"<number:currency-symbol") != std::wstring::npos)
			continue;
		++found;
		EXPECT_NE(style.xml.find(kMinus), std::wstring::npos) << style.xml;
		EXPECT_LT(style.xml.find(kMinus), style.xml.find(L"<number:number ")) << style.xml;

		const DataStyle* positive = find_style(styles, map_target(style, L"value()&gt;=0"));
		ASSERT_NE(positive, nullptr);
		EXPECT_EQ(positive->name, style.name + L"P0");
		EXPECT_EQ(positive->xml.find(L"fo:color"), std::wstring::npos);
		EXPECT_EQ(positive->xml.find(kMinus), std::wstring::npos);
		EXPECT_NE(positive->xml.find(L"number:decimal-places=\"2\""), std::wstring::npos);
	}
	EXPECT_EQ(found, 2);
}

// #,##0_);\(#,##0\) and the built-in format 38 (#,##0 ;[Red](#,##0)): negatives in parentheses.
TEST(XlsxToOdsNumberFormatSections, ParenthesesNegativeSection)
{
	const std::vector<DataStyle> styles = converted_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	const std::wstring open = L"<number:text>(</number:text>";
	const std::wstring close = L"<number:text>)</number:text>";
	const DataStyle* black = nullptr;
	const DataStyle* red = nullptr;
	for (const DataStyle& style : styles)
	{
		if (style.xml.find(open) == std::wstring::npos || style.xml.find(close) == std::wstring::npos ||
			map_target(style, L"value()&gt;=0").empty())
			continue;
		EXPECT_LT(style.xml.find(open), style.xml.find(L"<number:number "));
		EXPECT_GT(style.xml.find(close), style.xml.find(L"<number:number "));
		(style.xml.find(kRed) == std::wstring::npos ? black : red) = &style;
	}
	EXPECT_NE(black, nullptr) << "#,##0_);\\(#,##0\\)";
	EXPECT_NE(red, nullptr) << "built-in format 38";
}

// 0.00;[Blue]-0.00;"zero": three sections; the zero section is the style itself.
TEST(XlsxToOdsNumberFormatSections, ThreeSections)
{
	const std::vector<DataStyle> styles = converted_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	const DataStyle* main = find_mapped(styles, L"value()&gt;0", {L"<number:text>zero</number:text>"});
	ASSERT_NE(main, nullptr);
	EXPECT_EQ(main->xml.find(L"<number:number "), std::wstring::npos);
	EXPECT_EQ(map_target(*main, L"value()&gt;0"), main->name + L"P0");
	EXPECT_EQ(map_target(*main, L"value()&lt;0"), main->name + L"P1");

	const DataStyle* negative = find_style(styles, main->name + L"P1");
	ASSERT_NE(negative, nullptr);
	EXPECT_NE(negative->xml.find(L"fo:color=\"#0000ff\""), std::wstring::npos);
	EXPECT_NE(negative->xml.find(kMinus), std::wstring::npos);
	EXPECT_NE(find_style(styles, main->name + L"P0"), nullptr);
}

// [>=100][Green]0;[Red]0: a written condition is kept, colours on both sections.
TEST(XlsxToOdsNumberFormatSections, Condition)
{
	const std::vector<DataStyle> styles = converted_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	const DataStyle* main = find_mapped(styles, L"value()&gt;=100", {kRed});
	ASSERT_NE(main, nullptr);
	const DataStyle* first = find_style(styles, map_target(*main, L"value()&gt;=100"));
	ASSERT_NE(first, nullptr);
	EXPECT_NE(first->xml.find(L"fo:color=\"#00ff00\""), std::wstring::npos);
}

// _-* #,##0.00_-;\-* #,##0.00_-;_-* "-"??_-;_-@_-: the accounting zero section shows only "-".
TEST(XlsxToOdsNumberFormatSections, AccountingZeroSection)
{
	const std::vector<DataStyle> styles = converted_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	const DataStyle* main = nullptr;
	for (const DataStyle& style : styles)
	{
		if (!map_target(style, L"value()&gt;0").empty() && style.xml.find(L"<number:number ") == std::wstring::npos &&
			style.xml.find(kMinus) != std::wstring::npos)
			main = &style;
	}
	ASSERT_NE(main, nullptr);
	const DataStyle* negative = find_style(styles, map_target(*main, L"value()&lt;0"));
	ASSERT_NE(negative, nullptr);
	EXPECT_LT(negative->xml.find(kMinus), negative->xml.find(L"<number:number "));
}

// 0.0%;[Red]-0.0%: a percentage style keeps its sections too.
TEST(XlsxToOdsNumberFormatSections, Percentage)
{
	const std::vector<DataStyle> styles = converted_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	const DataStyle* main = find_mapped(styles, L"value()&gt;=0", {L"<number:percentage-style", kRed, kMinus});
	ASSERT_NE(main, nullptr);
	EXPECT_LT(main->xml.find(kMinus), main->xml.find(L"<number:number "));
	EXPECT_GT(main->xml.find(L"<number:text>%</number:text>"), main->xml.find(L"<number:number "));
	EXPECT_NE(find_style(styles, main->name + L"P0"), nullptr);
}

// A format with one section stays a single style; every map points at a written style; maps come last.
TEST(XlsxToOdsNumberFormatSections, SingleSectionAndMapTargets)
{
	const std::vector<DataStyle> styles = converted_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	bool single = false;
	for (const DataStyle& style : styles)
	{
		if (style.xml.find(L"number:decimal-places=\"3\"") != std::wstring::npos)
		{
			single = true;
			EXPECT_EQ(style.xml.find(L"<style:map"), std::wstring::npos) << style.xml;
			EXPECT_EQ(find_style(styles, style.name + L"P0"), nullptr);
		}
		const size_t map = style.xml.find(L"<style:map");
		if (map == std::wstring::npos)
			continue;
		EXPECT_EQ(style.xml.find(L"<number:", map), std::wstring::npos) << "a map before content: " << style.xml;
		for (size_t pos = map; pos != std::wstring::npos; pos = style.xml.find(L"<style:map", pos + 1))
		{
			const std::wstring target =
				attribute(style.xml.substr(pos, style.xml.find(L"/>", pos) - pos), L"style:apply-style-name");
			EXPECT_NE(find_style(styles, target), nullptr) << target;
		}
	}
	EXPECT_TRUE(single) << "0.000";
}

// 0\ "kg";-0\ "kg", #,##0.0 "EUR";[Red]-#,##0.0 "EUR" and "ca." 0.00000;"ca." -0.00000: the space between the number and
// its text (escaped or plain, after or before the number) is kept in every section.
TEST(XlsxToOdsNumberFormatSections, SpaceBetweenNumberAndText)
{
	const std::vector<DataStyle> styles = converted_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	struct Case
	{
		std::vector<std::wstring> negative;	// pieces of the negative (main) style, the first one is the text
		std::wstring positive;				// the text of the positive sub-style
		bool after;							// the text comes after the number
	};
	const Case cases[] = {
		{{L"<number:text> kg</number:text>", kMinus}, L"<number:text> kg</number:text>", true},
		{{L"<number:text> EUR</number:text>", kRed, kMinus}, L"<number:text> EUR</number:text>", true},
		{{L"<number:text>ca. -</number:text>"}, L"<number:text>ca. </number:text>", false},
	};
	for (const Case& c : cases)
	{
		const DataStyle* main = find_mapped(styles, L"value()&gt;=0", c.negative);
		ASSERT_NE(main, nullptr) << c.negative[0];
		const size_t number = main->xml.find(L"<number:number ");
		ASSERT_NE(number, std::wstring::npos) << main->xml;
		if (c.after)
			EXPECT_GT(main->xml.find(c.negative[0]), number) << main->xml;
		else
			EXPECT_LT(main->xml.find(c.negative[0]), number) << main->xml;

		const DataStyle* positive = find_style(styles, map_target(*main, L"value()&gt;=0"));
		ASSERT_NE(positive, nullptr) << main->xml;
		EXPECT_NE(positive->xml.find(c.positive), std::wstring::npos) << positive->xml;
		EXPECT_EQ(positive->xml.find(kMinus), std::wstring::npos) << positive->xml;
	}
}

// The built-in format 8 written with a bare '$', $#,##0.00_);[Red]\($#,##0.00\): a '$' without quotes or [$...] is
// text, shown as written in each section ("$1,234.00", red "($1,234.00)"), not an empty currency symbol.
TEST(XlsxToOdsNumberFormatSections, BareCurrencySignIsText)
{
	const std::vector<DataStyle> styles = converted_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	const std::wstring open = L"<number:text>($</number:text>";
	const DataStyle* main = find_mapped(styles, L"value()&gt;=0", {kRed, open});
	ASSERT_NE(main, nullptr) << "$#,##0.00_);[Red]\\($#,##0.00\\)";
	EXPECT_EQ(main->xml.find(L"<number:number-style"), 0u) << main->xml;
	EXPECT_EQ(main->xml.find(L"currency-symbol"), std::wstring::npos) << main->xml;
	const size_t number = main->xml.find(L"<number:number ");
	ASSERT_NE(number, std::wstring::npos) << main->xml;
	EXPECT_LT(main->xml.find(open), number) << main->xml;
	const size_t close = main->xml.find(L"<number:text>)</number:text>");
	ASSERT_NE(close, std::wstring::npos) << main->xml;
	EXPECT_GT(close, number) << main->xml;

	const DataStyle* positive = find_style(styles, map_target(*main, L"value()&gt;=0"));
	ASSERT_NE(positive, nullptr) << main->xml;
	EXPECT_EQ(positive->xml.find(L"<number:number-style"), 0u) << positive->xml;
	EXPECT_EQ(positive->xml.find(L"currency-symbol"), std::wstring::npos) << positive->xml;
	EXPECT_LT(positive->xml.find(L"<number:text>$</number:text>"), positive->xml.find(L"<number:number ")) << positive->xml;
}

// [>1-2]0.0000;-0.0000: a condition whose limit is no number is not written; the format keeps its default conditions.
TEST(XlsxToOdsNumberFormatSections, ConditionLimitIsNoNumber)
{
	const std::vector<DataStyle> styles = converted_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	bool found = false;
	for (const DataStyle& style : styles)
	{
		EXPECT_EQ(style.xml.find(L"value()&gt;1-2"), std::wstring::npos) << style.xml;
		if (style.xml.find(L"number:decimal-places=\"4\"") == std::wstring::npos || map_target(style, L"value()&gt;=0").empty())
			continue;
		found = true;
		EXPECT_NE(style.xml.find(kMinus), std::wstring::npos) << style.xml;
	}
	EXPECT_TRUE(found) << "[>1-2]0.0000;-0.0000";
}

// _-* #,##0.00\ [$€-407]_-;...;_-* "-"??\ [$€-407]_-;_-@_-: the accounting zero section shows "- €", not "- ".
TEST(XlsxToOdsNumberFormatSections, CurrencySymbolInZeroSection)
{
	const std::vector<DataStyle> styles = converted_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	const std::wstring euro = L">€</number:currency-symbol>";
	const DataStyle* main = nullptr;
	for (const DataStyle& style : styles)
	{
		const DataStyle* positive = find_style(styles, map_target(style, L"value()&gt;0"));
		if (positive && positive->xml.find(euro) != std::wstring::npos &&
			positive->xml.find(L"number:decimal-places=\"2\"") != std::wstring::npos)
			main = &style;
	}
	ASSERT_NE(main, nullptr);
	EXPECT_EQ(main->xml.find(L"<number:currency-style"), 0u) << main->xml;
	EXPECT_EQ(main->xml.find(L"<number:number "), std::wstring::npos) << main->xml;
	const size_t symbol = main->xml.find(euro);
	ASSERT_NE(symbol, std::wstring::npos) << main->xml;
	EXPECT_LT(main->xml.find(L"<number:text>- </number:text>"), symbol) << main->xml;

	const DataStyle* negative = find_style(styles, map_target(*main, L"value()&lt;0"));
	ASSERT_NE(negative, nullptr);
	EXPECT_NE(negative->xml.find(euro), std::wstring::npos) << negative->xml;
}

// [$€-407]#,##0.0;[Red]-#,##0.0: a section without its own currency code shows no symbol (-1,234.5), so it is a number
// style; [$$-409]#,##0.0;[Red]\-[$€-407]#,##0.0: each section shows its own symbol.
TEST(XlsxToOdsNumberFormatSections, EachSectionItsOwnCurrency)
{
	const std::vector<DataStyle> styles = converted_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	const std::wstring euro = L">€</number:currency-symbol>";
	const std::wstring dollar = L">$</number:currency-symbol>";
	const DataStyle* none = nullptr;
	const DataStyle* own = nullptr;
	for (const DataStyle& style : styles)
	{
		if (style.xml.find(kRed) == std::wstring::npos || style.xml.find(kMinus) == std::wstring::npos ||
			style.xml.find(L"number:decimal-places=\"1\"") == std::wstring::npos)
			continue;
		const DataStyle* positive = find_style(styles, map_target(style, L"value()&gt;=0"));
		if (!positive || positive->xml.find(L"<number:currency-style") != 0)
			continue;
		if (positive->xml.find(euro) != std::wstring::npos)
			none = &style;
		else if (positive->xml.find(dollar) != std::wstring::npos)
			own = &style;
	}
	ASSERT_NE(none, nullptr) << "[$€-407]#,##0.0;[Red]-#,##0.0";
	EXPECT_EQ(none->xml.find(L"<number:number-style"), 0u) << none->xml;
	EXPECT_EQ(none->xml.find(L"currency-symbol"), std::wstring::npos) << none->xml;
	EXPECT_LT(none->xml.find(kMinus), none->xml.find(L"<number:number ")) << none->xml;

	ASSERT_NE(own, nullptr) << "[$$-409]#,##0.0;[Red]\\-[$€-407]#,##0.0";
	EXPECT_EQ(own->xml.find(L"<number:currency-style"), 0u) << own->xml;
	EXPECT_NE(own->xml.find(euro), std::wstring::npos) << own->xml;
	EXPECT_EQ(own->xml.find(dollar), std::wstring::npos) << own->xml;
	EXPECT_LT(own->xml.find(kMinus), own->xml.find(euro)) << own->xml;
}

// [$€-413] #,##0.00;[Red][$€-413] -#,##0.00: a minus between the currency symbol and the number stays there, as Excel
// shows it ("€ -1,234.00"), instead of moving in front of the symbol.
TEST(XlsxToOdsNumberFormatSections, SignAfterCurrencySymbol)
{
	const std::vector<DataStyle> styles = converted_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	const std::wstring euro = L">€</number:currency-symbol>";
	const DataStyle* negative = nullptr;
	for (const DataStyle& style : styles)
	{
		if (style.xml.find(kRed) != std::wstring::npos && style.xml.find(euro) != std::wstring::npos &&
			style.xml.find(L"number:decimal-places=\"2\"") != std::wstring::npos && !map_target(style, L"value()&gt;=0").empty())
			negative = &style;
	}
	ASSERT_NE(negative, nullptr) << "[$€-413] #,##0.00;[Red][$€-413] -#,##0.00";
	EXPECT_EQ(negative->xml.find(L"<number:currency-style"), 0u) << negative->xml;
	const size_t symbol = negative->xml.find(euro);
	const size_t minus = negative->xml.find(L"-</number:text>");
	const size_t number = negative->xml.find(L"<number:number ");
	ASSERT_NE(minus, std::wstring::npos) << negative->xml;
	EXPECT_LT(symbol, minus) << negative->xml;
	EXPECT_LT(minus, number) << negative->xml;

	const DataStyle* positive = find_style(styles, map_target(*negative, L"value()&gt;=0"));
	ASSERT_NE(positive, nullptr);
	EXPECT_NE(positive->xml.find(euro), std::wstring::npos) << positive->xml;
	EXPECT_EQ(positive->xml.find(L"-</number:text>"), std::wstring::npos) << positive->xml;
}

// #,##0.00\ [$€-407];\(#,##0.00\)\ [$€-407]: a ')' between the number and a currency symbol after it stays there, as
// Excel shows it ("(1.234,00) €"), instead of moving behind the symbol.
TEST(XlsxToOdsNumberFormatSections, TextBeforeTrailingCurrencySymbol)
{
	const std::vector<DataStyle> styles = converted_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	const std::wstring euro = L">€</number:currency-symbol>";
	const DataStyle* negative = find_mapped(styles, L"value()&gt;=0", {euro, L"<number:text>(</number:text>"});
	ASSERT_NE(negative, nullptr) << "#,##0.00\\ [$€-407];\\(#,##0.00\\)\\ [$€-407]";
	EXPECT_EQ(negative->xml.find(L"<number:currency-style"), 0u) << negative->xml;
	const size_t number = negative->xml.find(L"<number:number ");
	const size_t close = negative->xml.find(L"<number:text>) </number:text>");
	const size_t symbol = negative->xml.find(euro);
	ASSERT_NE(close, std::wstring::npos) << negative->xml;
	EXPECT_LT(number, close) << negative->xml;
	EXPECT_LT(close, symbol) << negative->xml;

	const DataStyle* positive = find_style(styles, map_target(*negative, L"value()&gt;=0"));
	ASSERT_NE(positive, nullptr);
	EXPECT_NE(positive->xml.find(euro), std::wstring::npos) << positive->xml;
	EXPECT_EQ(positive->xml.find(L")"), std::wstring::npos) << positive->xml;
}

// 0.00%;[Red](0.00%): the ')' after the '%' goes into the same number:text; the schema allows no two adjacent ones.
TEST(XlsxToOdsNumberFormatSections, NoAdjacentTexts)
{
	const std::vector<DataStyle> styles = converted_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	for (const DataStyle& style : styles)
		EXPECT_EQ(style.xml.find(L"</number:text><number:text"), std::wstring::npos) << style.xml;

	const DataStyle* main =
		find_mapped(styles, L"value()&gt;=0", {L"<number:percentage-style", kRed, L"<number:text>%)</number:text>"});
	ASSERT_NE(main, nullptr);
	EXPECT_LT(main->xml.find(L"<number:text>(</number:text>"), main->xml.find(L"<number:number ")) << main->xml;
}

// [>111...(1100 digits)x]0;-0, a crafted format code far above Excel's limit of 255 characters: the limit is no number,
// the file converts and the format keeps its default conditions.
TEST(XlsxToOdsNumberFormatSections, LongConditionLimitIsNoNumber)
{
	const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/number_format_long_condition.xlsx");
	ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";
	const std::wstring xml = read_part(dir, L"styles.xml");
	ASSERT_TRUE(is_well_formed(xml));

	bool found = false;
	for (const DataStyle& style : data_styles(xml))
	{
		EXPECT_EQ(style.xml.find(L"value()&gt;1"), std::wstring::npos) << style.xml.substr(0, 300);
		if (map_target(style, L"value()&gt;=0").empty())
			continue;
		found = true;
		EXPECT_NE(style.xml.find(kMinus), std::wstring::npos) << style.xml.substr(0, 300);
	}
	EXPECT_TRUE(found) << "[>111...x]0;-0";
}

// Format codes far above Excel's limit of 255 characters: 0; + 150,000 '[' + ]0 and 0; + 300,000 spaces + 0. Both
// convert in well under a second; reading them took time quadratic in their length (about 30 s each).
TEST(XlsxToOdsNumberFormatSections, LongRunsConvertInLinearTime)
{
	for (const std::wstring file : {L"ExampleFiles/number_format_bracket_run.xlsx", L"ExampleFiles/number_format_space_run.xlsx"})
	{
		const auto start = std::chrono::steady_clock::now();
		const std::wstring dir = convert_ooxml_to_odf_dir(file);
		const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
		ASSERT_FALSE(dir.empty()) << "XLSX -> ODS conversion failed";
		EXPECT_LT(seconds, 5.0);
		const std::wstring xml = read_part(dir, L"styles.xml");
		ASSERT_TRUE(is_well_formed(xml));

		bool found = false;
		for (const DataStyle& style : data_styles(xml))
			found = found || false == map_target(style, L"value()&gt;=0").empty();
		EXPECT_TRUE(found);
	}
}

namespace
{
	std::vector<DataStyle> round_trip_styles()
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/number_format_section_round_trip.xlsx");
		if (dir.empty())
			return {};
		const std::wstring xml = read_part(dir, L"styles.xml");
		EXPECT_TRUE(is_well_formed(xml));
		return data_styles(xml);
	}

	const std::wstring kGeneral = L"<number:number number:min-integer-digits=\"1\"/>";
}

// [>100]0;[<-100]-0: both sections keep their own condition, and the values that match neither are shown as General
// (LibreOffice reads the code the same way). Before, the second section was the style itself, so 5 showed -5.
TEST(XlsxToOdsNumberFormatSections, RoundTripBothSectionsConditional)
{
	const std::vector<DataStyle> styles = round_trip_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	const DataStyle* main = find_mapped(styles, L"value()&gt;100", {L"style:condition=\"value()&lt;-100\""});
	ASSERT_NE(main, nullptr);
	EXPECT_NE(main->xml.find(kGeneral), std::wstring::npos) << main->xml;
	EXPECT_EQ(main->xml.find(kMinus), std::wstring::npos) << main->xml;
	EXPECT_EQ(map_target(*main, L"value()&gt;100"), main->name + L"P0");
	EXPECT_EQ(map_target(*main, L"value()&lt;-100"), main->name + L"P1");

	const DataStyle* negative = find_style(styles, main->name + L"P1");
	ASSERT_NE(negative, nullptr);
	EXPECT_NE(negative->xml.find(kMinus), std::wstring::npos) << negative->xml;
	EXPECT_NE(find_style(styles, main->name + L"P0"), nullptr);
}

// 0;[<-100]-0: a first section without a condition gets > 0 when the second has one, the rest is General.
TEST(XlsxToOdsNumberFormatSections, RoundTripOnlySecondSectionConditional)
{
	const std::vector<DataStyle> styles = round_trip_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	const DataStyle* main = find_mapped(styles, L"value()&gt;0", {L"style:condition=\"value()&lt;-100\""});
	ASSERT_NE(main, nullptr);
	EXPECT_NE(main->xml.find(kGeneral), std::wstring::npos) << main->xml;
	EXPECT_EQ(map_target(*main, L"value()&gt;0"), main->name + L"P0");
	EXPECT_EQ(map_target(*main, L"value()&lt;-100"), main->name + L"P1");
}

// # ?/?;-# ?/?: each section is a number:fraction. Before, it was a number:number without integer digits, which an ODF
// reader shows as nothing.
TEST(XlsxToOdsNumberFormatSections, RoundTripFractionSections)
{
	const std::vector<DataStyle> styles = round_trip_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	const std::wstring fraction = L"<number:fraction number:min-integer-digits=\"0\" number:min-numerator-digits=\"1\" "
								  L"number:min-denominator-digits=\"1\"/>";
	const DataStyle* main = find_mapped(styles, L"value()&gt;=0", {kMinus, fraction});
	ASSERT_NE(main, nullptr);
	EXPECT_EQ(main->xml.find(L"<number:number "), std::wstring::npos) << main->xml;
	const DataStyle* positive = find_style(styles, map_target(*main, L"value()&gt;=0"));
	ASSERT_NE(positive, nullptr);
	EXPECT_NE(positive->xml.find(fraction), std::wstring::npos) << positive->xml;
	EXPECT_EQ(positive->xml.find(kMinus), std::wstring::npos) << positive->xml;
}

// # ?/8;-# ?/8: a fixed denominator is number:denominator-value.
TEST(XlsxToOdsNumberFormatSections, RoundTripFixedDenominator)
{
	const std::vector<DataStyle> styles = round_trip_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	const std::wstring fraction = L"<number:fraction number:min-integer-digits=\"0\" number:denominator-value=\"8\" "
								  L"number:min-numerator-digits=\"1\" number:min-denominator-digits=\"1\"/>";
	const DataStyle* main = find_mapped(styles, L"value()&gt;=0", {kMinus, fraction});
	ASSERT_NE(main, nullptr);
	const DataStyle* positive = find_style(styles, map_target(*main, L"value()&gt;=0"));
	ASSERT_NE(positive, nullptr);
	EXPECT_NE(positive->xml.find(fraction), std::wstring::npos) << positive->xml;
}

namespace
{
	std::vector<DataStyle> single_fraction_styles()
	{
		const std::wstring dir = convert_ooxml_to_odf_dir(L"ExampleFiles/number_format_single_fraction.xlsx");
		if (dir.empty())
			return {};
		const std::wstring xml = read_part(dir, L"styles.xml");
		EXPECT_TRUE(is_well_formed(xml));
		return data_styles(xml);
	}

	const DataStyle* find_containing(const std::vector<DataStyle>& styles, const std::wstring& piece)
	{
		for (const DataStyle& style : styles)
			if (style.xml.find(piece) != std::wstring::npos)
				return &style;
		return nullptr;
	}
}

// # ?/8, ?/16, # ??/??, [Red]0 ?/4 and # ?/10" in" with one section: a number:fraction, as with several sections. Before,
// each was a number:number without decimal places, so the cell showed a whole number and the fraction was lost when the
// ODS was read back.
TEST(XlsxToOdsNumberFormatSections, SingleSectionFraction)
{
	const std::vector<DataStyle> styles = single_fraction_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	const std::wstring fractions[] = {
		L"<number:fraction number:min-integer-digits=\"0\" number:denominator-value=\"8\" "
		L"number:min-numerator-digits=\"1\" number:min-denominator-digits=\"1\"/>",
		L"<number:fraction number:denominator-value=\"16\" number:min-numerator-digits=\"1\" "
		L"number:min-denominator-digits=\"2\"/>",
		L"<number:fraction number:min-integer-digits=\"0\" number:min-numerator-digits=\"2\" "
		L"number:min-denominator-digits=\"2\"/>",
		L"<number:fraction number:min-integer-digits=\"1\" number:denominator-value=\"4\" "
		L"number:min-numerator-digits=\"1\" number:min-denominator-digits=\"1\"/>",
		L"<number:fraction number:min-integer-digits=\"0\" number:denominator-value=\"10\" "
		L"number:min-numerator-digits=\"1\" number:min-denominator-digits=\"2\"/>"};
	for (const std::wstring& fraction : fractions)
	{
		const DataStyle* style = find_containing(styles, fraction);
		ASSERT_NE(style, nullptr) << fraction;
		EXPECT_EQ(style->xml.find(L"<number:number "), std::wstring::npos) << style->xml;
		EXPECT_EQ(style->xml.find(L"<style:map "), std::wstring::npos) << style->xml;
	}

	const DataStyle* red = find_containing(styles, fractions[3]);
	ASSERT_NE(red, nullptr);
	EXPECT_NE(red->xml.find(kRed), std::wstring::npos) << red->xml;
	const DataStyle* text = find_containing(styles, fractions[4]);
	ASSERT_NE(text, nullptr);
	EXPECT_NE(text->xml.find(fractions[4] + L"<number:text> in</number:text>"), std::wstring::npos) << text->xml;
}

// [$-407]# ?/3 with one section: the language token has no symbol, so it is left out and the section is a fraction, as it
// is in a format with several sections. Only the 6 fraction codes of the file give a number:fraction; 0" km/h" and 0\/0
// have a slash but are no fractions.
TEST(XlsxToOdsNumberFormatSections, SingleSectionFractionLanguageToken)
{
	const std::vector<DataStyle> styles = single_fraction_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	const DataStyle* style = find_containing(styles, L"<number:fraction number:min-integer-digits=\"0\" "
													 L"number:denominator-value=\"3\" number:min-numerator-digits=\"1\" "
													 L"number:min-denominator-digits=\"1\"/>");
	ASSERT_NE(style, nullptr);
	EXPECT_EQ(style->xml.find(L"<number:number "), std::wstring::npos) << style->xml;

	size_t fraction_styles = 0;
	for (const DataStyle& data_style : styles)
		if (data_style.xml.find(L"<number:fraction ") != std::wstring::npos)
			++fraction_styles;
	EXPECT_EQ(fraction_styles, 6u);
}

// 0.00 and 0" km/h" with one section stay a number:number.
TEST(XlsxToOdsNumberFormatSections, SingleSectionNumberUnchanged)
{
	const std::vector<DataStyle> styles = single_fraction_styles();
	ASSERT_FALSE(styles.empty()) << "XLSX -> ODS conversion failed";

	EXPECT_NE(find_containing(styles, L"<number:number number:decimal-places=\"2\" number:min-integer-digits=\"1\"/>"),
			  nullptr);
	const DataStyle* unit = find_containing(styles, L"km/h</number:text>");
	ASSERT_NE(unit, nullptr);
	EXPECT_NE(unit->xml.find(L"<number:number "), std::wstring::npos) << unit->xml;
	EXPECT_EQ(unit->xml.find(L"<number:fraction "), std::wstring::npos) << unit->xml;
}
