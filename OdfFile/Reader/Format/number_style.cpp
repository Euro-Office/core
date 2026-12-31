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

#include "number_style.h"

#include "odf_document.h"

#include <xml/xmlchar.h>
#include <xml/utils.h>

#include <vector>

#include "../../Common/CPColorUtils.h"

#include "serialize_elements.h"
#include "paragraph_elements.h"
#include "style_text_properties.h"
#include "style_map.h"

#include <algorithm>
#include <cwctype>

namespace cpdoccore { 

	using namespace odf_types;

namespace odf_reader {

std::wstring number_style_base::get_style_name() const
{
    return common_data_style_attlist_.style_name_.get_value_or(L"");
}

namespace
{
// Euro-Office's own ODS writer copies the text of an XLSX date or time code into number:text with
// its quotes and cuts it at every d, m, y, h and s: d" de "mmm is saved as day, '" ', day, 'e "',
// month, and yyyy"年" as year, '"年"'. Put together again, such parts are already a valid format
// code. They are recognised by their quotes: the number:text parts of the style hold an even,
// non-zero number of quote characters (a single quote, as in a"b, is literal text).
bool date_text_is_code(const office_element_ptr_array & content)
{
	size_t quotes = 0;
	for (const office_element_ptr & elm : content)
	{
		const number_text * text = dynamic_cast<const number_text *>(elm.get());
		if (!text)
			continue;
		const std::wstring s = text->get_text();
		quotes += std::count(s.begin(), s.end(), L'"');
		for (size_t pos = s.find(L"&quot;"); pos != std::wstring::npos; pos = s.find(L"&quot;", pos + 6))
			++quotes;
	}
	return quotes > 0 && quotes % 2 == 0;
}

std::wstring upper_ascii(std::wstring s)
{
	for (wchar_t & c : s)
	{
		if (c >= L'a' && c <= L'z')
			c = static_cast<wchar_t>(c - L'a' + L'A');
	}
	return s;
}

// Euro-Office's own ODS writer can save the AM/PM and A/P codes of a time format as three number:text
// parts: 'AM', '/', 'PM' (or 'A', '/', 'P', in any case). Put together again, they are that code.
// LibreOffice writes adjacent text as one number:text element, so three adjacent parts come only from
// that writer. Returns the code, or an empty string when the parts at content[i] are no such triple.
std::wstring am_pm_text_code(const office_element_ptr_array & content, size_t i)
{
	if (i + 2 >= content.size())
		return std::wstring();
	const number_text * parts[3];
	for (size_t k = 0; k < 3; ++k)
	{
		parts[k] = dynamic_cast<const number_text *>(content[i + k].get());
		if (!parts[k])
			return std::wstring();
	}
	const std::wstring am = parts[0]->get_text(), slash = parts[1]->get_text(), pm = parts[2]->get_text();
	const std::wstring AM = upper_ascii(am), PM = upper_ascii(pm);
	if (slash != L"/" || !((AM == L"AM" && PM == L"PM") || (AM == L"A" && PM == L"P")))
		return std::wstring();
	return am + slash + pm;
}

// Length of the run of '0' in s that starts at from, when the run is not followed by a digit; else 0.
size_t zeros_length(const std::wstring & s, size_t from)
{
	size_t end = from;
	while (end < s.size() && s[end] == L'0')
		++end;
	if (end < s.size() && s[end] >= L'0' && s[end] <= L'9')
		return 0;
	return end - from;
}

// Euro-Office's own ODS writer saves the fraction of a second of a time format as text after
// number:seconds: hh:mm:ss.000 as seconds, '.', '000', dd.mm.yyyy hh:mm:ss.00 as seconds, '.00',
// and m/d/yyyy h:mm:ss.000 AM/PM as seconds, '.000 ', am-pm (in a date style the text runs up to the
// next date or time part).
// LibreOffice writes number:decimal-places on number:seconds instead and never such text. Returns
// how many characters at the start of content[i] are such a fraction and so format code: a '.' and
// zeros at the start of a text part directly after number:seconds, or zeros at the start of a text
// part after a '.' part that follows number:seconds; 0 if there are none. The rest of the text is
// literal text as usual.
size_t seconds_fraction_code_length(const office_element_ptr_array & content, size_t i)
{
	const number_text * text = dynamic_cast<const number_text *>(content[i].get());
	if (!text || i == 0)
		return 0;
	const std::wstring s = text->get_text();
	if (dynamic_cast<const number_seconds *>(content[i - 1].get()))
	{
		if (s.empty() || s[0] != L'.')
			return 0;
		const size_t zeros = zeros_length(s, 1);
		return zeros == 0 ? 0 : 1 + zeros;
	}
	if (i >= 2 && dynamic_cast<const number_seconds *>(content[i - 2].get()))
	{
		const number_text * separator = dynamic_cast<const number_text *>(content[i - 1].get());
		if (separator && separator->get_text() == L".")
			return zeros_length(s, 0);
	}
	return 0;
}

// Euro-Office's own ODS writer saves the built-in date-time format 22 (m/d/yy h:mm) and codes like
// d hh:mm:ss as number:time-style, which has no day or year part: their d and yy become number:text
// without quotes (minutes, '/', 'd', '/', 'yy', ' ', hours, ':', minutes). The writer also saves a letter
// run without a lower-case h, m or s as text only, as it does not lower-case the code first: HH:MM:SS as
// 'HH', ':', 'MM', ':', 'SS', and the upper-case parts of a mixed-case code too: HH:mm:ss as 'HH', ':',
// minutes, ':', seconds. Such text is format code, as it was read before: in a time style, a text made
// only of the letters d and y; in a time style without any time part, a text made only of the letters
// d, y, h, m and s (any case); in a time style with time parts, a run of one of the upper-case letters
// H, M or S that is a number:text of its own directly after a number:text ending in ':' or before one
// starting with ':'. That writer saves each run of letters and each run of separators as a number:text
// of its own, and its letter texts are always upper-case (a run with a lower-case h, m or s became a
// part); LibreOffice writes all text between two parts as one number:text. A quoted lower-case letter
// before a ':' (hh"h":mm) and a quoted letter next to a space (hh:mm "H") stay literal text, and so does
// hh"H":mm as that writer saves it ('"', 'H', '":'). A writer that saves a quoted or escaped run as a
// number:text of its own and the ':' as another (hh"H":mm as hours, 'H', ':', minutes) gives text that
// looks the same as the upper-case parts above, so it is read as code (hhH:mm). Only a ':' neighbour
// counts: HH.mm.ss saved as 'HH', '.', minutes, '.', seconds keeps "HH" quoted. A literal text of only
// the letters d and y in a time style with time parts (a quoted "d") is read as code too.
bool time_letters_next_to_colon(const office_element_ptr_array & content, size_t i)
{
	const number_text * text = dynamic_cast<const number_text *>(content[i].get());
	if (!text)
		return false;
	const std::wstring s = text->get_text();
	if (s.empty())
		return false;
	const wchar_t letter = s[0];
	if (letter != L'H' && letter != L'M' && letter != L'S')
		return false;
	for (wchar_t c : s)
	{
		if (c != letter)
			return false;
	}
	if (i > 0)
	{
		const number_text * before = dynamic_cast<const number_text *>(content[i - 1].get());
		if (before && !before->get_text().empty() && before->get_text().back() == L':')
			return true;
	}
	if (i + 1 < content.size())
	{
		const number_text * after = dynamic_cast<const number_text *>(content[i + 1].get());
		if (after && !after->get_text().empty() && after->get_text().front() == L':')
			return true;
	}
	return false;
}

bool legacy_time_text_is_code(const office_element_ptr_array & content, size_t i, bool time_parts)
{
	const number_text * text = dynamic_cast<const number_text *>(content[i].get());
	if (!text)
		return false;
	const std::wstring s = text->get_text();
	if (s.empty())
		return false;
	if (s.find_first_not_of(time_parts ? L"dDyY" : L"dDyYhHmMsS") == std::wstring::npos)
		return true;
	return time_parts && time_letters_next_to_colon(content, i);
}

bool has_time_part(const office_element_ptr_array & content)
{
	for (const office_element_ptr & elm : content)
	{
		if (dynamic_cast<const number_hours *>(elm.get()) || dynamic_cast<const number_minutes *>(elm.get()) ||
			dynamic_cast<const number_seconds *>(elm.get()) || dynamic_cast<const number_am_pm *>(elm.get()))
			return true;
	}
	return false;
}

std::wstring quote_format_text(const std::wstring & text, bool date_time);
}

void number_style_base::oox_convert_impl(oox::num_format_context & Context) 
{
    std::wstring style_name = common_data_style_attlist_.style_name_.get_value_or(L"");

    Context.start_format(style_name);

    if (style_text_properties_)
    {
        if (style_text_properties * textProp = dynamic_cast<style_text_properties*>(style_text_properties_.get()))
        {
            if (textProp->content_.fo_color_)
            {
                int r = 0, g = 0, b = 0;
                if (HEXStringToRGB(textProp->content_.fo_color_->get_hex_value(), r, g, b))
                {
                    std::wostream & strm = Context.output();
                    strm << L"[" << RGBToString(r, g, b) << L"]";
                }
            }
        }
    }

	ElementType type = this->get_type();

	switch(type)
	{
	case typeNumberCurrencyStyle:	Context.type(odf_types::office_value_type::Currency);		break;
	case typeNumberPercentageStyle:	Context.type(odf_types::office_value_type::Percentage);		break;
	case typeNumberDataStyle:		Context.type(odf_types::office_value_type::Date);			break;
	case typeNumberTimeStyle:		Context.type(odf_types::office_value_type::Time);			break;
    case typeNumberNumberStyle:		Context.type(odf_types::office_value_type::Float);			break;
    }

	if (type == typeNumberDataStyle || type == typeNumberTimeStyle)
		Context.date_text_is_code(date_text_is_code(content_));
	const bool time_parts = type == typeNumberTimeStyle && has_time_part(content_);

	for (size_t i = 0; i < content_.size(); i++)
    {
		number_style_base	*number_style_		= dynamic_cast<number_style_base *>	(content_[i].get());
  		number_element		*number_element_	= dynamic_cast<number_element *>	(content_[i].get());
		
		if (number_style_)
		{
			Context.type(odf_types::office_value_type::Float);
			number_style_->oox_convert(Context);
		}
		if (number_element_)
		{
			if (type == typeNumberDataStyle || type == typeNumberTimeStyle)
			{
				const std::wstring am_pm = am_pm_text_code(content_, i);
				if (!am_pm.empty())
				{
					Context.output() << am_pm;
					i += 2;
					continue;
				}
				const size_t fraction = seconds_fraction_code_length(content_, i);
				if (fraction > 0)
				{
					const std::wstring text = static_cast<const number_text *>(content_[i].get())->get_text();
					const std::wstring rest = text.substr(fraction);
					Context.output() << text.substr(0, fraction)
						<< (Context.date_text_is_code() ? rest : quote_format_text(rest, true));
					continue;
				}
			}
			if (type == typeNumberTimeStyle && legacy_time_text_is_code(content_, i, time_parts))
			{
				Context.output() << static_cast<const number_text *>(content_[i].get())->get_text();
				continue;
			}
			number_element_->oox_convert(Context);
		}
    }
    Context.end_format();
}

namespace
{
// A style:map condition in lower case and without blanks, as num_format_context compares it.
std::wstring plain_condition(std::wstring condition)
{
    condition.erase(std::remove_if(condition.begin(), condition.end(),
                                   [](wchar_t c) { return c == L' ' || c == L'\t'; }),
                    condition.end());
    std::transform(condition.begin(), condition.end(), condition.begin(),
                   [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return condition;
}

// True when the maps have a format for the positive numbers and one for the negative numbers.
bool maps_cover_positive_and_negative(const office_element_ptr_array & maps)
{
    bool positive = false;
    bool negative = false;
    for (const office_element_ptr & map : maps)
    {
        if (const style_map * styleMap = dynamic_cast<const style_map *>(map.get()))
        {
            const std::wstring condition = plain_condition(styleMap->style_condition_);
            positive = positive || condition == L"value()>0" || condition == L"value()>=0";
            negative = negative || condition == L"value()<0" || condition == L"value()<=0";
        }
    }
    return positive && negative;
}
}

void number_style_base::oox_convert(oox::num_format_context & Context)
{
    if (!style_map_.empty())
    {
        // LibreOffice reads the last map of a text style as "all other numbers", whatever its condition says.
        // When the maps cover the positive and the negative numbers, their conditions are kept: zero then goes to
        // the first part, as in LibreOffice, which shows zero with the first part for maps "value()>0", "value()<0".
        const bool lastMapForOtherNumbers =
            get_type() == typeNumberTextStyle && !maps_cover_positive_and_negative(style_map_);

		for (size_t i = 0; i < style_map_.size(); i++)
		{
            if (const style_map * styleMap = dynamic_cast<const style_map *>(style_map_[i].get()))
            {
                const std::wstring applyStyleName	= styleMap->style_apply_style_name_;
                const std::wstring condition		= styleMap->style_condition_;

				if (office_element_ptr num_style = Context.odf_context_.numberStyles().find_by_style_name(applyStyleName))
                {
                    if (number_style_base * concrete_num_style = dynamic_cast<number_style_base *>(num_style.get()))
                    {
                        concrete_num_style->oox_convert_impl(Context);

                        const bool otherNumbers = lastMapForOtherNumbers && i + 1 == style_map_.size();

                        const std::wstring num_format = Context.get_last_format();
                        Context.add_format(otherNumbers ? L"" : condition, num_format);
                    }
                }
            }
        }
    }

    oox_convert_impl(Context);
    const std::wstring num_format = Context.get_last_format();

    // The content of a text style with maps is the text part; it must not replace the number part of the maps.
    if (get_type() == typeNumberTextStyle && !style_map_.empty())
        return;

    Context.add_format(L"", num_format);
}


//void number_style_base::xlsx_convert(oox::xlsx_conversion_context & Context)
//{
//    if (!style_map_.empty())
//    {
//        BOOST_FOREACH(const office_element_ptr & elm, style_map_)
//        {
//            if (const style_map * styleMap = dynamic_cast<const style_map *>(elm.get()))
//            {
//                const std::wstring applyStyleName	= styleMap->style_apply_style_name_.style_name();
//                const std::wstring condition		= styleMap->style_condition_;
//
//                odf_read_context & odfContext = Context.root()->odf_context();
//                
//				if (office_element_ptr num_style = odfContext.numberStyles().find_by_style_name(applyStyleName))
//                {
//                    if (number_style_base * concrete_num_style = dynamic_cast<number_style_base *>(num_style.get()))
//                    {
//                        concrete_num_style->oox_convert_impl(Context.get_num_format_context());
//
//                        const std::wstring num_format = Context.get_num_format_context().get_last_format();
//                        Context.get_num_format_context().add_format(condition, num_format);
//                    }
//                }
//            }
//        }
//    }
//
//    this->oox_convert_impl(Context);
//    const std::wstring num_format = Context.get_num_format_context().get_last_format();
//    Context.get_num_format_context().add_format(L"", num_format);
//
//}
//
void number_style_base::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    common_data_style_attlist_.add_attributes(Attributes);
}
void number_date_style::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
	CP_APPLY_ATTR(L"number:automatic-order", number_automatic_order_);
	
