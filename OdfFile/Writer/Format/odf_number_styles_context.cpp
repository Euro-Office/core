/*
 * Copyright (C) Ascensio System SIA, 2009-2026
 *
 * This program is a free software product. You can redistribute it and/or
 * modify it under the terms of the GNU Affero General Public License (AGPL)
 * version 3 as published by the Free Software Foundation, together with the
 * additional terms provided in the LICENSE file.
 *
 * This program is distributed WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. For
 * details, see the GNU AGPL at: https://www.gnu.org/licenses/agpl-3.0.html
 *
 * You can contact Ascensio System SIA by email at info@onlyoffice.com
 * or by postal mail at 20A-6 Ernesta Birznieka-Upisha Street, Riga,
 * LV-1050, Latvia, European Union.
 *
 * The interactive user interfaces in modified versions of the Program
 * are required to display Appropriate Legal Notices in accordance with
 * Section 5 of the GNU AGPL version 3.
 *
 * No trademark rights are granted under this License.
 *
 * All non-code elements of the Product, including illustrations,
 * icon sets, and technical writing content, are licensed under the
 * Creative Commons Attribution-ShareAlike 4.0 International License:
 * https://creativecommons.org/licenses/by-sa/4.0/legalcode
 *
 * This license applies only to such non-code elements and does not
 * modify or replace the licensing terms applicable to the Program's
 * source code, which remains licensed under the GNU Affero General
 * Public License v3.
 *
 * SPDX-License-Identifier: AGPL-3.0-only
 */

/*
 * SPDX-FileCopyrightText: Euro-Office contributors
 * Modified by Euro-Office contributors, see MODIFICATIONS.txt
 */
#include "../../../OOXML/Base/Unit.h"

#include "logging.h"

#include "odf_number_styles_context.h"
#include "ods_conversion_context.h"

#include "number_style.h"
#include "style_map.h"
#include "style_text_properties.h"

#include <boost/algorithm/string.hpp>

#include <algorithm>

namespace cpdoccore {

	using namespace odf_types;

namespace odf_writer {


struct def_language_code
{
	std::wstring country;
	std::wstring country_code;
	std::wstring language_code;
	unsigned int id;
};

static const def_language_code LanguageCodeTable[] =
{
	{L"Euro",				L"EU", L"en",	0x0002},
	{L"Afrikaans",			L"", L"",	0x0436},
	{L"Albanian",			L"", L"",	0x041C},
	{L"Arabic",				L"", L"",	0x0401},
	{L"Arabic Algeria",		L"", L"",	0x01401},
	{L"Arabic Bahrain",		L"", L"",	0x03C01},
	{L"Arabic Egypt",		L"", L"",	0x0C01},
	{L"Arabic Iraq",		L"", L"",	0x0801},
	{L"Arabic Jordan",		L"", L"",	0x02C01},
	{L"Arabic Kuwait",		L"", L"",	0x03401},
	{L"Arabic Lebanon",		L"", L"",	0x03001},
	{L"Arabic Libya",		L"", L"",	0x01001},
	{L"Arabic Morocco",		L"", L"",	0x01801},
	{L"Arabic Oman",		L"", L"",	0x02001},
	{L"Arabic Qatar",		L"", L"",	0x04001},
	{L"Arabic Saudi Arabia",L"", L"",	0x0401},
	{L"Arabic Syria",		L"", L"",	0x02801},
	{L"Arabic Tunisia",		L"", L"",	0x01C01},
	{L"Arabic U.A.E",		L"", L"",	0x03801},
	{L"Arabic Yemen",		L"", L"",	0x02401},
	{L"Armenian",			L"", L"",	0x042B},
	{L"Assamese",			L"", L"",	0x044D},
	{L"Azeri Cyrillic",		L"", L"",	0x082C},
	{L"Azeri Latin",		L"", L"",	0x042C},
	{L"Basque",				L"", L"",	0x042D},
	{L"Belgian Dutch",		L"", L"",	0x0813},
	{L"Belgian French",		L"", L"",	0x080C},
	{L"Bengali",			L"", L"",	0x0445},
	{L"Portuguese (Brazil)",L"", L"",	0x0416},
	{L"Bulgarian",			L"", L"",	0x0402},
	{L"Burmese",			L"", L"",	0x0455},
	{L"Byelorussian",		L"", L"",	0x0423},
	{L"Catalan",			L"", L"",	0x0403},
	{L"Chinese Hong Kong SAR",L"", L"",	0x0C04},
	{L"Chinese Macau SAR",	L"", L"",	0x01404},
	{L"Chinese Simplified",	L"CN", L"cn",	0x0804},
	{L"Chinese Singapore",	L"", L"",	0x01004},
	{L"Chinese Traditional",L"CN", L"cn",	0x0404},
	{L"Croatian",			L"", L"",	0x041A},
	{L"Czech",				L"", L"",	0x0405},
	{L"Danish",				L"", L"",	0x0406},
	{L"Dutch",				L"", L"",	0x0413},
	{L"English Australia",	L"", L"en",	0x0C09},
	{L"English Belize",		L"", L"en",	0x02809},
	{L"English Canadian",	L"", L"en",	0x01009},
	{L"English Caribbean",	L"", L"en",	0x02409},
	{L"English Ireland",	L"", L"en",	0x01809},
	{L"English Jamaica",	L"", L"en",	0x02009},
	{L"English New Zealand",L"", L"en",	0x01409},
	{L"English Philippines",L"", L"en",	0x03409},
	{L"English South Africa",L"", L"en",	0x01C09},
	{L"English Trinidad",	L"", L"en",	0x02C09},
	{L"English U.K.",		L"GB",L"en",	0x0809},
	{L"English U.S.",		L"US",L"en",	0x0409},
	{L"English Zimbabwe",	L"", L"en",	0x03009},
	{L"Estonian",			L"EE", L"et",0x0425},
	{L"Faeroese",			L"", L"",	0x0438},
	{L"Farsi",				L"", L"",	0x0429},
	{L"Finnish",			L"", L"",	0x040B},
	{L"French",				L"FR", L"fr",	0x040C},
	{L"French Cameroon",	L"", L"fr",	0x02C0C},
	{L"French Canadian",	L"", L"fr",	0x0C0C},
	{L"French Cote d'Ivoire",L"", L"fr",	0x0300C},
	{L"French Luxembourg",	L"", L"fr",	0x0140C},
	{L"French Mali",		L"", L"fr",	0x0340C},
	{L"French Monaco",		L"", L"fr",	0x0180C},
	{L"French Reunion",		L"", L"fr",	0x0200C},
	{L"French Senegal",		L"", L"fr",	0x0280C},
	{L"French West Indies",	L"", L"fr",	0x01C0C},
	{L"French Congo (DRC)",	L"", L"fr",	0x0240C},
	{L"Frisian Netherlands",L"", L"",	0x0462},
	{L"Gaelic Ireland",		L"", L"",	0x083C},
	{L"Gaelic Scotland",	L"", L"",	0x043C},
	{L"Galician",			L"", L"",	0x0456},
	{L"Georgian",			L"", L"",	0x0437},
	{L"German",				L"DE", L"de",	0x0407},
	{L"German Austria",		L"", L"de",	0x0C07},
	{L"German Liechtenstein",L"", L"de",	0x01407},
	{L"German Luxembourg",	L"", L"de",	0x01007},
	{L"Greek",				L"", L"",	0x0408},
	{L"Gujarati",			L"", L"",	0x0447},
	{L"Hebrew",				L"IN", L"hi",	0x040D},
	{L"Hindi",				L"", L"",	0x0439},
	{L"Hungarian",			L"", L"",	0x040E},
	{L"Icelandic",			L"", L"",	0x040F},
	{L"Indonesian",			L"", L"",	0x0421},
	{L"Italian",			L"IT", L"it",	0x0410},
	{L"Japanese",			L"JP",L"jp",	0x0411},
	{L"Kannada",			L"", L"",	0x044B},
	{L"Kashmiri",			L"", L"",	0x0460},
	{L"Kazakh",				L"", L"",	0x043F},
	{L"Khmer",				L"", L"",	0x0453},
	{L"Kirghiz",			L"", L"",	0x0440},
	{L"Konkani",			L"", L"",	0x0457},
	{L"Korean",				L"", L"",	0x0412},
	{L"Lao",				L"", L"",	0x0454},
	{L"Latvian",			L"LT", L"lt",	0x0426},
	{L"Lithuanian",			L"", L"",	0x0427},
	{L"FYRO Macedonian",	L"", L"",	0x042F},
	{L"Malayalam",			L"", L"",	0x044C},
	{L"Malay Brunei Darussalam",	L"", L"",	0x083E},
	{L"Malaysian",			L"", L"",	0x043E},
	{L"Maltese",			L"", L"",	0x043A},
	{L"Manipuri",			L"", L"",	0x0458},
	{L"Marathi",			L"", L"",	0x044E},
	{L"Mongolian",			L"", L"",	0x0450},
	{L"Nepali",				L"", L"",	0x0461},
	{L"Norwegian Bokmol",	L"", L"",	0x0414},
	{L"Norwegian Nynorsk",	L"", L"",	0x0814},
	{L"Oriya",				L"", L"",	0x0448},
	{L"Polish",				L"", L"",	0x0415},
	{L"Portuguese",			L"", L"",	0x0816},
	{L"Punjabi",			L"", L"",	0x0446},
	{L"Rhaeto-Romanic",		L"", L"",	0x0417},
	{L"Romanian",			L"", L"",	0x0418},
	{L"Romanian Moldova",	L"", L"",	0x0818},
	{L"Russian",			L"RU",L"ru",	0x0419},
	{L"Russian Moldova",	L"", L"",	0x0819},
	{L"Sami Lappish",		L"", L"",	0x043B},
	{L"Sanskrit",			L"", L"",	0x044F},
	{L"Serbian Cyrillic",	L"", L"",	0x0C1A},
	{L"Serbian Latin",		L"", L"",	0x081A},
	{L"Sesotho",			L"", L"",	0x0430},
	{L"Sindhi",				L"", L"",	0x0459},
	{L"Slovak",				L"", L"",	0x041B},
	{L"Slovenian",			L"", L"",	0x0424},
	{L"Sorbian",			L"", L"",	0x042E},
	{L"Spanish (Traditional)",	L"ES", L"es",	0x040A},
	{L"Spanish Argentina",	L"", L"",	0x02C0A},
	{L"Spanish Bolivia",	L"", L"",	0x0400A},
	{L"Spanish Chile",		L"", L"",	0x0340A},
	{L"Spanish Colombia",	L"", L"",	0x0240A},
	{L"Spanish Costa Rica",	L"", L"",	0x0140A},
	{L"Spanish Dominican Republic",	L"", L"",	0x01C0A},
	{L"Spanish Ecuador",	L"", L"",	0x0300A},
	{L"Spanish El Salvador",L"", L"",	0x0440A},
	{L"Spanish Guatemala",	L"", L"",	0x0100A},
	{L"Spanish Honduras",	L"", L"",	0x0480A},
	{L"Spanish Nicaragua",	L"", L"",	0x04C0A},
	{L"Spanish Panama",		L"", L"",	0x0180A},
	{L"Spanish Paraguay",	L"", L"",	0x3C0A},
	{L"Spanish Peru",		L"", L"",	0x0280A},
	{L"Spanish Puerto Rico",L"", L"",	0x0500A},
	{L"Spanish Spain (Modern Sort)",	L"", L"",	0x0C0A},
	{L"Spanish Uruguay",	L"", L"",	0x0380A},
	{L"Spanish Venezuela",	L"", L"",	0x0200A},
	{L"Sutu",				L"", L"",	0x0430},
	{L"Swahili",			L"", L"",	0x0441},
	{L"Swedish",			L"", L"",	0x041D},
	{L"Swedish Finland",	L"", L"",	0x081D},
	{L"Swiss French",		L"", L"",	0x0100C},
	{L"Swiss German",		L"", L"",	0x0807},
	{L"Swiss Italian",		L"", L"",	0x0810},
	{L"Tajik",				L"", L"",	0x0428},
	{L"Tamil",				L"", L"",	0x0449},
	{L"Tatar",				L"", L"",	0x0444},
	{L"Telugu",				L"", L"",	0x044A},
	{L"Thai",				L"", L"",	0x041E},
	{L"Tibetan",			L"", L"",	0x0451},
	{L"Tsonga",				L"", L"",	0x0431},
	{L"Tswana",				L"", L"",	0x0432},
	{L"Turkish",			L"", L"",	0x041F},
	{L"Turkmen",			L"", L"",	0x0442},
	{L"Ukrainian",			L"UA", L"uk",	0x0422},
	{L"Urdu",				L"", L"",	0x0420},
	{L"Uzbek Cyrillic",		L"", L"",	0x0843},
	{L"Uzbek Latin",		L"", L"",	0x0443},
	{L"Venda",				L"", L"",	0x0433},
	{L"Vietnamese",			L"", L"",	0x042A},
	{L"Welsh",				L"", L"",	0x0452},
	{L"Xhosa",				L"", L"",	0x0434},
	{L"Zulu",				L"", L"",	0x0435},
	{L"",					L"PL", L"pl",	0x019F },
	{L"",					L"IR", L"fa",	0x00160429}
};

namespace
{
	// The sections of a format code, split at ';' outside quoted text, escapes and [] tokens; empty sections are kept.
	std::vector<std::wstring> split_format_sections(const std::wstring & code)
	{
		std::vector<std::wstring> sections(1);
		bool quoted = false, bracket = false;
		for (size_t i = 0; i < code.size(); ++i)
		{
			const wchar_t c = code[i];
			if (!quoted && !bracket && c == L'\\' && i + 1 < code.size())
			{
				sections.back() += c;
				sections.back() += code[++i];
				continue;
			}
			if (c == L'"' && !bracket)		quoted = !quoted;
			else if (!quoted && c == L'[')	bracket = true;
			else if (!quoted && c == L']')	bracket = false;
			else if (!quoted && !bracket && c == L';')
			{
				sections.emplace_back();
				continue;
			}
			sections.back() += c;
		}
		return sections;
	}

