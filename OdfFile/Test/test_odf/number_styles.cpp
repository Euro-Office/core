// SPDX-FileCopyrightText: 2026 Euro-Office contributors
// SPDX-License-Identifier: AGPL-3.0-only

// Covers odf_number_styles_context::detect_format(), which maps an OOXML number
// format code onto the ODF data style written on the way out to ODS/ODT. The
// currency token search there is shared by every conversion into ODF, so the
// date, time, percentage and accounting rows below exist to pin down the
// formats that must keep their current classification.

#include "gtest/gtest.h"

#include "OdfFile/Writer/Format/odf_number_styles_context.h"
#include "OdfFile/Writer/Format/office_elements_create.h"

#include <sstream>
#include <string>

namespace
{
using cpdoccore::odf_types::office_value_type;
using cpdoccore::odf_writer::number_format_state;
using cpdoccore::odf_writer::odf_number_styles_context;
using cpdoccore::odf_writer::office_element_ptr;

struct NumberFormatCase
{
	const wchar_t*				format_code;
	office_value_type::type		ods_type;
	const wchar_t*				currency_str;
	unsigned int				language_code;
	unsigned int				currency_pos;	// 0 none, 1 symbol after number, 2 symbol before
	const char*					name;
};

class NumberFormatDetection : public ::testing::TestWithParam<NumberFormatCase>
{
};

TEST_P(NumberFormatDetection, DetectsOdfDataStyle)
{
	const NumberFormatCase& expected = GetParam();

	// Any id at or above 164 is a custom format, which is the only kind
	// detect_format() inspects; built-in ids are classified from the id alone.
	odf_number_styles_context context;
	const number_format_state& state = context.add_or_find(164, expected.format_code);

	EXPECT_EQ(expected.ods_type, state.ods_type);
	EXPECT_EQ(std::wstring(expected.currency_str), state.currency_str);
	EXPECT_EQ(expected.language_code, state.language_code);
	EXPECT_EQ(expected.currency_pos, state.currency_pos);
}

// A currency token carrying an explicit locale, the form Excel itself writes.
// These classifications predate the locale-free token support and must not move.
const NumberFormatCase kLocaleSuffixedCurrency[] = {
	{ L"[$€-407]#,##0.00",			office_value_type::Currency,	L"€",	0x407,	2,	"EuroGerman" },
	{ L"_-[$€-2]* #,##0.00_-",		office_value_type::Currency,	L"€",	0x2,	2,	"EuroAccounting" },
	{ L"[$$-409]#,##0.00_)",			office_value_type::Currency,	L"$",		0x409,	2,	"DollarEnglish" },
	{ L"[$€-407]#,##0.00;[Red]-[$€-407]#,##0.00",
										office_value_type::Currency,	L"€",	0x407,	2,	"EuroWithRedNegative" },
};

// Everything that must not be dragged into the currency branch by the widened
// token regex: [$-<locale>] prefixes carry no symbol, and the rest hold no
// [$...] token at all.
const NumberFormatCase kNonCurrency[] = {
	{ L"[$-409]mmmm d, yyyy",	office_value_type::Date,		L"",	0x409,	0,	"LocaleOnlyDate" },
	{ L"[$-409]h:mm:ss AM/PM",	office_value_type::Time,		L"",	0x409,	0,	"LocaleOnlyTime" },
	{ L"[$-F800]h:mm:ss",		office_value_type::Time,		L"",	0xF800,	0,	"SystemLongTime" },
	{ L"[Red][$-409]#,##0.00",	office_value_type::Float,		L"",	0x409,	0,	"LocaleOnlyRedNumber" },
	{ L"[h]:mm:ss",				office_value_type::Time,		L"",	0,		0,	"ElapsedTime" },
	{ L"mm-dd-yy",				office_value_type::Date,		L"",	0,		0,	"PlainDate" },
	{ L"0.00%",					office_value_type::Percentage,	L"",	0,		0,	"Percentage" },
	{ L"#,##0.00",				office_value_type::Float,		L"",	0,		0,	"PlainNumber" },
};

// A currency token with no locale suffix. ODF carries the symbol on the data
// style rather than in a locale, so this is the form the ODF reader produces;
// before the token regex accepted it these all fell through to a plain number
// and the symbol was dropped on the way back out to ODS.
const NumberFormatCase kLocaleFreeCurrency[] = {
	{ L"[$€]#,##0.00",		office_value_type::Currency,	L"€",	0,	2,	"EuroPrefix" },
	{ L"#,##0.00[$€]",		office_value_type::Currency,	L"€",	0,	1,	"EuroSuffix" },
	{ L"[$USD] #,##0.00",		office_value_type::Currency,	L"USD",		0,	2,	"MultiCharSymbol" },
	{ L"#,##0.00[$€];[Red]-#,##0.00[$€]",
								office_value_type::Currency,	L"€",	0,	1,	"EuroSuffixWithRedNegative" },
	// The previous token regex was greedy past the closing bracket, so a code
	// holding both a symbol token and a locale token matched the whole span and
	// yielded "€]#,##0.00[$" as the currency symbol.
	{ L"[$€]#,##0.00[$-407]",
								office_value_type::Currency,	L"€",	0,	2,	"SymbolAndLocaleTokens" },
};

std::string CaseName(const ::testing::TestParamInfo<NumberFormatCase>& info)
{
	return info.param.name;
}

INSTANTIATE_TEST_SUITE_P(LocaleSuffixedCurrency, NumberFormatDetection,
						 ::testing::ValuesIn(kLocaleSuffixedCurrency), CaseName);
INSTANTIATE_TEST_SUITE_P(NonCurrency, NumberFormatDetection,
						 ::testing::ValuesIn(kNonCurrency), CaseName);
INSTANTIATE_TEST_SUITE_P(LocaleFreeCurrency, NumberFormatDetection,
						 ::testing::ValuesIn(kLocaleFreeCurrency), CaseName);

// A format code read from a file can be far longer than the 255 characters Excel allows. A long run of
// "[$" with no closing bracket holds no currency token; finding that out must not depend on the length.
TEST(NumberFormatDetectionLongCode, UnclosedCurrencyTokensAreNoCurrency)
{
	std::wstring format_code;
	for (int i = 0; i < 50000; ++i)
		format_code += L"[$";
	format_code += L"0.00";

	odf_number_styles_context context;
	const number_format_state* state = nullptr;
	EXPECT_NO_THROW(state = &context.add_or_find(164, format_code));
	ASSERT_NE(nullptr, state);
	EXPECT_EQ(office_value_type::Float, state->ods_type);
	EXPECT_EQ(std::wstring(), state->currency_str);
}
// The digit counts of a number style come from the 0 placeholders of the code (create_numbers, run by
// process_styles). Returns the number:number element written for one custom format, or "".
std::wstring written_number_element(const std::wstring& format_code)
{
	odf_number_styles_context context;
	context.add_or_find(164, format_code);

	office_element_ptr root;
	cpdoccore::odf_writer::create_element(L"office", L"styles", root, nullptr, true);
	if (!root)
		return L"";
	context.process_styles(root);

	std::wstringstream xml;
	root->serialize(xml);
	const std::wstring text = xml.str();
	const size_t number = text.find(L"<number:number ");
	if (number == std::wstring::npos)
		return L"";
	return text.substr(number, text.find(L">", number) - number);
}

struct DigitsCase
{
	const wchar_t*	format_code;
	const wchar_t*	min_integer_digits;
	const wchar_t*	decimal_places;
	const char*		name;
};

class NumberStyleDigits : public ::testing::TestWithParam<DigitsCase>
{
};

TEST_P(NumberStyleDigits, CountsOnlyDigitPlaceholders)
{
	const DigitsCase& expected = GetParam();
	const std::wstring tag = written_number_element(expected.format_code);
	ASSERT_FALSE(tag.empty());
	EXPECT_NE(tag.find(std::wstring(L"number:min-integer-digits=\"") + expected.min_integer_digits + L"\""), std::wstring::npos) << tag;
	EXPECT_NE(tag.find(std::wstring(L"number:decimal-places=\"") + expected.decimal_places + L"\""), std::wstring::npos) << tag;
}

// Zeros inside a condition, a colour, or after the fill (*) and space (_) markers are literal characters.
const DigitsCase kDigits[] = {
	{ L"[>=100]0.00",		L"1",	L"2",	"Condition" },
	{ L"[Color10]0.0",		L"1",	L"1",	"Colour" },
	{ L"*0#,##0",			L"1",	L"0",	"FillCharacter" },
	{ L"0_0.00",			L"1",	L"2",	"SpaceCharacter" },
	{ L"#,##0.00_)",		L"1",	L"2",	"TrailingSpace" },
};

std::string DigitsCaseName(const ::testing::TestParamInfo<DigitsCase>& info)
{
	return info.param.name;
}

INSTANTIATE_TEST_SUITE_P(Literals, NumberStyleDigits, ::testing::ValuesIn(kDigits), DigitsCaseName);

// The literal parts are skipped by a scan whose cost does not grow with the number of unclosed brackets.
TEST(NumberStyleDigitsLongCode, UnclosedBracketsDoNotThrow)
{
	std::wstring format_code;
	for (int i = 0; i < 50000; ++i)
		format_code += L"[";
	format_code += L"0.00";

	std::wstring tag;
	EXPECT_NO_THROW(tag = written_number_element(format_code));
	ASSERT_FALSE(tag.empty());
	EXPECT_NE(tag.find(L"number:min-integer-digits=\"1\""), std::wstring::npos) << tag;
	EXPECT_NE(tag.find(L"number:decimal-places=\"2\""), std::wstring::npos) << tag;
}

// Everything written for one custom format, children included, or "".
std::wstring written_styles(const std::wstring& format_code)
{
	odf_number_styles_context context;
	context.add_or_find(164, format_code);

	office_element_ptr root;
	cpdoccore::odf_writer::create_element(L"office", L"styles", root, nullptr, true);
	if (!root)
		return L"";
	context.process_styles(root);

	std::wstringstream xml;
	root->serialize(xml);
	return xml.str();
}

struct EscapedCase
{
	const wchar_t*	format_code;
	const wchar_t*	min_integer_digits;
	const wchar_t*	decimal_places;
	const wchar_t*	embedded;		// the embedded text elements in order, "" for none
	const char*		name;
};

class NumberStyleEscaped : public ::testing::TestWithParam<EscapedCase>
{
};

// A character escaped with '\' is a literal; the digits after it still belong to the number. Between
// integer digits it is written as embedded text, counted in integer digits from the right.
TEST_P(NumberStyleEscaped, KeepsDigitsAfterEscapedCharacters)
{
	const EscapedCase& expected = GetParam();
	const std::wstring tag = written_number_element(expected.format_code);
	ASSERT_FALSE(tag.empty());
	EXPECT_NE(tag.find(std::wstring(L"number:min-integer-digits=\"") + expected.min_integer_digits + L"\""), std::wstring::npos) << tag;
	EXPECT_NE(tag.find(std::wstring(L"number:decimal-places=\"") + expected.decimal_places + L"\""), std::wstring::npos) << tag;

	const std::wstring xml = written_styles(expected.format_code);
	const std::wstring close = L"</number:embedded-text>";
	std::wstring embedded;
	for (size_t pos = xml.find(L"<number:embedded-text"); pos != std::wstring::npos;
		 pos = xml.find(L"<number:embedded-text", pos + 1))
	{
		const size_t end = xml.find(close, pos);
		ASSERT_NE(end, std::wstring::npos) << xml;
		embedded += xml.substr(pos, end + close.size() - pos);
	}
	EXPECT_EQ(std::wstring(expected.embedded), embedded) << xml;
}

const EscapedCase kEscaped[] = {
	{ L"#\\ ##0.0",			L"1",	L"1",	L"<number:embedded-text number:position=\"3\"> </number:embedded-text>",	"SpaceInDigits" },
	{ L"###\\ ###\\ ##0.0",	L"1",	L"1",
		L"<number:embedded-text number:position=\"6\"> </number:embedded-text>"
		L"<number:embedded-text number:position=\"3\"> </number:embedded-text>",										"TwoSpaces" },
	{ L"00\\-00",			L"4",	L"0",	L"<number:embedded-text number:position=\"2\">-</number:embedded-text>",	"DashInZeros" },
	{ L"0\\-\\-00",			L"3",	L"0",	L"<number:embedded-text number:position=\"2\">--</number:embedded-text>",	"TwoCharacters" },
	{ L"0\\.00",			L"3",	L"0",	L"<number:embedded-text number:position=\"2\">.</number:embedded-text>",	"EscapedPoint" },
	{ L"\\$#,##0.00",		L"1",	L"2",	L"",																	"LeadingLiteral" },
	{ L"#,##0.0\\ ",		L"1",	L"1",	L"",																	"TrailingLiteral" },
	{ L"0.00\\ \"EUR\"",	L"1",	L"2",	L"",																	"LiteralBeforeText" },
	{ L"0\\",				L"1",	L"0",	L"",																	"LoneBackslashAtEnd" },
	{ L"0\\&00",			L"3",	L"0",	L"<number:embedded-text number:position=\"2\">&amp;</number:embedded-text>",	"XmlCharacter" },
};

std::string EscapedCaseName(const ::testing::TestParamInfo<EscapedCase>& info)
{
	return info.param.name;
}

INSTANTIATE_TEST_SUITE_P(Literals, NumberStyleEscaped, ::testing::ValuesIn(kEscaped), EscapedCaseName);

// A code with an exponent marker (E+, E-) after a digit placeholder is a scientific number; an E inside quoted
// or escaped text is not.
const NumberFormatCase kScientific[] = {
	{ L"0.00E+00",				office_value_type::Scientific,	L"",	0,	0,	"Scientific" },
	{ L"##0.0E+0",				office_value_type::Scientific,	L"",	0,	0,	"Engineering" },
	{ L"0.00e-00",				office_value_type::Scientific,	L"",	0,	0,	"LowercaseMinus" },
	{ L"0.00\"E+\"00",			office_value_type::Float,		L"",	0,	0,	"QuotedE" },
	{ L"0.00\\E+00",			office_value_type::Float,		L"",	0,	0,	"EscapedE" },
};

INSTANTIATE_TEST_SUITE_P(Scientific, NumberFormatDetection, ::testing::ValuesIn(kScientific), CaseName);

// The number:scientific-number element written for one format, or "".
std::wstring written_scientific_element(int oox_num_fmt, const std::wstring& format_code)
{
	odf_number_styles_context context;
	context.add_or_find(oox_num_fmt, format_code);

	office_element_ptr root;
	cpdoccore::odf_writer::create_element(L"office", L"styles", root, nullptr, true);
	if (!root)
		return L"";
	context.process_styles(root);

	std::wstringstream xml;
	root->serialize(xml);
	const std::wstring text = xml.str();
	const size_t element = text.find(L"<number:scientific-number ");
	if (element == std::wstring::npos)
		return L"";
	std::wstring tag = text.substr(element, text.find(L">", element) - element);
	while (!tag.empty() && (tag.back() == L'/' || tag.back() == L' '))
		tag.pop_back();
	return tag;
}

struct ScientificCase
{
	int				oox_num_fmt;
	const wchar_t*	format_code;
	const wchar_t*	attributes;	// in the order the element writes them
	const char*		name;
};

class ScientificNumberStyle : public ::testing::TestWithParam<ScientificCase>
{
};

// The mantissa ends at the exponent marker: its zeros are not decimals. The exponent digits, the exponent
// interval and the forced sign follow the code, as LibreOffice writes them.
TEST_P(ScientificNumberStyle, WritesMantissaAndExponent)
{
	const ScientificCase& expected = GetParam();
	EXPECT_EQ(std::wstring(L"<number:scientific-number ") + expected.attributes,
			  written_scientific_element(expected.oox_num_fmt, expected.format_code));
}

const ScientificCase kScientificStyles[] = {
	{ 11,	L"",
		L"number:min-exponent-digits=\"2\" number:decimal-places=\"2\" number:min-decimal-places=\"2\" number:exponent-interval=\"1\" "
		L"number:min-integer-digits=\"1\" number:forced-exponent-sign=\"true\"",											"BuiltIn11" },
	{ 164,	L"0.00E+00",
		L"number:min-exponent-digits=\"2\" number:decimal-places=\"2\" number:min-decimal-places=\"2\" number:exponent-interval=\"1\" "
		L"number:min-integer-digits=\"1\" number:forced-exponent-sign=\"true\"",											"Custom" },
	{ 164,	L"0.00000000E+00",
		L"number:min-exponent-digits=\"2\" number:decimal-places=\"8\" number:min-decimal-places=\"8\" number:exponent-interval=\"1\" "
		L"number:min-integer-digits=\"1\" number:forced-exponent-sign=\"true\"",											"EightDecimals" },
	{ 164,	L"##0.0E+0",
		L"number:min-exponent-digits=\"1\" number:decimal-places=\"1\" number:min-decimal-places=\"1\" number:exponent-interval=\"3\" "
		L"number:min-integer-digits=\"1\" number:forced-exponent-sign=\"true\"",											"Engineering" },
	{ 164,	L"0.00E-00",
		L"number:min-exponent-digits=\"2\" number:decimal-places=\"2\" number:min-decimal-places=\"2\" number:exponent-interval=\"1\" "
		L"number:min-integer-digits=\"1\" number:forced-exponent-sign=\"false\"",										"MinusOnly" },
	{ 164,	L"#.0#############E+###",
		L"number:min-exponent-digits=\"3\" number:decimal-places=\"14\" number:min-decimal-places=\"1\" number:exponent-interval=\"1\" "
		L"number:min-integer-digits=\"0\" number:forced-exponent-sign=\"true\"",											"OptionalDigits" },
	{ 164,	L"0.00E+00\" m0\"",
		L"number:min-exponent-digits=\"2\" number:decimal-places=\"2\" number:min-decimal-places=\"2\" number:exponent-interval=\"1\" "
		L"number:min-integer-digits=\"1\" number:forced-exponent-sign=\"true\"",											"QuotedTextAfter" },
	// No integer placeholder: no exponent-interval (the schema allows only a positive one).
	{ 164,	L".00E+00",
		L"number:min-exponent-digits=\"2\" number:decimal-places=\"2\" number:min-decimal-places=\"2\" "
		L"number:min-integer-digits=\"0\" number:forced-exponent-sign=\"true\"",											"NoIntegerDigit" },
	// The thousands separator groups the mantissa; the interval counts the four integer placeholders.
	{ 164,	L"#,##0.0E+0",
		L"number:min-exponent-digits=\"1\" number:decimal-places=\"1\" number:min-decimal-places=\"1\" number:exponent-interval=\"4\" "
		L"number:min-integer-digits=\"1\" number:grouping=\"true\" number:forced-exponent-sign=\"true\"",					"GroupedInterval" },
	{ 164,	L"[Red]0.0E+00",
		L"number:min-exponent-digits=\"2\" number:decimal-places=\"1\" number:min-decimal-places=\"1\" number:exponent-interval=\"1\" "
		L"number:min-integer-digits=\"1\" number:forced-exponent-sign=\"true\"",											"ColourPrefix" },
};

std::string ScientificCaseName(const ::testing::TestParamInfo<ScientificCase>& info)
{
	return info.param.name;
}

INSTANTIATE_TEST_SUITE_P(Scientific, ScientificNumberStyle, ::testing::ValuesIn(kScientificStyles), ScientificCaseName);
}