	number_style_base::add_attributes(Attributes);
}
void number_time_style::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
	CP_APPLY_ATTR(L"number:automatic-order", number_automatic_order_);
	
	number_style_base::add_attributes(Attributes);
}
void number_style_base::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    if CP_CHECK_NAME(L"style", L"text-properties")
    {
        CP_CREATE_ELEMENT(style_text_properties_);
    }
    else if CP_CHECK_NAME(L"style", L"map")
    {
        CP_CREATE_ELEMENT(style_map_);
    }
    else
    {
        CP_CREATE_ELEMENT(content_);
    }
}
//-------------------------------------------------------------------
// number:number-style
const wchar_t * number_number_style::ns = L"number";
const wchar_t * number_number_style::name = L"number-style";

//-------------------------------------------------------------------
// number:boolean-style
const wchar_t * number_boolean_style::ns = L"number";
const wchar_t * number_boolean_style::name = L"boolean-style";

//-------------------------------------------------------------------
// number:text
const wchar_t * number_text::ns = L"number";
const wchar_t * number_text::name = L"text";

void number_text::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
}

void number_text::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}

void number_text::add_text(const std::wstring & Text)
{
    office_element_ptr elm = text::text::create(Text) ;
    text_.push_back( elm );
}
void number_text::add_space(const std::wstring & Text)
{
    office_element_ptr elm = text::text::create(Text) ;
    text_.push_back( elm );
}
// number:embedded-text
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_embedded_text::ns = L"number";
const wchar_t * number_embedded_text::name = L"embedded-text";