	// [Red] etc. and [Color1] to [Color8] (the same colours in the default palette). Other [ColorN] are colours too, but unknown.
	bool format_color(const std::wstring & token, std::wstring & color)
	{
		static const wchar_t* names[]	= {L"black", L"white", L"red", L"green", L"blue", L"yellow", L"magenta", L"cyan"};
		static const wchar_t* colors[]	= {L"#000000", L"#ffffff", L"#ff0000", L"#00ff00", L"#0000ff", L"#ffff00", L"#ff00ff", L"#00ffff"};

		const std::wstring name = boost::algorithm::to_lower_copy(token);
		for (size_t i = 0; i < 8; ++i)
		{
			if (name == names[i])
			{
				color = colors[i];
				return true;
			}
		}
		if (name.size() > 5 && name.compare(0, 5, L"color") == 0 &&
			name.find_first_not_of(L"0123456789", 5) == std::wstring::npos)
		{
			const int index = std::stoi(name.substr(5, 3));
			color = (index >= 1 && index <= 8) ? colors[index - 1] : L"";
			return true;
		}
		return false;
	}

	// [<0], [>=100], [<>0] -> the ODF condition value()<0, value()>=100, value()!=0; empty when the token is no condition.
	std::wstring format_condition(const std::wstring & token)
	{
		static const wchar_t* ops[] = {L"<=", L">=", L"<>", L"<", L">", L"="};
		for (const wchar_t* op : ops)
		{
			const std::wstring o(op);
			if (token.compare(0, o.size(), o) != 0)
				continue;

			// The limit is written into the ODF condition as it is, so it must be a plain number (1, -5, 0.5, .5, 1E+3).
			// Every choice of the pattern is unambiguous: an ambiguous one backtracks on a long run of digits and Boost
			// throws instead of matching.
			static const boost::wregex number(L"[+-]?([0-9]+([.][0-9]*)?|[.][0-9]+)([eE][+-]?[0-9]+)?");
			const std::wstring limit = boost::algorithm::trim_copy(token.substr(o.size()));
			if (!boost::regex_match(limit, number))
				return L"";
			return L"value()" + (o == L"<>" ? std::wstring(L"!=") : o) + limit;
		}
		return L"";
	}

	// A fraction section: "# ?/?", "?/?", "0 ??/??", "#,##0 ?/8" = an optional integer part ended by spaces, the
	// numerator digits, '/', and the denominator digits or a fixed denominator (a number that starts with 1-9).
	// Anything else in the code (text, a second '/', a decimal point) means it is no fraction.
	struct fraction_parts
	{
		_CP_OPT(int) integer_digits;	// minimum integer digits, none without an integer part
		bool grouping = false;
		int numerator_digits = 0;
		int denominator_digits = 0;
		_CP_OPT(int) denominator_value;
	};

	bool parse_fraction(const std::wstring & code, fraction_parts & result)
	{
		auto is_digit_token = [](wchar_t c) { return c == L'#' || c == L'0' || c == L'?'; };

		const size_t slash = code.find(L'/');
		if (slash == std::wstring::npos || code.find(L'/', slash + 1) != std::wstring::npos)
			return false;

		const std::wstring denominator = code.substr(slash + 1);
		if (denominator.empty())
			return false;
		if (denominator[0] >= L'1' && denominator[0] <= L'9')
		{
			if (denominator.size() > 9 || denominator.find_first_not_of(L"0123456789") != std::wstring::npos)
				return false;
			result.denominator_value = std::stoi(denominator);
		}
		else if (std::find_if_not(denominator.begin(), denominator.end(), is_digit_token) != denominator.end())
			return false;
		result.denominator_digits = (int)denominator.size();

		size_t numerator = slash;
		while (numerator > 0 && is_digit_token(code[numerator - 1]))
			--numerator;
		result.numerator_digits = (int)(slash - numerator);
		if (result.numerator_digits == 0)
			return false;

		if (numerator == 0)
			return true;
		const size_t integer_end = code.find_last_not_of(L' ', numerator - 1);
		if (integer_end == std::wstring::npos || integer_end == numerator - 1)
			return false;
		const std::wstring integer = code.substr(0, integer_end + 1);
		if (integer.find_first_not_of(L"#0?,") != std::wstring::npos || integer.find_first_of(L"#0?") == std::wstring::npos)
			return false;
		result.integer_digits = (int)std::count(integer.begin(), integer.end(), L'0');
		result.grouping = integer.find(L',') != std::wstring::npos;
		return true;
	}

	struct format_section
	{
		std::wstring code;		// without colour and condition
		std::wstring color;		// #rrggbb, empty when none
		std::wstring condition;	// value()..., empty when none
	};

	format_section parse_format_section(const std::wstring & code)
	{
		format_section result;
		bool quoted = false;
		for (size_t i = 0; i < code.size(); ++i)
		{
			const wchar_t c = code[i];
			if (!quoted && c == L'\\' && i + 1 < code.size())
			{
				result.code += c;
				result.code += code[++i];
				continue;
			}
			if (c == L'"')
				quoted = !quoted;
			if (!quoted && c == L'[')
			{
				// A colour or a condition has no '[' inside, so the search stops at the next bracket: a long run of '['
				// is scanned once, not once per '['.
				const size_t end = code.find_first_of(L"[]", i + 1);
				if (end != std::wstring::npos && code[end] == L']')
				{
					const std::wstring token = code.substr(i + 1, end - i - 1);
					std::wstring color;
					if (format_color(token, color))
					{
						if (result.color.empty())
							result.color = color;
						i = end;
						continue;
					}
					const std::wstring condition = format_condition(token);
					if (false == condition.empty())
					{
						result.condition = condition;
						i = end;
						continue;
					}
				}
			}
			result.code += c;
		}
		return result;
	}

	// Currency characters Excel shows as they are when they stand in a format code without quotes or [$...], e.g.
	// $#,##0.00_);[Red]\($#,##0.00\).
	bool is_bare_currency_sign(wchar_t c)
	{
		return c == L'$' || c == L'\u20AC' || c == L'\u00A3' || c == L'\u00A5';
	}

	// A section owns its sign: the literal text before its first and after its last digit placeholder ('-', '+', '(' and ')',
	// a bare currency sign, quoted text and characters escaped with '\') is shown as written, e.g. -#,##0, \(#,##0\), $#,##0
	// or "-"0. A space (plain or escaped) goes with that text only when it sits between the text and the number, e.g.
	// #,##0.00\ "EUR" or "ca." 0; other spaces stay with the number as before. Returns false when the section has no digit
	// placeholder (only text). "General" counts as a placeholder.
	// Text between the currency token at [token_start, token_end] of the code and the number stays between the symbol and
	// the number (inner_prefix, inner_suffix), e.g. [$€-413] -#,##0.00 shows "€ -1,234.00"; pass std::wstring::npos when
	// the section has no token.
	bool split_sign_literals(const std::wstring & code, bool question_marks_are_digits, size_t token_start, size_t token_end,
							 std::wstring & prefix, std::wstring & inner_prefix, std::wstring & inner_suffix,
							 std::wstring & suffix, std::wstring & core)
	{
		enum kind { other, digit, literal, space };
		struct token { std::wstring code; kind type; std::wstring text; size_t pos; };
		std::vector<token> tokens;
		for (size_t i = 0; i < code.size(); ++i)
		{
			const wchar_t c = code[i];
			if (c == L'"')
			{
				size_t end = code.find(L'"', i + 1);
				if (end == std::wstring::npos) end = code.size() - 1;
				const std::wstring text = code.substr(i + 1, end - i - 1);
				tokens.push_back({code.substr(i, end - i + 1), text.empty() ? other : literal, text});
				i = end;
			}
			else if (c == L'[')
			{
				size_t end = code.find(L']', i);
				if (end == std::wstring::npos) end = code.size() - 1;
				tokens.push_back({code.substr(i, end - i + 1), other, L""});
				i = end;
			}
			else if ((c == L'\\' || c == L'_' || c == L'*') && i + 1 < code.size())
			{
				const wchar_t next = code[i + 1];
				const kind type = c != L'\\' ? other : (next == L' ' ? space : literal);
				tokens.push_back({code.substr(i, 2), type, std::wstring(1, next)});
				++i;
			}
			else if ((c == L'E' || c == L'e') && i + 1 < code.size() && (code[i + 1] == L'+' || code[i + 1] == L'-'))
			{
				tokens.push_back({code.substr(i, 2), other, L""});
				++i;
			}
			else if ((c == L'G' || c == L'g') && boost::algorithm::iequals(code.substr(i, 7), L"General"))
			{
				tokens.push_back({code.substr(i, 7), digit, L""});
				i += 6;
			}
			else if (c == L'0' || c == L'#' || (c == L'?' && question_marks_are_digits))
				tokens.push_back({std::wstring(1, c), digit, L""});
			else if (c == L'-' || c == L'+' || c == L'(' || c == L')' || is_bare_currency_sign(c))
				tokens.push_back({std::wstring(1, c), literal, std::wstring(1, c)});
			else if (c == L' ')
				tokens.push_back({std::wstring(1, c), space, std::wstring(1, c)});
			else
				tokens.push_back({std::wstring(1, c), other, L""});
			tokens.back().pos = i;
		}

		size_t first = tokens.size(), last = 0;
		for (size_t i = 0; i < tokens.size(); ++i)
		{
			if (tokens[i].type != digit) continue;
			if (first == tokens.size()) first = i;
			last = i;
		}
		if (first == tokens.size())
			return false;

		// The nearest token that is not a space, looking outwards from the number: a space before the number belongs to the
		// prefix when that token is literal text, a space after the number to the suffix.
		// Found in one pass per side, so a long run of spaces costs linear time.
		std::vector<bool> outer_is_literal(tokens.size(), false);
		bool literal_outside = false;
		for (size_t i = 0; i < first; ++i)
		{
			if (tokens[i].type == space)
				outer_is_literal[i] = literal_outside;
			else
				literal_outside = tokens[i].type == literal;
		}
		literal_outside = false;
		for (size_t i = tokens.size(); i-- > last + 1;)
		{
			if (tokens[i].type == space)
				outer_is_literal[i] = literal_outside;
			else
				literal_outside = tokens[i].type == literal;
		}
		for (size_t i = 0; i < tokens.size(); ++i)
		{
			const bool outside = i < first || i > last;
			if (outside && (tokens[i].type == literal || (tokens[i].type == space && outer_is_literal[i])))
			{
				if (i < first)
					(token_end != std::wstring::npos && tokens[i].pos > token_end ? inner_prefix : prefix) += tokens[i].text;
				else
					(token_start != std::wstring::npos && tokens[i].pos < token_start ? inner_suffix : suffix) += tokens[i].text;
			}
			else
				core += tokens[i].code;
		}
		return true;
	}