void number_embedded_text::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    CP_APPLY_ATTR(L"number:position", number_position_);
}

void number_embedded_text::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}

void number_embedded_text::add_text(const std::wstring & Text)
{
    office_element_ptr elm = text::text::create(Text) ;
    text_.push_back( elm );
}
void number_embedded_text::add_space(const std::wstring & Text)
{
    office_element_ptr elm = text::text::create(Text) ;
    text_.push_back( elm );
}
void number_embedded_text::oox_convert(oox::num_format_context & Context)
{
}
// number:fill-character
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_fill_character::ns = L"number";
const wchar_t * number_fill_character::name = L"fill-character";

void number_fill_character::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
}

void number_fill_character::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}

void number_fill_character::add_text(const std::wstring & Text)
{
    text_ += Text;
}

void number_fill_character::add_space(const std::wstring & Text)
{
    text_ += Text;
}

// The character repeats to fill the cell width: "*" and the character in a spreadsheet format code.
// An empty element fills nothing, as in LibreOffice.
void number_fill_character::oox_convert(oox::num_format_context & Context)
{
    if (!text_.empty())
        Context.output() << L'*' << text_[0];
}
// number:number
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_number::ns = L"number";
const wchar_t * number_number::name = L"number";

void number_number::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    CP_APPLY_ATTR(L"number:decimal-replacement", number_decimal_replacement_);
    CP_APPLY_ATTR(L"number:display-factor", number_display_factor_); 

    CP_APPLY_ATTR(L"number:decimal-places", number_decimal_places_);

    CP_APPLY_ATTR(L"number:min-integer-digits", number_min_integer_digits_);
    CP_APPLY_ATTR(L"number:grouping", number_grouping_);
}