	// The text a section without digits shows: quoted text and escaped characters as written; padding (_x), fill (*x) and
	// [] tokens are left out.
	std::wstring section_text(const std::wstring & code)
	{
		std::wstring text;
		for (size_t i = 0; i < code.size(); ++i)
		{
			const wchar_t c = code[i];
			if (c == L'"')
			{
				size_t end = code.find(L'"', i + 1);
				if (end == std::wstring::npos) end = code.size();
				text += code.substr(i + 1, end - i - 1);
				i = end;
			}
			else if (c == L'[')
			{
				size_t end = code.find(L']', i);
				i = (end == std::wstring::npos) ? code.size() : end;
			}
			else if (c == L'\\' && i + 1 < code.size())	text += code[++i];
			else if ((c == L'_' || c == L'*') && i + 1 < code.size()) ++i;
			else if (c != L'?' && c != L'@') text += c;
		}
		return text;
	}

	// The first [$<symbol>-<language id>] token of a section outside quoted text, e.g. [$€-407]: its position (start at '[',
	// end at ']') and its symbol and language id. Returns false when the section has no such token.
	bool section_currency(const std::wstring & code, size_t & start, size_t & end, std::wstring & symbol,
						  unsigned int & language_code)
	{
		for (size_t i = 0; i < code.size(); ++i)
		{
			const wchar_t c = code[i];
			if (c == L'"')
			{
				i = code.find(L'"', i + 1);
				if (i == std::wstring::npos) return false;
			}
			else if (c == L'\\')	++i;
			else if (c == L'[')
			{
				const size_t close = code.find(L']', i);
				if (close == std::wstring::npos) return false;
				if (i + 1 < close && code[i + 1] == L'$')
				{
					const std::wstring token = code.substr(i + 2, close - i - 2);
					const size_t sep = token.find(L'-');
					symbol = token.substr(0, sep);
					language_code = 0;
					if (sep != std::wstring::npos)
					{
						std::wstringstream ss;
						ss << std::hex << token.substr(sep + 1);
						ss >> language_code;
					}
					start = i;
					end = close;
					return true;
				}
				i = close;
			}
		}
		return false;
	}

	bool is_number_type(odf_types::office_value_type::type type)
	{
		switch (type)
		{
		case office_value_type::Float:
		case office_value_type::Scientific:
		case office_value_type::Fraction:
		case office_value_type::Currency:
		case office_value_type::Percentage:	return true;
		default:							return false;
		}
	}