void number_number::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    if CP_CHECK_NAME(L"number", L"embedded-text")
    {
        CP_CREATE_ELEMENT(number_embedded_text_);
    }
    else
        CP_NOT_APPLICABLE_ELM();
}

// number:scientific-number
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_scientific_number::ns = L"number";
const wchar_t * number_scientific_number::name = L"scientific-number";

void number_scientific_number::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    CP_APPLY_ATTR(L"number:min-exponent-digits", number_min_exponent_digits_);
    CP_APPLY_ATTR(L"number:decimal-places", number_decimal_places_);

    CP_APPLY_ATTR(L"number:min-integer-digits", number_min_integer_digits_);
    CP_APPLY_ATTR(L"number:grouping", number_grouping_);
}

void number_scientific_number::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}

// number:currency-symbol
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_currency_symbol::ns = L"number";
const wchar_t * number_currency_symbol::name = L"currency-symbol";

void number_currency_symbol::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    CP_APPLY_ATTR(L"number:language", number_language_);
    CP_APPLY_ATTR(L"number:country", number_country_);
}                      

void number_currency_symbol::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}

void number_currency_symbol::add_text(const std::wstring & Text)
{
    text_.push_back(Text);
}
void number_currency_symbol::add_space(const std::wstring & Text)
{
    text_.push_back(Text);
}
void number_currency_symbol::oox_convert(oox::num_format_context & Context)
{
    std::wostream & strm = Context.output();
    strm << L"[$";

	for (size_t i = 0; i < text_.size(); i++)
    {
        strm << XmlUtils::EncodeXmlString(text_[i]);
    }
    strm << L"]";
}