	// # ?/8, ?/16, [Red]0 ?/4, # ?/10" in", [$-407]# ?/3: a format with one section that create_section_part writes as a
	// fraction. A [$-407] token without a symbol is left out first, as create_section_part does for a number style.
	bool is_fraction_section(const std::wstring & code)
	{
		std::wstring section = parse_format_section(code).code;
		std::wstring symbol;
		unsigned int language_code = 0;
		size_t token_start = 0, token_end = 0;
		if (section_currency(section, token_start, token_end, symbol, language_code))
		{
			if (false == symbol.empty())
				return false;
			section.erase(token_start, token_end - token_start + 1);
		}
		std::wstring prefix, inner_prefix, inner_suffix, suffix, core;
		fraction_parts fraction;
		return split_sign_literals(section, true, std::wstring::npos, std::wstring::npos,
								   prefix, inner_prefix, inner_suffix, suffix, core) && parse_fraction(core, fraction);
	}
}

odf_number_styles_context::odf_number_styles_context()
{
}
void odf_number_styles_context::set_odf_context(odf_conversion_context * Context)
{
	odf_context_ = Context;
}
void odf_number_styles_context::create(int oox_num_fmt, std::wstring formatCode, bool field_picture)
{
	if (oox_num_fmt < 164) return create_default(oox_num_fmt, formatCode);

	number_format_state state;

	state.oox_num_fmt = oox_num_fmt;
	state.style_name = std::wstring(L"NF1000") + boost::lexical_cast<std::wstring>( number_format_array_.size() + 1);
	state.ods_type = office_value_type::Custom;
	state.language_code = 0;
	state.field_picture = field_picture;

//////////////////////////////

	state.format_code = split_format_sections(formatCode);

	if (state.format_code.size() > 1 && state.format_code[state.format_code.size() - 1].find(L"@") != std::wstring::npos)
	{
		state.format_code.pop_back();
	}

	number_format_array_.push_back(state);
	named_link_map_[oox_num_fmt] = (int)number_format_array_.size() - 1;

	detect_format(number_format_array_.back());
}


void odf_number_styles_context::create_default(int oox_num_fmt, std::wstring formatCode)
{
	number_format_state state;
	
	state.oox_num_fmt = oox_num_fmt;
	state.ods_type = office_value_type::Custom;
	state.language_code = 0;

	if (oox_num_fmt == 0 && formatCode.empty()) 
	{
		//general
	}
	else
		state.style_name = std::wstring(L"NF1000") + boost::lexical_cast<std::wstring>( number_format_array_.size()+1);

	switch (oox_num_fmt)
	{
	case 1:		formatCode = L"0";					state.ods_type =office_value_type::Float; break;
	case 2:		formatCode = L"0.00";				state.ods_type =office_value_type::Float; break;
	case 3:		formatCode = L"#,##0";				state.ods_type =office_value_type::Float; break;
	case 4:		formatCode = L"#,##0.00";			state.ods_type =office_value_type::Float; break;
	
	case 9:		formatCode = L"0%";					state.ods_type =office_value_type::Percentage; break;
	case 10:	formatCode = L"0.00%";				state.ods_type =office_value_type::Percentage; break;
	
	case 11:	formatCode = L"0.00E+00";			state.ods_type =office_value_type::Scientific; break;
	case 12:	formatCode = L"# ?/?";				state.ods_type =office_value_type::Fraction; break;
	case 13:	formatCode = L"# ??/??";			state.ods_type =office_value_type::Fraction; break;
	
	case 14:	formatCode = L"mm-dd-yy";			state.ods_type =office_value_type::Date; break;
	case 15:	formatCode = L"d-mmm-yy";			state.ods_type =office_value_type::Date; break;
	case 16:	formatCode = L"d-mmm";				state.ods_type =office_value_type::Date; break;
	case 17:	formatCode = L"mmm-yy";				state.ods_type =office_value_type::Date; break;

	case 18:	formatCode = L"h:mm AM/PM";			state.ods_type =office_value_type::Time; break;
	case 19:	formatCode = L"h:mm:ss AM/PM";		state.ods_type =office_value_type::Time; break;
	case 20:	formatCode = L"h:mm";				state.ods_type =office_value_type::Time; break;
	case 21:	formatCode = L"h:mm:ss";			state.ods_type =office_value_type::Time; break;
	case 22:	formatCode = L"m/d/yy h:mm";		state.ods_type =office_value_type::Time; break;

	case 37:	formatCode = L"#,##0 ;(#,##0)";		state.ods_type =office_value_type::Float; break;
	case 38:	formatCode = L"#,##0 ;[Red](#,##0)"; state.ods_type =office_value_type::Float; break;
	case 39:	formatCode = L"#,##0.00;(#,##0.00)"; state.ods_type =office_value_type::Float; break;
	case 40:	formatCode = L"#,##0.00;[Red](#,##0.00)"; state.ods_type =office_value_type::Float; break;

	case 45:	formatCode = L"mm:ss";			state.ods_type =office_value_type::Time; break;
	case 46:	formatCode = L"[h]:mm:ss";		state.ods_type =office_value_type::Time; break;
	case 47:	formatCode = L"mm:ss.0";		state.ods_type =office_value_type::Time; break;

	case 49:	formatCode = L"@";		state.ods_type =office_value_type::String; break;

	default:
////////////////////////////////// with undefined formatCode .. it is set in the file
			 if (oox_num_fmt >= 5  && oox_num_fmt <= 8)		state.ods_type =office_value_type::Currency; 
		else if (oox_num_fmt >= 41 && oox_num_fmt <= 44)	state.ods_type =office_value_type::Currency; 
		
		else if (oox_num_fmt >= 27 && oox_num_fmt <= 31)	state.ods_type =office_value_type::Date;
		else if (oox_num_fmt >= 50 && oox_num_fmt <= 54)	state.ods_type =office_value_type::Date;
		else if (oox_num_fmt >= 57 && oox_num_fmt <= 58)	state.ods_type =office_value_type::Date;
		else if (oox_num_fmt == 36)							state.ods_type =office_value_type::Date;

		else if (oox_num_fmt >= 32 && oox_num_fmt <= 35)	state.ods_type =office_value_type::Time;
		else if (oox_num_fmt >= 55 && oox_num_fmt <= 56)	state.ods_type =office_value_type::Time;

		else if (oox_num_fmt >= 60 && oox_num_fmt <= 62)	state.ods_type =office_value_type::Float;
		else if (oox_num_fmt >= 69 && oox_num_fmt <= 70)	state.ods_type =office_value_type::Float;

		else if (oox_num_fmt >= 67 && oox_num_fmt <= 68)	state.ods_type =office_value_type::Percentage;

		else if (oox_num_fmt >= 71 && oox_num_fmt <= 74)	state.ods_type =office_value_type::Date;
		else if (oox_num_fmt >= 75 && oox_num_fmt <= 80)	state.ods_type =office_value_type::Time;
		else if (oox_num_fmt == 81)							state.ods_type =office_value_type::Date;
	}
    state.format_code = split_format_sections(formatCode);

	if (state.format_code.size() > 1 && state.format_code[state.format_code.size()-1].find(L"@") != std::wstring::npos)
	{
		state.format_code.pop_back();
	}
////////////////////////////////////////////

	number_format_array_.push_back(state);
	named_link_map_[oox_num_fmt] = (int)number_format_array_.size() - 1;

	detect_format(number_format_array_.back());

}
number_format_state & odf_number_styles_context::add_or_find(int oox_num_fmt, std::wstring formatCode)
{
	const bool field_picture = oox_num_fmt < 0;
	if (oox_num_fmt < 0)
	{
		//not spreadsheet TODO - search by formatCode
		oox_num_fmt = 0xffff + named_link_map_.size();
	}	
	
	if (named_link_map_.count(oox_num_fmt) > 0)
	{
        return number_format_array_[named_link_map_.at(oox_num_fmt)];
	}
	else
	{
		create(oox_num_fmt, formatCode, field_picture);
		return number_format_array_.back();
	}
}

void odf_number_styles_context::process_styles(office_element_ptr root )
{
	for (size_t i = 0; i< number_format_array_.size(); i++)
	{
		create_style(number_format_array_[i]);

		for (size_t j = 0; j < section_styles_.size(); j++)
			root->add_child_element(section_styles_[j]);
		section_styles_.clear();

		root->add_child_element(styles_elments.back());
	}
}	

void odf_number_styles_context::create_style(number_format_state & state)
{
	office_element_ptr elm;

	// A fraction in one section goes the same way: create_number_style would write a whole number.
	if ((state.format_code.size() > 1 && is_number_type(state.ods_type)) ||
		(state.format_code.size() == 1 && state.ods_type == office_value_type::Float &&
		 is_fraction_section(state.format_code[0])))
		create_section_styles(state, elm);

	if (!elm) switch(state.ods_type)
	{
		case office_value_type::Float:		
		case office_value_type::Scientific:	
		case office_value_type::Fraction:	create_number_style		(state, elm);	break;
		case office_value_type::Currency:	create_currency_style	(state, elm);	break;
		case office_value_type::Percentage:	create_percentage_style	(state, elm);	break;
		case office_value_type::DateTime:	
											state.ods_type = office_value_type::Date;
		case office_value_type::Date:		
											create_date_style		(state, elm);	break;
		case office_value_type::Time:		create_time_style		(state, elm);	break;
		case office_value_type::Boolean:	create_boolean_style	(state, elm);	break;
		case office_value_type::String:		create_text_style		(state, elm);	break;
	}

	number_style_base* number_style_ = dynamic_cast<number_style_base*>(elm.get());
	if (number_style_)
	{
		number_style_->set_style_name(state.style_name);
	}
	
	styles_elments.push_back(elm);		
}

// A format with sections (positive;negative;zero) is written as LibreOffice does: one sub-style <name>P<n> per section but the
// last, and the last section as the style itself, with a style:map per sub-style. Each section keeps its colour and its sign.
void odf_number_styles_context::create_section_styles(number_format_state & state, office_element_ptr & main_elm)
{
	std::vector<format_section> sections;
	for (size_t i = 0; i < state.format_code.size() && i < 3; ++i)
		sections.push_back(parse_format_section(state.format_code[i]));

	size_t last = sections.size() - 1;
	const bool default_conditions = sections[0].condition.empty() && sections[last > 1 ? 1 : 0].condition.empty();
	// [>100]0;[<-100]-0: when the second of two sections has its own condition, the values that match neither condition
	// are shown as General (LibreOffice adds the same third section). Both sections become sub-styles with their own
	// condition, and the style itself is General.
	const bool general_rest = sections.size() == 2 && false == sections[1].condition.empty();

	std::vector<office_element_ptr> parts;
	std::vector<std::wstring> names;
	for (size_t i = 0; i <= last; ++i)
	{
		number_format_state part = state;
		part.format_code.assign(1, sections[i].code);

		office_element_ptr elm;
		// in the zero section of positive;negative;zero, '?' shows a blank (e.g. accounting formats show "-" for zero)
		create_section_part(part, state.ods_type, elm, !(i == 2 && default_conditions));

		number_style_base* style = dynamic_cast<number_style_base*>(elm.get());
		if (!style)
			return;

		if (false == sections[i].color.empty())
		{
			create_element(L"style", L"text-properties", style->style_text_properties_, odf_context_);
			if (style_text_properties* props = dynamic_cast<style_text_properties*>(style->style_text_properties_.get()))
				props->content_.fo_color_ = odf_types::color(sections[i].color);
		}
		std::wstring name = (i < last || general_rest) ? state.style_name + L"P" + std::to_wstring(i) : state.style_name;
		style->set_style_name(name);

		parts.push_back(elm);
		names.push_back(name);
	}

	if (general_rest)
	{
		office_element_ptr elm;
		create_element(L"number", L"number-style", elm, odf_context_);
		office_element_ptr elm_number;
		create_element(L"number", L"number", elm_number, odf_context_);
		number_style_base* style = dynamic_cast<number_style_base*>(elm.get());
		number_number* number = dynamic_cast<number_number*>(elm_number.get());
		if (!style || !number)
			return;
		number->number_min_integer_digits_ = 1;	// no decimal places: General
		elm->add_child_element(elm_number);
		style->set_style_name(state.style_name);

		parts.push_back(elm);
		names.push_back(state.style_name);
		last = parts.size() - 1;
	}

	number_style_base* main_style = dynamic_cast<number_style_base*>(parts[last].get());
	for (size_t i = 0; i < last; ++i)
	{
		std::wstring condition = sections[i].condition;
		if (condition.empty())
			condition = (last == 1) ? L"value()>=0" : (i == 0 ? L"value()>0" : L"value()<0");

		office_element_ptr map_elm;
		create_element(L"style", L"map", map_elm, odf_context_);
		if (style_map* map = dynamic_cast<style_map*>(map_elm.get()))
		{
			map->style_condition_ = condition;
			map->style_apply_style_name_ = names[i];
			main_style->style_map_.push_back(map_elm);
		}
		section_styles_.push_back(parts[i]);
	}
	main_elm = parts[last];
}

void odf_number_styles_context::create_section_part(number_format_state & part, office_value_type::type type,
													office_element_ptr & elm, bool question_marks_are_digits)
{
	// Each section shows its own currency, as in Excel and LibreOffice: a section with a [$<symbol>-...] token shows that
	// symbol, a section without one shows none and is written as a number style (a token without a symbol is left out).
	std::wstring symbol;
	unsigned int language_code = 0;
	size_t token_start = 0, token_end = 0;
	const bool has_token = section_currency(part.format_code[0], token_start, token_end, symbol, language_code);
	if (type == office_value_type::Currency || type == office_value_type::Float)
	{
		if (has_token && false == symbol.empty())
		{
			type = office_value_type::Currency;
			part.currency_str = symbol;
			part.language_code = language_code;
		}
		else
		{
			type = office_value_type::Float;
			if (has_token)
				part.format_code[0].erase(token_start, token_end - token_start + 1);
		}
	}

	// The token's position is only still valid for a currency style (a number style has it erased above).
	const bool keep_token = type == office_value_type::Currency && has_token;
	std::wstring prefix, inner_prefix, inner_suffix, suffix, core;
	if (!split_sign_literals(part.format_code[0], question_marks_are_digits,
							 keep_token ? token_start : std::wstring::npos, keep_token ? token_end : std::wstring::npos,
							 prefix, inner_prefix, inner_suffix, suffix, core))
	{
		const wchar_t* name = (type == office_value_type::Currency) ? L"currency-style"
							: (type == office_value_type::Percentage) ? L"percentage-style" : L"number-style";
		create_element(L"number", name, elm, odf_context_);

		if (type == office_value_type::Currency && elm)
		{
			// text, symbol, text: e.g. the zero section _-* "-"??\ [$€-407]_- shows "- €"
			auto add_text = [this, &elm](const std::wstring & literal)
			{
				if (literal.empty())
					return;
				office_element_ptr elm_text;
				create_element(L"number", L"text", elm_text, odf_context_);
				if (number_text* text = dynamic_cast<number_text*>(elm_text.get()))
					text->add_text(literal);
				elm->add_child_element(elm_text);
			};
			add_text(section_text(part.format_code[0].substr(0, token_start)));
			office_element_ptr elm_symbol;
			create_currency_symbol(part, elm_symbol);
			elm->add_child_element(elm_symbol);
			add_text(section_text(part.format_code[0].substr(token_end + 1)));
			return;
		}

		office_element_ptr elm_text;
		create_element(L"number", L"text", elm_text, odf_context_);
		if (number_text* text = dynamic_cast<number_text*>(elm_text.get()))
			text->add_text(section_text(part.format_code[0]));
		if (elm)
			elm->add_child_element(elm_text);
		return;
	}

	part.format_code[0] = core;
	fraction_parts fraction;
	if (type == office_value_type::Float && parse_fraction(core, fraction))
	{
		// # ?/? is a number:fraction, as LibreOffice writes it; as a number:number it would lose the fraction, and an
		// ODF reader that reads such a number without integer digits shows nothing at all.
		create_element(L"number", L"number-style", elm, odf_context_);
		office_element_ptr elm_fraction;
		create_element(L"number", L"fraction", elm_fraction, odf_context_);
		if (number_fraction* number = dynamic_cast<number_fraction*>(elm_fraction.get()))
		{
			number->number_min_integer_digits_ = fraction.integer_digits;
			if (fraction.grouping)
				number->number_grouping_ = true;
			number->number_min_numerator_digits_ = fraction.numerator_digits;
			number->number_min_denominator_digits_ = fraction.denominator_digits;
			number->number_denominator_value_ = fraction.denominator_value;
		}
		if (elm)
			elm->add_child_element(elm_fraction);
	}
	else switch (type)
	{
	case office_value_type::Currency:	create_currency_style	(part, elm);	break;
	case office_value_type::Percentage:	create_percentage_style	(part, elm);	break;
	default:							create_number_style		(part, elm);	break;
	}

	number_style_base* style = dynamic_cast<number_style_base*>(elm.get());
	if (!style)
		return;

	// Text between the currency symbol and the number goes right next to the number, into the text that already
	// separates them (the " " of create_currency_style) when there is one: [$€-413] -#,##0.00 -> "€", " -", number.
	if (false == inner_prefix.empty() || false == inner_suffix.empty())
	{
		size_t number = 0;
		while (number < style->content_.size() && (dynamic_cast<number_text*>(style->content_[number].get()) ||
												   dynamic_cast<number_currency_symbol*>(style->content_[number].get())))
			++number;
		for (int i = 0; i < 2 && number < style->content_.size(); ++i)
		{
			const std::wstring & literal = i == 0 ? inner_prefix : inner_suffix;
			if (literal.empty())
				continue;
			const size_t next = i == 0 ? number : number + 1;
			number_text* text = nullptr;
			if (i == 0 && number > 0)
				text = dynamic_cast<number_text*>(style->content_[number - 1].get());
			else if (i == 1 && next < style->content_.size())
				text = dynamic_cast<number_text*>(style->content_[next].get());
			if (text)
			{
				if (i == 0)	text->add_text(literal);
				else		text->add_text_front(literal);
				continue;
			}
			office_element_ptr elm_text;
			create_element(L"number", L"text", elm_text, odf_context_);
			if (number_text* new_text = dynamic_cast<number_text*>(elm_text.get()))
				new_text->add_text(literal);
			style->content_.insert(style->content_.begin() + next, elm_text);
			if (i == 0)
				++number;
		}
	}

	// The schema allows no two adjacent number:text elements: a prefix or suffix next to a text (e.g. the '%' of (0.00%))
	// goes into that text.
	for (int i = 0; i < 2; ++i)
	{
		const std::wstring & literal = i == 0 ? prefix : suffix;
		if (literal.empty())
			continue;

		number_text* text = nullptr;
		if (false == style->content_.empty())
			text = dynamic_cast<number_text*>((i == 0 ? style->content_.front() : style->content_.back()).get());
		if (text)
		{
			if (i == 0)	text->add_text_front(literal);
			else		text->add_text(literal);
			continue;
		}

		office_element_ptr elm_text;
		create_element(L"number", L"text", elm_text, odf_context_);
		if (number_text* new_text = dynamic_cast<number_text*>(elm_text.get()))
			new_text->add_text(literal);

		if (i == 0)	style->content_.insert(style->content_.begin(), elm_text);
		else		style->content_.push_back(elm_text);
	}
}

void odf_number_styles_context::create_number_style(number_format_state & state, office_element_ptr & root_elm)
{
	create_element(L"number", L"number-style", root_elm, odf_context_);

	if (false == state.format_code.empty())
	{
		office_element_ptr elm;
	
		create_numbers(state, elm, root_elm);
	}
}
// Position of the exponent marker (E+, E-, e+ or e-) of a scientific format code, or npos. Bracketed tokens,
// quoted text and the character after _, * or a backslash are literal parts of the code and are skipped, as
// in create_numbers; the marker must follow a digit placeholder.
static size_t find_exponent(const std::wstring& code)
{
	bool bracket_closed = true, quote_closed = true;
	bool placeholder_seen = false;
	for (size_t i = 0; i < code.size(); ++i)
	{
		if ((code[i] == L'[' && bracket_closed) || (code[i] == L'"' && quote_closed))
		{
			const bool bracket = code[i] == L'[';
			const size_t end = code.find(bracket ? L']' : L'"', i + 1);
			if (end != std::wstring::npos)
			{
				i = end;
				continue;
			}
			(bracket ? bracket_closed : quote_closed) = false;
		}
		else if (code[i] == L'_' || code[i] == L'*' || code[i] == L'\\')
		{
			++i;
			continue;
		}
		else if (code[i] == L'#' || code[i] == L'0' || code[i] == L'?')
		{
			placeholder_seen = true;
		}
		else if ((code[i] == L'E' || code[i] == L'e') && placeholder_seen &&
				 i + 1 < code.size() && (code[i + 1] == L'+' || code[i + 1] == L'-'))
		{
			return i;
		}
	}
	return std::wstring::npos;
}
void odf_number_styles_context::create_numbers(number_format_state& state, office_element_ptr& elm, office_element_ptr& root_elm)
{
	_CP_OPT(int) min_digit, min_decimal;
	_CP_OPT(int) separate;

	// Scientific codes: the mantissa ends at the exponent marker. The digit placeholders after the decimal
	// point (all of them, and the ones left when the trailing # and ? are dropped), the ones after the marker,
	// and whether the marker forces the sign (E+) or shows only a minus (E-), as LibreOffice exports them.
	const bool scientific = state.ods_type == office_value_type::Scientific;
	size_t exponent_pos = std::wstring::npos;
	int decimal_placeholders = 0, optional_decimal_tail = 0, exponent_digits = 0;
	bool forced_exponent_sign = true;

	// Escaped characters between the integer digits (the space of #\ ##0.0), each with the number of
	// integer digit placeholders to its left, and the number of integer digit placeholders in total.
	std::vector<std::pair<std::wstring, int>> embedded_texts;
	int integer_digits = 0;

	switch (state.ods_type)
	{
	case office_value_type::Currency:
	case office_value_type::Percentage:
	case office_value_type::Float:		create_element(L"number", L"number", elm, odf_context_); break;
	case office_value_type::Scientific:	create_element(L"number", L"scientific-number", elm, odf_context_); break;
	case office_value_type::Fraction:	create_element(L"number", L"fraction", elm, odf_context_); break;
	}

	office_element_ptr elm_text;

	bool bText = false;
	int indText = -1;
	int indNumber = -1;

	if (state.format_code[0].empty())
	{
		//format not defined .. default
		min_digit = 1;
	}
	else
	{
		std::vector<std::wstring> splits;
		boost::algorithm::split(splits, state.format_code[0], boost::algorithm::is_any_of(L"\\"), boost::algorithm::token_compress_on);

		for (size_t i = 0; i < splits.size(); i++)
		{
			if (std::wstring::npos != splits[i].find(L"\""))
			{
				bText = true;
				indText = (int)i;
				break;
			}
		}
		for (size_t i = 0; i < splits.size(); i++)
		{
			if (i != indText)
			{
				indNumber = (int)i;
				break;
			}
		}

		if (indNumber < 0)
			indNumber = 0;

		// split by space, find #0 - use it ... ???? 
		std::wstring str1;
		boost::wregex re1(L"([^#0.,]+)");

		// Bracketed tokens ([$-10409], [Color10]), quoted text and the character after _, * or a backslash
		// are literal parts of the code: their zeros, points and commas are not digit placeholders.
		// A plain scan, not a regex: an unclosed '[' or '"' must not cost a rescan of the rest of the
		// code, so once no closer is left it is not searched for again.
		// The whole first section is scanned, not only its part before the first '\': in #\ ##0.0 the
		// digits and decimals follow the escaped space.
		const std::wstring& code = state.format_code[0];
		bool bracket_closed = true, quote_closed = true;
		bool in_integer = true;
		if (scientific)
			exponent_pos = find_exponent(code);
		for (size_t i = 0; i < code.size(); ++i)
		{
			if (i == exponent_pos)
			{
				forced_exponent_sign = code[i + 1] == L'+';
				in_integer = false;
				++i;
				continue;
			}
			if ((code[i] == L'[' && bracket_closed) || (code[i] == L'"' && quote_closed))
			{
				const bool bracket = code[i] == L'[';
				const size_t end = code.find(bracket ? L']' : L'"', i + 1);
				if (end != std::wstring::npos)
				{
					i = end;
					continue;
				}
				(bracket ? bracket_closed : quote_closed) = false;
			}
			else if (code[i] == L'_' || code[i] == L'*')
			{
				++i;
				continue;
			}
			else if (code[i] == L'\\')
			{
				if (i + 1 < code.size() && in_integer && integer_digits > 0)
				{
					if (!embedded_texts.empty() && embedded_texts.back().second == integer_digits)
						embedded_texts.back().first += code[i + 1];
					else
						embedded_texts.emplace_back(std::wstring(1, code[i + 1]), integer_digits);
				}
				++i;
				continue;
			}
			const bool placeholder = code[i] == L'#' || code[i] == L'0' || code[i] == L'?';
			if (exponent_pos != std::wstring::npos && i > exponent_pos)
			{
				if (placeholder)
					++exponent_digits;
				continue;
			}
			if (code[i] == L'.')
				in_integer = false;
			else if (in_integer && placeholder)
				++integer_digits;
			else if (placeholder)
			{
				++decimal_placeholders;
				optional_decimal_tail = code[i] == L'0' ? 0 : optional_decimal_tail + 1;
			}
			str1 += code[i];
		}
		str1 = boost::regex_replace(str1, re1, L"", boost::match_default | boost::format_all);

		size_t pos_separate_1000 = str1.find(L",");
		size_t pos_separate_decimal = str1.find(L".");

		if (pos_separate_decimal != std::wstring::npos)
		{
			std::wstring str2;
			boost::wregex re2(L"([^0]+)");

			str2 = boost::regex_replace(str1.substr(pos_separate_decimal), re2, L"", boost::match_default | boost::format_all);

			if (false == str2.empty())
				min_decimal = str2.length();

			str1 = str1.substr(0, pos_separate_decimal);
		}
		else
		{
			min_decimal = 0;
		}
		{
			std::wstring str2;
			boost::wregex re2(L"([^0]+)");

			str2 = boost::regex_replace(str1, re2, L"", boost::match_default | boost::format_all);

			if (false == str2.empty())
				min_digit = str2.length();
		}
		if (pos_separate_1000 != std::wstring::npos)
		{
			separate = str1.length() - pos_separate_1000 - 1;
		}

		if (bText && root_elm)
		{
			int res1 = (int)splits[indText].find(L"\"");
			int res2 = (int)splits[indText].find(L"\"", res1 + 1);

			if (res2 > 0)
			{
				std::wstring text = splits[indText].substr(res1 + 1, res2 - res1 - 1);

				if (!text.empty())
				{
					if (indText < indNumber) text = text + L" ";
					else					 text = L" " + text;

					create_element(L"number", L"text", elm_text, odf_context_);
					number_text* number_text_ = dynamic_cast<number_text*>(elm_text.get());

					if (number_text_)
						number_text_->add_text(text);
				}
			}
		}
	}

	number_number* number_ = dynamic_cast<number_number*>(elm.get());
	if (number_)
	{
		number_->number_min_integer_digits_ = min_digit;
		number_->number_decimal_places_ = min_decimal.get_value_or(0);

		if (separate)
			number_->number_grouping_ = true;

		// number:position counts the integer digits to the right of the text, as LibreOffice writes it.
		// A text after the last integer digit (before the decimal point, among the decimals or at the end)
		// has no place inside the number and is left out, as before; LibreOffice writes position 0 or less.
		for (const std::pair<std::wstring, int>& embedded : embedded_texts)
		{
			const int position = integer_digits - embedded.second;
			if (position <= 0)
				continue;

			office_element_ptr elm_embedded;
			create_element(L"number", L"embedded-text", elm_embedded, odf_context_);
			number_embedded_text* embedded_text_ = dynamic_cast<number_embedded_text*>(elm_embedded.get());
			if (!embedded_text_)
				continue;

			embedded_text_->number_position_ = position;
			embedded_text_->add_text(embedded.first);
			number_->add_child_element(elm_embedded);
		}
	}
	number_scientific_number* scientific_ = dynamic_cast<number_scientific_number*>(elm.get());
	if (scientific_)
	{
		// min-integer-digits counts the integer zeros, exponent-interval all integer placeholders (3 in the
		// engineering notation ##0.0E+0), as LibreOffice writes them.
		scientific_->number_min_integer_digits_ = min_digit.get_value_or(0);
		scientific_->number_decimal_places_ = decimal_placeholders;
		scientific_->number_min_decimal_places_ = decimal_placeholders - optional_decimal_tail;
		scientific_->number_min_exponent_digits_ = exponent_digits;
		if (integer_digits > 0)
			scientific_->number_exponent_interval_ = integer_digits;
		scientific_->number_forced_exponent_sign_ = forced_exponent_sign;

		if (separate)
			scientific_->number_grouping_ = true;
	}
	number_fraction* fraction_ = dynamic_cast<number_fraction*>(elm.get());
	if (fraction_)
	{
		fraction_->number_min_integer_digits_ = 0;
		fraction_->number_min_numerator_digits_ = min_digit;
		fraction_->number_min_denominator_digits_ = min_digit;

		if (separate)
			fraction_->number_grouping_ = true;
	}
	if (root_elm)
	{
		if (bText)
		{
			if (indText < indNumber)
			{
				root_elm->add_child_element(elm_text);
				root_elm->add_child_element(elm);
			}
			else
			{
				root_elm->add_child_element(elm);
				root_elm->add_child_element(elm_text);
			}
		}
		else
		{
			root_elm->add_child_element(elm);
		}
	}
}
void odf_number_styles_context::create_percentage_style(number_format_state & state, office_element_ptr & root_elm)
{
	create_element(L"number", L"percentage-style", root_elm, odf_context_);
	
	office_element_ptr elm;

    office_element_ptr empty;
    create_numbers(state, elm, empty);
	root_elm->add_child_element(elm); 

	office_element_ptr elm_text;
	create_element(L"number", L"text", elm_text, odf_context_);
	number_text* number_text_ = dynamic_cast<number_text*>(elm_text.get());
	if (number_text_)number_text_->add_text(L"%"); 	

	root_elm->add_child_element(elm_text);
	styles_elments.push_back(elm_text);
}

void odf_number_styles_context::create_currency_style(number_format_state & state, office_element_ptr & root_elm)
{
	create_element(L"number", L"currency-style", root_elm, odf_context_);
	{
		int res4 = (int)state.format_code[0].rfind(L"]");
		// The '[' that opens the last bracketed token: a literal '[' after it
		// (escaped or quoted text) would make the erase range below run backwards.
		int res1 = (int)state.format_code[0].rfind(L"[", res4 >= 0 ? (size_t)res4 : std::wstring::npos);
        int res2 = (int)state.format_code[0].rfind(L"#");
        int res3 = (int)state.format_code[0].rfind(L"0");

		if (res1 >= 0 && res4 >= 0)
		{
			state.format_code[0].erase(state.format_code[0].begin() + res1, state.format_code[0].begin() + res4 + 1);
			
			std::vector<std::wstring> tmp;
			boost::algorithm::split(tmp, state.format_code[0], boost::algorithm::is_any_of(L"\\"), boost::algorithm::token_compress_on);
			for (size_t i = 0; i < tmp.size(); ++i)
			{
				if (!tmp[i].empty())
				{
					state.format_code[0] = tmp[i];
					break;
				}
			}
		}
		office_element_ptr elm_symbol;
		create_currency_symbol(state, elm_symbol);
		styles_elments.push_back(elm_symbol);
///////////////////
		office_element_ptr elm_number;
        office_element_ptr empty;
        create_numbers(state, elm_number, empty);
//////////////////////////////////////////
		office_element_ptr elm_text;
		create_element(L"number", L"text", elm_text, odf_context_);
		number_text* number_text_ = dynamic_cast<number_text*>(elm_text.get());		
		if (number_text_) number_text_->add_text(L" "); 
		styles_elments.push_back(elm_text);
////////////////////////////////////////////
		if (res1 > res2 || res1 > res3)
		{
			root_elm->add_child_element(elm_number);  
			root_elm->add_child_element(elm_text);
			root_elm->add_child_element(elm_symbol);
		}
		else
		{
			root_elm->add_child_element(elm_symbol);
			root_elm->add_child_element(elm_text);
			root_elm->add_child_element(elm_number);  
		}
	}
}

void odf_number_styles_context::create_currency_symbol(const number_format_state & state, office_element_ptr & elm_symbol)
{
	std::wstring number_country, number_language;

	for (long i = 0; state.language_code > 0 && i < sizeof(LanguageCodeTable) / sizeof(def_language_code); i++)
	{
		if (LanguageCodeTable[i].id == state.language_code)
		{
			number_country = LanguageCodeTable[i].country_code;
			number_language = LanguageCodeTable[i].language_code;
			break;
		}
	}
	create_element(L"number", L"currency-symbol", elm_symbol, odf_context_);

	number_currency_symbol* number_currency_symbol_ = dynamic_cast<number_currency_symbol*>(elm_symbol.get());
	if (number_currency_symbol_)
	{
		if (false == number_country.empty())
		{
			number_currency_symbol_->number_country_ = number_country;
		}
		if (number_language.length()>0)
		{
			number_currency_symbol_->number_language_ = number_language;
		}
		number_currency_symbol_->add_text(state.currency_str);
	}
}

void odf_number_styles_context::create_date_style(number_format_state & state, office_element_ptr & root_elm)
{
	create_element(L"number", L"date-style", root_elm, odf_context_);
	number_date_style *date_ = dynamic_cast<number_date_style*>(root_elm.get());

	std::wstring number_country, number_language;

	for (long i = 0; state.language_code > 0 && i < sizeof(LanguageCodeTable) / sizeof(def_language_code); i++)
	{
		if (LanguageCodeTable[i].id == state.language_code)
		{
			number_country = LanguageCodeTable[i].country_code;
			number_language = LanguageCodeTable[i].language_code;
			break;
		}
	}
	if (false == number_country.empty())
	{
		date_->common_data_style_attlist_.number_country_ = number_country;
	}
	if (number_language.length() > 0)
	{
		date_->common_data_style_attlist_.number_language_ = number_language;
	}
//---------------------------------------------------------------------------------
	std::wstring s = state.format_code[0];

	// The locale in front ([$-409]mmmm) is read in detect_format. The regex below drops it when a separator follows the
	// first part, but a format with one part would keep it in that part and get the wrong length (mmmm as "Jun").
	size_t locale_end = 0;
	while (s.compare(locale_end, 2, L"[$") == 0)
	{
		const size_t close = s.find(L']', locale_end + 2);
		if (close == std::wstring::npos)
			break;
		locale_end = close + 1;
	}
	s.erase(0, locale_end);

	boost::wregex re(L"([mMdDyYhHsS^(AM)^(PM)^(am)^(pm)]+)([^m^M^d^D^y^Y^h^H^s^S^(AM)^(PM)^(am)^(pm)]+)");

	// Quoted text ("Stand: ", " de ") and backslash-escaped characters (\h, \.) are literal: they have no date or time
	// part, and they are written as they are shown, without the quotes and backslashes. Each run of literal text is one
	// token of its own; the code between them is split by the regex above into runs of format letters and of
	// separators. The regex drops the text in front of its first match; that text is kept after literal text ("x"-dd)
	// and dropped only at the start of the format, as before.
	std::list<std::wstring> result;
	std::vector<bool> token_literal;
	std::wstring literal_run, unquoted;
	static const std::wstring format_letters(L"mMdDyYhHsS^()APap"); // the characters of the first group of re
	auto add_unquoted = [&]()
	{
		if (unquoted.empty()) return;
		std::wstring::const_iterator last = unquoted.cbegin();
		for (boost::wsregex_iterator m(unquoted.cbegin(), unquoted.cend(), re), end; m != end; ++m)
		{
			if ((*m)[0].first != last && false == result.empty())
			{
				result.push_back(std::wstring(last, (*m)[0].first));
				token_literal.push_back(false);
			}
			result.push_back((*m)[1].str());
			token_literal.push_back(false);
			result.push_back((*m)[2].str());
			token_literal.push_back(false);
			last = (*m)[0].second;
		}
		// Without a match (one run of format letters with nothing after it), separators in front of the run follow
		// literal text (mmmm" de" yyyy): they become a token of their own, so that the run alone gives the part and
		// its length (yy is a short year).
		if (last == unquoted.cbegin() && false == result.empty())
		{
			std::wstring::const_iterator run = last;
			while (run != unquoted.cend() && std::wstring::npos == format_letters.find(*run))
				++run;
			if (run != last && run != unquoted.cend())
			{
				result.push_back(std::wstring(last, run));
				token_literal.push_back(false);
				last = run;
			}
		}
		result.push_back(std::wstring(last, unquoted.cend()));
		token_literal.push_back(false);
		unquoted.clear();
	};
	auto add_literal = [&]()
	{
		if (literal_run.empty()) return;
		result.push_back(literal_run);
		token_literal.push_back(true);
		literal_run.clear();
	};
	bool quoted = false, escaped = false;
	for (const wchar_t c : s)
	{
		if (escaped)			{ literal_run += c; escaped = false; }
		else if (quoted)		{ if (c == L'"') quoted = false; else literal_run += c; }
		else if (c == L'\\')	{ add_unquoted(); escaped = true; }
		else if (c == L'"')	{ add_unquoted(); quoted = true; }
		else					{ add_literal(); unquoted += c; }
	}
	add_unquoted();
	add_literal();

	// m and mm are minutes when the next date or time part is seconds, or when hours come before them (or seconds that
	// follow no minutes); otherwise, and always for mmm and longer, they are the month. The editor (sdkjs) reads format
	// codes the same way: mm-dd-yy and mmm-yy start with the month, h:mm and mm:ss hold minutes.
	// A Word field picture (DATE \@ "dd.MM.yyyy HH:mm") decides by case instead, as Word does: M is the month, m the
	// minutes.
	// The parts are runs of the same format letter, so hhmm holds hours and minutes. Literal tokens have no part.
	auto lower = [](const wchar_t c) -> wchar_t { return (c >= L'A' && c <= L'Z') ? c - L'A' + L'a' : c; };
	std::vector<wchar_t> runs;		// 'm' (month or minutes), 'h', 's', 'd' or 'y'; 'm' becomes 'M' (month) or 'n' (minutes)
	std::vector<size_t> run_lengths;
	std::vector<bool> run_upper;		// the run is of upper-case letters (M in a field picture is the month)
	std::vector<size_t> token_month_run; // the first m run of each token, or npos
	size_t t = 0;
	for (const std::wstring & letters : result)
	{
		size_t month_run = std::wstring::npos;
		if (false == token_literal[t++] &&
			std::wstring::npos == letters.find(L"AM") && std::wstring::npos == letters.find(L"am") &&
			std::wstring::npos == letters.find(L"PM") && std::wstring::npos == letters.find(L"pm"))
		{
			for (size_t i = 0, j = 0; i < letters.length(); i = j)
			{
				const wchar_t letter = lower(letters[i]);
				for (j = i + 1; j < letters.length(); ++j)
					if (state.field_picture ? letters[j] != letters[i] : lower(letters[j]) != letter) break;

				if (letter != L'm' && letter != L'h' && letter != L's' && letter != L'd' && letter != L'y') continue;

				if (letter == L'm' && month_run == std::wstring::npos) month_run = runs.size();
				runs.push_back(letter);
				run_lengths.push_back(j - i);
				run_upper.push_back(letters[i] != letter);
			}
		}
		token_month_run.push_back(month_run);
	}

	for (size_t n = 0; n < runs.size(); ++n)
	{
		if (runs[n] != L'm') continue;

		if (state.field_picture)
		{
			runs[n] = run_upper[n] ? L'M' : L'n';
			continue;
		}

		bool minutes = false;
		if (run_lengths[n] <= 2)
		{
			if (n + 1 < runs.size())
				minutes = runs[n + 1] == L's';

			bool seconds_before = false;
			for (size_t j = n; false == minutes && j-- > 0;)
			{
				if (runs[j] == L'h')
				{
					minutes = true;
					break;
				}
				if (runs[j] == L's')
				{
					seconds_before = true;
				}
				else if (runs[j] == L'n' || runs[j] == L'M') // minutes or month resolved before
				{
					if (runs[j] == L'n') seconds_before = false;
					break;
				}
				else if (seconds_before)
				{
					break;
				}
			}
			minutes = minutes || seconds_before;
		}
		runs[n] = minutes ? L'n' : L'M';
	}

	size_t sz = 0;
	
	bool bTime = false;
	bool bAM = false;

	size_t n = 0;
	for (std::list<std::wstring>::iterator i = result.begin(); i != result.end(); ++i)
	{
		office_element_ptr elm;
		s = *i;
		const bool month = token_month_run[n] != std::wstring::npos && runs[token_month_run[n]] == L'M';
		const bool literal = token_literal[n];
		++n;
		if (s.empty()) continue;

		sz = s.length();

		if (literal)
		{
			create_element(L"number", L"text", elm, odf_context_);
			number_text* number_text_ = dynamic_cast<number_text*>(elm.get());
			if (number_text_) number_text_->add_text(s);
		}
		else if (std::wstring::npos != s.find(L"AM") || std::wstring::npos != s.find(L"am"))
		{
			bAM = true;
		}
		else if (std::wstring::npos != s.find(L"PM") || std::wstring::npos != s.find(L"pm"))
		{
			if (bAM)
			{
				create_element(L"number", L"am-pm", elm, odf_context_);
				bAM = false;
			}
		}
		else if (std::wstring::npos != s.find(L"m") || std::wstring::npos != s.find(L"M"))
		{
			if (month)
			{
				create_element(L"number", L"month", elm, odf_context_);
				number_month* number_month_ = dynamic_cast<number_month*>(elm.get());

				if (number_month_ && sz > 2)number_month_->number_textual_ = true;
				if (sz == 1 || sz == 3) number_month_->number_style_ = L"short";
				if (sz == 2 || sz == 4) number_month_->number_style_ = L"long";
			}
			else
			{
				// mm, hh and ss show two digits, as in create_time_style(); without number:style ODF shows one (9:5)
				create_element(L"number", L"minutes", elm, odf_context_);
				number_minutes* number_minutes_ = dynamic_cast<number_minutes*>(elm.get());
				if (number_minutes_)
				{
					if (sz == 1) number_minutes_->number_style_ = L"short";
					if (sz == 2) number_minutes_->number_style_ = L"long";
				}
			}
		}
		else if (std::wstring::npos != s.find(L"h") || std::wstring::npos != s.find(L"H"))
		{
			bTime = true;

			create_element(L"number", L"hours", elm, odf_context_);
			number_hours* number_hours_ = dynamic_cast<number_hours*>(elm.get());
			if (number_hours_)
			{
				if (sz == 1) number_hours_->number_style_ = L"short";
				if (sz == 2) number_hours_->number_style_ = L"long";
			}
		}
		else if (std::wstring::npos != s.find(L"s") || std::wstring::npos != s.find(L"S"))
		{
			bTime = true;

			create_element(L"number", L"seconds", elm, odf_context_);
			number_seconds* number_seconds_ = dynamic_cast<number_seconds*>(elm.get());
			if (number_seconds_)
			{
				if (sz == 1) number_seconds_->number_style_ = L"short";
				if (sz == 2) number_seconds_->number_style_ = L"long";
			}
		}
		else if (std::wstring::npos != s.find(L"d") || std::wstring::npos != s.find(L"D"))
		{
			bTime = false;
			
			if (sz < 3)
			{
				create_element(L"number", L"day", elm, odf_context_);
				number_day* number_day_ = dynamic_cast<number_day*>(elm.get());
				if (number_day_)
				{
					if (sz == 1) number_day_->number_style_ = L"short";
					if (sz == 2) number_day_->number_style_ = L"long";
				}
			}
			else
			{
				bTime = false;
				
				create_element(L"number", L"day-of-week", elm, odf_context_);
				number_day_of_week* number_day_of_week_ = dynamic_cast<number_day_of_week*>(elm.get());
				if (number_day_of_week_)
				{
					if (sz == 3) number_day_of_week_->number_style_ = L"short";
					if (sz == 4) number_day_of_week_->number_style_ = L"long";
				}
			}
		}
		else if (std::wstring::npos != s.find(L"y") || std::wstring::npos != s.find(L"Y"))
		{
			bTime = false;

			create_element(L"number", L"year", elm, odf_context_);
			number_year* number_year_ = dynamic_cast<number_year*>(elm.get());
			if (number_year_)
			{
				if (sz < 3)	number_year_->number_style_ = L"short";
				else		number_year_->number_style_ = L"long";
			}
		}
		else if (!bAM) // there is no am/pm separator in LibreOffice
		{	//////////////////// divider ////////////////////
			if(sz > 1) 
			{
				//Remove the "extra" slashes
				XmlUtils::replace_all( s, L"\\", L"");
			}
			create_element(L"number", L"text", elm, odf_context_);
			number_text* number_text_ = dynamic_cast<number_text*>(elm.get());
			if (number_text_)number_text_->add_text(s); 	
		}
		if (elm)
		{
			root_elm->add_child_element(elm);
			styles_elments.push_back(elm);

		}
	}
}

namespace
{
	// h, hh, M, SS, AM, pm ...: a part of a time format code in any case, as opposed to literal text
	bool is_time_code(const std::wstring& lower)
	{
		if (lower == L"am" || lower == L"pm")
			return true;
		if (lower.empty() || (lower[0] != L'h' && lower[0] != L'm' && lower[0] != L's'))
			return false;
		return lower.find_first_not_of(lower[0]) == std::wstring::npos;
	}