// number:currency-style
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_currency_style::ns = L"number";
const wchar_t * number_currency_style::name = L"currency-style";

// number:text-content
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_text_content::ns = L"number";
const wchar_t * number_text_content::name = L"text-content";

void number_text_content::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
}

void number_text_content::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}

void number_text_content::add_text(const std::wstring & Text)
{
    office_element_ptr elm = text::text::create(Text) ;
    text_.push_back( elm );
}
void number_text_content::add_space(const std::wstring & Text)
{
    office_element_ptr elm = text::text::create(Text) ;
    text_.push_back( elm );
}
void number_text_content::oox_convert(oox::num_format_context & Context)
{
}

// number:text-style
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_text_style::ns = L"number";
const wchar_t * number_text_style::name = L"text-style";

// number:percentage-style
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_percentage_style::ns = L"number";
const wchar_t * number_percentage_style::name = L"percentage-style";

//////////////////////////////

namespace
{
// A digit count from the document (min-integer-digits, decimal-places, min-numerator-digits, ...) becomes a run of that many
// '0' or '?' in the Excel format code. Excel shows at most 30 decimal places and a format code has at most 255 characters,
// so a count is kept in 0..30: a negative or huge value must not make a huge (or impossible) string.
int digit_count(int count)
{
    return (std::max)(0, (std::min)(count, 30));
}

// A fixed fraction denominator (number:denominator-value) is written only when it is a usable one; LibreOffice also
// rejects 0. Excel's own fixed denominators go up to hundredths (# ??/100); 99999 is the largest five-digit one.
bool valid_denominator_value(int value)
{
    return value >= 1 && value <= 99999;
}

void format_number_number(
						std::wostream & strm,
						bool number_grouping_,
						int number_min_integer_digits_,
						_CP_OPT(int) number_decimal_places_
                        )
{
    number_min_integer_digits_ = digit_count(number_min_integer_digits_);
    if (number_decimal_places_)
        number_decimal_places_ = digit_count(*number_decimal_places_);

    if (number_grouping_)
    {
        if (number_min_integer_digits_ >= 4)
            strm << std::wstring( number_min_integer_digits_ - 3, L'0');
        else
            strm << L'#';
        strm << L',';
        strm << std::wstring( (std::max)(0, 3 - number_min_integer_digits_), L'#');
        strm << std::wstring( (std::min)(3, number_min_integer_digits_), L'0');
    }
    else
    {
        if (number_min_integer_digits_ > 1 || number_decimal_places_)
            strm << std::wstring( number_min_integer_digits_, L'0');
        else
            strm << L"General";
    }

    if ((number_decimal_places_) && (*number_decimal_places_ > 0))
    {
        strm << L".";
        strm << std::wstring(*number_decimal_places_, L'0');
    }
}
}