	// U+4E0A U+5348 / U+4E0B U+5348 outside "..." is Excel's Chinese AM/PM marker (the built-in formats 55 and 56 for
	// zh-cn start with it). It becomes ""AM/PM"": the empty quotes keep AM and PM apart from letters next to them
	// (PMh would be one run of letters) and show nothing. The character after '\\', '_' or '*' is copied as it is.
	std::wstring cjk_am_pm_marker(const std::wstring& code)
	{
		static const std::wstring marker = L"\u4e0a\u5348/\u4e0b\u5348";
		std::wstring out;
		bool in_quotes = false;
		for (size_t i = 0; i < code.size(); ++i)
		{
			const wchar_t c = code[i];
			if (c == L'"')
				in_quotes = !in_quotes;
			else if (!in_quotes && (c == L'\\' || c == L'_' || c == L'*') && i + 1 < code.size())
			{
				out += c;
				out += code[++i];
				continue;
			}
			else if (!in_quotes && code.compare(i, marker.size(), marker) == 0)
			{
				out += L"\"\"AM/PM\"\"";
				i += marker.size() - 1;
				continue;
			}
			out += c;
		}
		return out;
	}
}

void odf_number_styles_context::create_time_style(number_format_state & state, office_element_ptr & root_elm)
{
	create_element(L"number", L"time-style", root_elm, odf_context_);
	
	// state.language_code == L"F400")//System time format
	std::wstring s = cjk_am_pm_marker(state.format_code[0]);

	// Tokens: each match of re gives a run of letters and the run of separators after it ('_' is a separator: Excel's
	// padding, ss_)). The text between two matches (before the first one, or a letter run followed by a digit) is a
	// gap: it is still read for quotes and backslashes, so "UTC+1 "hh:mm:ss or [$-F400]"x"hh:mm:ss close their quotes.
	// Its quoted or escaped characters are shown, and so is its unquoted text outside [...] except ASCII letters, digits
	// and '*' ("10" h:mm keeps its space, a leading - or other CJK text stays); a locale prefix like [$-407] stays out. The
	// text after the last match is split into runs of letters and runs of other characters.
	struct time_token
	{
		std::wstring text;
		bool gap;
	};
	boost::wregex re(L"([a-zA-Z]+)([\\W_]+)");
	std::list<time_token> result;
	std::wstring::const_iterator last = s.begin();
	for (boost::wsregex_iterator m(s.begin(), s.end(), re), end; m != end; ++m)
	{
		if ((*m)[0].first != last)
			result.push_back({std::wstring(last, (*m)[0].first), true});
		result.push_back({(*m)[1].str(), false});
		result.push_back({(*m)[2].str(), false});
		last = (*m)[0].second;
	}
	const bool b = !result.empty();	// no match at all: no time parts (as before)
	for (std::wstring::const_iterator run = last; b && run != s.end(); )
	{
		const bool alpha = (*run >= L'a' && *run <= L'z') || (*run >= L'A' && *run <= L'Z');
		std::wstring::const_iterator next = run;
		while (next != s.end() && alpha == ((*next >= L'a' && *next <= L'z') || (*next >= L'A' && *next <= L'Z')))
			++next;
		result.push_back({std::wstring(run, next), false});
		run = next;
	}

	size_t sz=0;
	bool in_quotes = false;	// inside "..." of the format code
	bool escaped = false;	// the previous separator ended with an unescaped backslash
	bool pad = false;		// the previous separator ended with an unquoted '_': the next character is shown as one space
	// The last number:text written, while its last character came from "..." or after a backslash: text that goes on
	// with a quoted or escaped character is added to it, so one quoted or escaped run ("AM/PM", \A\/\P) is one
	// number:text, as ODF readers expect for literal text. Unquoted text (A/P) is not joined: it stays the code it was.
	number_text* literal_text = NULL;
	for (std::list<time_token>::iterator it = result.begin(); it != result.end(); ++it)
	{
		office_element_ptr elm;
		bool first_literal = false;	// the first and the last character shown come from "..." or after a backslash
		bool last_literal = false;
		std::wstring& tok = it->text;
		const bool gap = it->gap;
		// the tokens are runs of letters and runs of separators; letters inside "..." or one letter after "\" are literal text
		bool letters = !gap && !tok.empty() && ((tok[0] >= L'a' && tok[0] <= L'z') || (tok[0] >= L'A' && tok[0] <= L'Z'));
		// _x pads with the width of x (ss_)): a padded letter is no time part, it goes through the separator loop as one space
		if (letters && pad && !in_quotes)
		{
			if (tok.length() > 1)
			{
				result.insert(std::next(it), time_token{tok.substr(1), false});
				tok.erase(1);
			}
			letters = false;
		}
		// a backslash escapes one letter only (hh\hmm:ss): the rest of the run is read as usual in the next round
		if (letters && escaped && !in_quotes && tok.length() > 1)
		{
			result.insert(std::next(it), time_token{tok.substr(1), false});
			tok.erase(1);
		}
		const bool literal = gap || (letters && (in_quotes || (escaped && tok.length() == 1)));
		std::wstring separator;	// a run of separators as shown: no quotes around a literal, no escaping backslash
		if (!letters)
		{
			int brackets = 0;	// [...] of a gap ([$-407], a colour or a condition) stays out
			for (wchar_t c : tok)
			{
				const size_t shown = separator.size();
				const bool quoted_or_escaped = in_quotes || escaped;
				if (in_quotes)
				{
					if (c == L'"')
						in_quotes = false;
					else
						separator += c;
				}
				else if (escaped)	// the character after a backslash is text as it is, a quote or a backslash too
				{
					separator += c;
					escaped = false;
				}
				else if (pad)
				{
					separator += L' ';
					pad = false;
				}
				else if (c == L'\\')
					escaped = true;
				else if (c == L'"')
					in_quotes = true;
				else if (c == L'_')
					pad = true;
				else if (!gap)
					separator += c;
				else if (c == L'[')
					++brackets;
				else if (c == L']' && brackets > 0)
					--brackets;
				else if (brackets == 0 && c != L'*' && !((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9')))
					separator += c;	// unquoted text of a gap outside [...]: no ASCII letter or digit (F400), no '*' fill
				if (separator.size() > shown)
				{
					if (shown == 0)
						first_literal = quoted_or_escaped;
					last_literal = quoted_or_escaped;
				}
			}
			if (separator.empty())
				continue;	// only quotes, a backslash or a '_', or a gap with nothing shown
		}
		else
		{
			escaped = false;
			first_literal = last_literal = literal;
		}

		// HH:MM:SS and AM/PM are time parts too (GetLower returns the lower-case copy); other letters stay as they are
		const std::wstring lower = XmlUtils::GetLower(tok);
		s = letters ? ((!literal && is_time_code(lower)) ? lower : tok) : separator;
		sz = s.length();
		if (literal_text && first_literal)	// only text starts with a quoted or escaped character
		{
			literal_text->add_text(s);	// goes on with the quoted or escaped run before it
			if (!last_literal)
				literal_text = NULL;
			continue;
		}
		if (literal)
		{
			create_element(L"number", L"text", elm, odf_context_);
			number_text* number_text_ = dynamic_cast<number_text*>(elm.get());
			if (number_text_)number_text_->add_text(s);
			literal_text = last_literal ? number_text_ : NULL;
		}
		else if (std::wstring::npos != s.find(L"h"))
		{
			create_element(L"number", L"hours", elm, odf_context_);
			number_hours* number_hours_ = dynamic_cast<number_hours*>(elm.get());		
			if (number_hours_)
			{
				if (sz == 1) number_hours_->number_style_ = L"short";
				if (sz == 2) number_hours_->number_style_ = L"long";
			}
		}
		else if (std::wstring::npos != s.find(L"am"))  //unnecessary..
		{
			create_element(L"number", L"am-pm", elm, odf_context_);

			// am/pm is one marker: its "/" is no text of its own
			std::list<time_token>::iterator slash = it;
			if (++slash != result.end() && slash->text == L"/")
			{
				std::list<time_token>::iterator pm = slash;
				if (++pm != result.end() && XmlUtils::GetLower(pm->text) == L"pm")
					it = pm;
			}
		}
		else if (std::wstring::npos != s.find(L"m") && std::wstring::npos == s.find(L"am") && std::wstring::npos == s.find(L"pm")) 
		{
			create_element(L"number", L"minutes", elm, odf_context_);
			number_minutes* number_minutes_ = dynamic_cast<number_minutes*>(elm.get());
			if (number_minutes_)
			{
				if (sz == 1)number_minutes_->number_style_ = L"short";
				if (sz == 2)number_minutes_->number_style_ = L"long";
			}
		}
		else if (std::wstring::npos != s.find(L"s"))
		{
			create_element(L"number", L"seconds", elm, odf_context_);
			number_seconds* number_seconds_ = dynamic_cast<number_seconds*>(elm.get());
			if (number_seconds_)
			{
				if (sz == 1)	number_seconds_->number_style_ = L"short";
				if (sz == 2)	number_seconds_->number_style_ = L"long";
				//number_decimal_places_
			}
		}
		else if (std::wstring::npos == s.find(L"pm"))//that's how the format is divided .. and we don't need this text
		{
		//////////////////// divider ////////////////////
			// escaping backslashes are already gone: a backslash left here is text
			create_element(L"number", L"text", elm, odf_context_);
			number_text* number_text_ = dynamic_cast<number_text*>(elm.get());
			if (number_text_)number_text_->add_text(s); 
			literal_text = last_literal ? number_text_ : NULL;
		}
		if (elm)
		{
			root_elm->add_child_element(elm);
			styles_elments.push_back(elm);
		}
		if (!dynamic_cast<number_text*>(elm.get()))
			literal_text = NULL;	// a time part (or nothing) in between: the next text starts a new number:text
	}
}

void odf_number_styles_context::create_boolean_style(number_format_state & state, office_element_ptr & root_elm)
{
	create_element(L"number", L"boolean-style", root_elm, odf_context_);
}

void odf_number_styles_context::create_text_style(number_format_state & state, office_element_ptr & root_elm)
{
	create_element(L"number", L"text-style", root_elm, odf_context_);
}
static std::wstring replace_unwanted(boost::wsmatch const & what)
{
	return L"";
}
// mmmm, yyyy, dddd, m月: a date format with only one date part (a run of m, d or y). The rule in detect_format
// needs two parts, so these formats got no data style and their cells showed the serial number. Only the first
// section counts (mmmm;@). Any other format letter, a time part, elapsed time ([mm]) or a number placeholder means
// it is no plain date.
// create_date_style() writes quoted and escaped text as text ("Month: "mmmm, yyyy"年", \m yyyy), so those runs are
// skipped here wherever they stand. It cuts a leading locale ([$-409]), but it reads letters in other brackets
// ([Red]) as date or time parts, and it drops unquoted text in front of the first part unless quoted or escaped text
// comes before it. Formats like [Blue]mmmm or Month mmmm would get a wrong style, so they keep none, as before: only
// leading locales, quoted or escaped text, the date part and unquoted text without Latin letters after the part or
// after quoted or escaped text are accepted. A locale after quoted or escaped text ("x"[$-409]mmmm) would be written
// as text, a quote inside the locale ([$"-409]mmmm) makes the month minutes, and a quote that is never closed or a
// backslash at the end escapes nothing: these are refused.
static bool single_date_part(const std::wstring & code)
{
	static const std::wstring rejected(L"0#?%@[]()^");
	size_t parts = 0;
	wchar_t part = 0;
	bool literal = false;
	for (size_t i = 0; i < code.size(); ++i)
	{
		const wchar_t c = code[i];
		if (c == L'"' || c == L'\\')
		{
			const size_t end = c == L'"' ? code.find(L'"', i + 1) : i + 1;
			if (end == std::wstring::npos || end >= code.size())
				return false;
			i = end;
			part = 0;
			literal = true;
			continue;
		}
		const wchar_t lower = (c >= L'A' && c <= L'Z') ? (wchar_t)(c - L'A' + L'a') : c;
		const bool latin = lower >= L'a' && lower <= L'z';
		if (c == L';')	break;

		if (lower == L'm' || lower == L'd' || lower == L'y')
		{
			if (lower != part)
				++parts;
			part = lower;
			continue;
		}
		part = 0;
		if (parts == 0 && !literal && c == L'[' && i + 1 < code.size() && code[i + 1] == L'$')
		{
			const size_t close = code.find_first_of(L"]\"", i + 2);
			if (close == std::wstring::npos || code[close] == L'"')
				return false;
			i = close;
			continue;
		}
		if ((parts == 0 && !literal) || latin || std::wstring::npos != rejected.find(c))
			return false;
	}
	return parts == 1;
}
void odf_number_styles_context::detect_format(number_format_state & state)
{
	if (state.ods_type != office_value_type::Custom) return;
	if (state.format_code.empty()) return;

	boost::wregex re_unwanted(L"(\\\\.{1})");
	
	std::wstring strFormatCode = boost::regex_replace(state.format_code[0], re_unwanted, &replace_unwanted,	boost::match_any | boost::format_all);

	// The locale suffix is optional, e.g. [$€] and [$€-407]. The token runs from the first "[$" to the next "]".
	// Searched by hand: a regex rescans the rest of the code for every unclosed "[$" and gives up on long codes.
	std::vector<std::wstring> result;
	std::wstring tmp;

	size_t token_start = strFormatCode.find(L"[$");
	if (token_start != std::wstring::npos)
	{
		size_t token_end = strFormatCode.find(L']', token_start + 2);
		if (token_end != std::wstring::npos)
			result.push_back(strFormatCode.substr(token_start, token_end - token_start + 1));
	}

	if (result.size() > 0)
	{//split Currency String		
		tmp = result[0].substr(1, result[0].size() - 2);
		size_t sep = tmp.find(L"-");
		if (sep != std::wstring::npos)
		{
			state.currency_str = tmp.substr(1, sep - 1);
			
			try
			{
				std::wstringstream ss;
				ss << std::hex << tmp.substr(sep + 1);
				ss >> state.language_code;
			}
			catch (...) {}
		}
		else
		{
			state.currency_str = tmp.substr(1);
		}
		if (false == state.currency_str.empty())
		{
			size_t pos_digit = (std::min)(strFormatCode.find(L"0"), strFormatCode.find(L"#"));
			size_t pos_currency = strFormatCode.find(state.currency_str);

			if (pos_digit != std::wstring::npos) state.currency_pos = pos_digit < pos_currency ? 1 : 2;
		}
		XmlUtils::replace_all(strFormatCode, result[0], L"");
	}

	if (state.format_code.size() > 0) //any
	{
		boost::wregex re1(L"([mM]{2,}|[hH]{1,}|[sS]{2,})");
		boost::wregex re2(L"([M]{2,}|[m]{1,}|[dD]{1,}|[yY]{2,})");

		tmp = strFormatCode;
		
		std::vector<std::wstring> result1;
		bool b1 = boost::regex_split(std::back_inserter(result1), tmp, re1);

		tmp = strFormatCode;
		std::vector<std::wstring> result2;
		bool b2 = boost::regex_split(std::back_inserter(result2), tmp, re2);
		
		if (b1 && b2 && result1.size() > 2 && result2.size() > 2)
		{
			state.ods_type = office_value_type::DateTime;
			return;
		}
		if (b1 && result1.size() > 2)
		{
			state.ods_type = office_value_type::Time;
			return;
		}
		if (b2 && result2.size() > 1)
		{
			state.ods_type = office_value_type::Date;
			return;
		}
		// [$-F800] and [$-F400] stand for the system's long date and time format, which one date part does not show.
		// A Word field picture (TIME \@ "mm") means minutes by a lower-case m, so there the one part must not be m:
		// MMMM, yyyy and dddd are dates in Word too.
		if ((!state.field_picture || std::wstring::npos == state.format_code[0].find(L'm')) &&
			state.language_code != 0xF800 && state.language_code != 0xF400 && single_date_part(state.format_code[0]))
		{
			state.ods_type = office_value_type::Date;
			return;
		}
		if (!state.currency_str.empty() && state.language_code != 0xF400 && state.language_code != 0xF800)
		{
			state.ods_type = office_value_type::Currency;
			return;
		}
		if (std::wstring::npos != strFormatCode.find(L"%"))
		{
			state.ods_type = office_value_type::Percentage;
			return;
		}
		// The raw first section: find_exponent skips the escaped and quoted parts itself.
		if (std::wstring::npos != find_exponent(state.format_code[0]))
		{
			state.ods_type = office_value_type::Scientific;
			return;
		}
		if (std::wstring::npos != strFormatCode.find(L"#") ||
			std::wstring::npos != strFormatCode.find(L"?") ||
			std::wstring::npos != strFormatCode.find(L"0"))
		{
			state.ods_type = office_value_type::Float;
			return;
		}
	}
}
}
}