void number_number::oox_convert(oox::num_format_context & Context)
{
    std::wostream & strm = Context.output();

    format_number_number(
        strm,
        number_grouping_.get_value_or(false),
        number_min_integer_digits_.get_value_or(0),
        number_decimal_places_);
}

namespace
{
// Literal text of a percentage style goes into the XLSX format code as it is only where it is a
// "%" sign or made of characters that Excel shows without quotes (spaces and $-+/():!^&'~{}<>=).
// Any other run is quoted, so that its letters are not read as format tokens:
// "Rendite " 0.00 "%" must give "Rendite "0.00%, not Rendite 0.00% (d and e are date tokens).
// Date and time styles (date_time = true) keep "%" inside the run, and "." "," and every non-ASCII
// character also count as plain there, so d/m/yy, dd.mm.yyyy and yyyy년 mm월 stay as they are;
// a run with any other ASCII character (a letter, a digit, # ? @ % * _ \ [ ] ; or a quote) is
// quoted: d " de " mmm gives d" de "mmm, not d de mmm (the d of "de" is a day).
// Date and time text that Euro-Office's own writer saved as quoted format code does not come
// here (see date_text_is_code), nor do the AM/PM and A/P parts (see am_pm_text_code) and the
// fraction of a second it saves as text (see seconds_fraction_code_length); text after such a
// fraction does.
// The text arrives XML-encoded (text_to_stream): an entity counts as the one character it stands
// for and is written out unchanged; a quote inside quoted text is written as "\"" (close the
// quote, an escaped quote, open again).
struct format_text_token
{
	wchar_t c;          // the character the token stands for
	std::wstring xml;   // how it is written
};

bool is_plain_format_char(wchar_t c, bool date_time)
{
	static const std::wstring plain(L" \u00A0\u202F$-+/():!^&'~{}<>=");
	if (date_time && (c > 0x7F || c == L'.' || c == L','))
		return true;
	return plain.find(c) != std::wstring::npos;
}

std::wstring quote_format_text(const std::wstring & text, bool date_time)
{
	std::vector<format_text_token> tokens;
	for (size_t i = 0; i < text.size(); ++i)
	{
		format_text_token t{text[i], std::wstring(1, text[i])};
		if (text[i] == L'&')
		{
			static const std::pair<const wchar_t *, wchar_t> entities[] = {
				{L"&quot;", L'"'}, {L"&apos;", L'\''}, {L"&lt;", L'<'}, {L"&gt;", L'>'}, {L"&amp;", L'&'}};
			for (const auto & e : entities)
			{
				const std::wstring name(e.first);
				if (text.compare(i, name.size(), name) == 0)
				{
					t = format_text_token{e.second, name};
					i += name.size() - 1;
					break;
				}
			}
		}
		tokens.push_back(t);
	}

	std::wstring result;
	std::vector<format_text_token> run;
	auto flush = [&]()
	{
		if (run.empty())
			return;
		bool plain = true;
		for (const format_text_token & t : run)
		{
			if (!is_plain_format_char(t.c, date_time))
				plain = false;
		}
		if (!plain)
			result += L'"';
		for (const format_text_token & t : run)
		{
			if (!plain && t.c == L'"')
				result += L"\"\\" + t.xml + L"\"";
			else
				result += t.xml;
		}
		if (!plain)
			result += L'"';
		run.clear();
	};
	for (const format_text_token & t : tokens)
	{
		if (t.c == L'%' && !date_time)
		{
			flush();
			result += t.xml;
		}
		else
		{
			run.push_back(t);
		}
	}
	flush();
	return result;
}
}

std::wstring number_text::get_text() const
{
	std::wstringstream strm;

    for (size_t i = 0; i < text_.size(); i++)
    {
        text_[i]->text_to_stream(strm);
    }
	return strm.str();
}

void number_text::oox_convert(oox::num_format_context & Context)
{
	std::wstring text_ = get_text();

	if (odf_types::office_value_type::Percentage == Context.type())
	{
		text_ = quote_format_text(text_, false);
	}
	else if (odf_types::office_value_type::Date == Context.type() ||
		odf_types::office_value_type::Time == Context.type())
	{
		if (!Context.date_text_is_code())
			text_ = quote_format_text(text_, true);
	}
	else if (odf_types::office_value_type::Currency == Context.type())
	{
	}
	else
	{
		text_ = L"\"" + text_ + L"\""; //Book 70.ods Design of Pile Cap.ods
	}
	Context.output() << text_;
}


// number:day
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_day::ns = L"number";
const wchar_t * number_day::name = L"day";

void number_day::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    CP_APPLY_ATTR(L"number:style", number_style_);
    CP_APPLY_ATTR(L"number:calendar", number_calendar_);
}

void number_day::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}
void number_day::oox_convert(oox::num_format_context & Context)
{
    std::wostream & strm = Context.output();
    if (number_style_.get_value_or(L"short") == L"long")
    {
        strm << L"dd";
    }
    else
    {
        strm << L"d";
    }
}


// number:day-of-week
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_day_of_week::ns = L"number";
const wchar_t * number_day_of_week::name = L"day-of-week";

void number_day_of_week::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    CP_APPLY_ATTR(L"number:style", number_style_);
    CP_APPLY_ATTR(L"number:calendar", number_calendar_);
}

void number_day_of_week::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}

void number_day_of_week::oox_convert(oox::num_format_context & Context)
{
    std::wostream & strm = Context.output();
    if (number_style_.get_value_or(L"short") == L"long")
    {
        strm << L"dddd";
    }
    else
    {
        strm << L"ddd";
    }
}

// number:quarter
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_quarter::ns = L"number";
const wchar_t * number_quarter::name = L"quarter";

void number_quarter::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    CP_APPLY_ATTR(L"number:style", number_style_);
    CP_APPLY_ATTR(L"number:calendar", number_calendar_);
}

void number_quarter::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}

void number_quarter::oox_convert(oox::num_format_context & Context) 
{
    std::wostream & strm = Context.output();
    if (number_style_.get_value_or(L"short") == L"long")
    {
        // TODO: ??
        strm << L"";
    }
    else
    {
        // TODO: ??
        strm << L"";
    }
}

// number:month
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_month::ns = L"number";
const wchar_t * number_month::name = L"month";

void number_month::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    CP_APPLY_ATTR(L"number:textual", number_textual_);
    CP_APPLY_ATTR(L"number:possessive-form", number_possessive_form_);
    CP_APPLY_ATTR(L"number:style", number_style_);
    CP_APPLY_ATTR(L"number:calendar", number_calendar_);
}

void number_month::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}

void number_month::oox_convert(oox::num_format_context & Context) 
{
    std::wostream & strm = Context.output();
    if (!number_textual_.get_value_or(false))
    {
        if (number_style_.get_value_or(L"short") == L"long")
        {
            strm << L"mm";
        }
        else
        {
            strm << L"m";
        }
    }
    else
    {
        if (number_style_.get_value_or(L"short") == L"long")
        {
            strm << L"mmmm";
        }
        else
        {
            strm << L"mmm";
        }
    }
}

// number:year
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_year::ns = L"number";
const wchar_t * number_year::name = L"year";

void number_year::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    CP_APPLY_ATTR(L"number:style", number_style_);
    CP_APPLY_ATTR(L"number:calendar", number_calendar_);
}

void number_year::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}

void number_year::oox_convert(oox::num_format_context & Context)
{
    std::wostream & strm = Context.output();
    if (number_style_.get_value_or(L"short") == L"long")
    {
        strm << L"yyyy";
    }
    else
    {
        strm << L"yy";
    }
}

// number:date-style
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_date_style::ns = L"number";
const wchar_t * number_date_style::name = L"date-style";

// number:time-style
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_time_style::ns = L"number";
const wchar_t * number_time_style::name = L"time-style";

// number:hours
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_hours::ns = L"number";
const wchar_t * number_hours::name = L"hours";

void number_hours::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    CP_APPLY_ATTR(L"number:style", number_style_);
    CP_APPLY_ATTR(L"number:calendar", number_calendar_);
}

void number_hours::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}

void number_hours::oox_convert(oox::num_format_context & Context) 
{
    std::wostream & strm = Context.output();
    if (number_style_.get_value_or(L"short") == L"long")
    {
        strm << L"hh";
    }
    else
    {
        // TODO
        strm << L"hh";
    }
}

// number:minutes
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_minutes::ns = L"number";
const wchar_t * number_minutes::name = L"minutes";

void number_minutes::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    CP_APPLY_ATTR(L"number:style", number_style_);
    CP_APPLY_ATTR(L"number:calendar", number_calendar_);
}

void number_minutes::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}

void number_minutes::oox_convert(oox::num_format_context & Context)
{
    std::wostream & strm = Context.output();
    if (number_style_.get_value_or(L"short") == L"long")
    {
        strm << L"mm";
    }
    else
    {
        // TODO
        strm << L"mm";
    }
}

// number:seconds
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_seconds::ns = L"number";
const wchar_t * number_seconds::name = L"seconds";

void number_seconds::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    CP_APPLY_ATTR(L"number:style", number_style_);
    CP_APPLY_ATTR(L"number:decimal-places", number_decimal_places_);
    CP_APPLY_ATTR(L"number:calendar", number_calendar_);
}

void number_seconds::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}

void number_seconds::oox_convert(oox::num_format_context & Context) 
{
    std::wostream & strm = Context.output();
    if (number_style_.get_value_or(L"short") == L"long")
    {
        strm << L"ss";
    }
    else
    {
        // TODO
        strm << L"ss";
    }

    if (int dec = digit_count(number_decimal_places_.get_value_or(0)))
    {
        strm << L".";
        strm << std::wstring(dec, L'0');
    }
}

// number:am-pm
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_am_pm::ns = L"number";
const wchar_t * number_am_pm::name = L"am-pm";

void number_am_pm::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
}

void number_am_pm::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}

void number_am_pm::oox_convert(oox::num_format_context & Context) 
{
    std::wostream & strm = Context.output();
    strm << L"AM/PM";
}

// number:boolean
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_boolean::ns = L"number";
const wchar_t * number_boolean::name = L"boolean";

void number_boolean::oox_convert(oox::num_format_context & Context)
{
	Context.type(odf_types::office_value_type::Boolean);
}
// number:fraction
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * number_fraction::ns		= L"number";
const wchar_t * number_fraction::name	= L"fraction";

void number_fraction::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    CP_APPLY_ATTR(L"number:min-integer-digits", number_min_integer_digits_);
    CP_APPLY_ATTR(L"number:grouping", number_grouping_);
    CP_APPLY_ATTR(L"number:calendar", number_calendar_);    
    CP_APPLY_ATTR(L"number:denominator-value", number_denominator_value_);
    CP_APPLY_ATTR(L"number:min-numerator-digits", number_min_numerator_digits_);
    CP_APPLY_ATTR(L"number:min-denominator-digits", number_min_denominator_digits_);
}

void number_fraction::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}

void number_fraction::oox_convert(oox::num_format_context & Context) 
{
	Context.type(odf_types::office_value_type::Fraction);

    std::wostream & strm = Context.output();

    const int numerator_digits = digit_count(number_min_numerator_digits_.get_value_or(0));
    const int denominator_digits = digit_count(number_min_denominator_digits_.get_value_or(0));
    // LibreOffice writes number:denominator-value without number:min-denominator-digits for a fixed denominator.
    const bool fraction = numerator_digits &&
        (denominator_digits || number_denominator_value_.is_initialized());
    const int integer_digits = digit_count(number_min_integer_digits_.get_value_or(0));
    // Without number:min-integer-digits a fraction has no integer part (?/16), as in LibreOffice.
    const bool integer_part = !fraction || number_min_integer_digits_.is_initialized();
    // format_number_number writes "General" for 0 or 1 integer digits, which is no valid Excel code in front of a
    // fraction: "General ?/8". The integer part of # ?/8 is '#', of 0 ?/8 '0'.
    if (fraction && integer_part && false == number_grouping_.get_value_or(false) && integer_digits <= 1)
        strm << (integer_digits == 1 ? L'0' : L'#');
    else if (integer_part)
        format_number_number(strm,
            number_grouping_.get_value_or(false),
            integer_digits, boost::none);

    if (fraction)
    {
        if (integer_part)
            strm << L' ';
        strm << std::wstring(numerator_digits, L'?');
        strm << L'/';

        if (number_denominator_value_ && valid_denominator_value(*number_denominator_value_))
            strm << *number_denominator_value_;
        else // no fixed denominator, or one that is out of range: at least one '?'
            strm << std::wstring((std::max)(1, denominator_digits), L'?');
    }
}

void number_scientific_number::oox_convert(oox::num_format_context & Context) 
{
	Context.type(odf_types::office_value_type::Scientific);

    std::wostream & strm = Context.output();
    format_number_number(
        strm,
        number_grouping_.get_value_or(false),
        number_min_integer_digits_.get_value_or(0),
        number_decimal_places_);

    if (int e = digit_count(number_min_exponent_digits_.get_value_or(0)))
    {
        strm << L"E+" << std::wstring(e, L'0');    
    }
}

}
}
