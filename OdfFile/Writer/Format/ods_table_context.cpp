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


#include "ods_table_context.h"
#include "table.h"
#include "text_elements.h"
#include "table_data_pilot_tables.h"

#include "ods_conversion_context.h"
#include "logging.h"

#include <cwctype>

#include <boost/algorithm/string.hpp>
#include <boost/algorithm/string/split.hpp>
#include <boost/algorithm/string/classification.hpp>
#include <boost/make_shared.hpp>

#include <cwctype>

#include "../../Formulas/formulasconvert.h"

namespace cpdoccore {

	using namespace odf_types;

namespace odf_writer {

std::wstring getColAddress(size_t col)
{
    static const size_t r = (L'Z' - L'A' + 1);
    std::wstring res;
    size_t r0 = col / r;

    if (r0 > 0)
    {
        const std::wstring rest = getColAddress(col - r * r0);
        const std::wstring res	= getColAddress(r0-1) + rest;
        return res;
    }
    else
        return std::wstring(1, (wchar_t)(L'A' + col));
}

std::wstring getRowAddress(size_t row)
{
    return std::to_wstring(row + 1);
}

std::wstring getCellAddress(size_t col, size_t row)
{
	return getColAddress(col) + getRowAddress(row);
}

ods_table_context::ods_table_context(ods_conversion_context & Context): context_(Context), count_validations_(0)
{        
}

ods_table_state_ptr & ods_table_context::state()
{
    return table_state_list_.back();
}

// sheet!ref for oox2odf_converter: the sheet name in quotes, with its quotes doubled, unless it is a plain word.
static std::wstring quoted_sheet_ref(const std::wstring &sheet, const std::wstring &ref)
{
	for (size_t i = 0; i < sheet.size(); ++i)
	{
		if (!iswalnum(sheet[i]) && sheet[i] != L'_')
			return L"'" + boost::algorithm::replace_all_copy(sheet, L"'", L"''") + L"'!" + ref;
	}
	return sheet + L"!" + ref;
}
// the first column and row (0-based) of an OOXML range "B3:E9" or "Sheet!B3:E9"; -1 when not readable
static void range_start(const std::wstring &ref, int &col, int &row)
{
	col = row = -1;
	const size_t pos_sheet = ref.rfind(L"!");
	const std::wstring cells = pos_sheet == std::wstring::npos ? ref : ref.substr(pos_sheet + 1);
	_INT32 c = -1, r = -1;
	utils::parsing_ref(cells.substr(0, cells.find(L":")), c, r);
	if (c < 1 || r < 1) return;
	col = c - 1;
	row = r - 1;
}
void ods_table_context::start_table_part(const std::wstring &name, std::wstring ref)
{
	if (!table_database_ranges_.root) create_element(L"table", L"database-ranges", table_database_ranges_.root, &context_);

	office_element_ptr elm;
	create_element(L"table", L"database-range",elm, &context_);
	table_database_range * d_range = dynamic_cast<table_database_range*>(elm.get());

	if (!d_range)return;

	formulasconvert::oox2odf_converter formulas_converter;

	if (std::wstring::npos == ref.find(L"!") )
	{
		ref = quoted_sheet_ref(table_state_list_.back()->office_table_name_, ref);
	}
	std::wstring odf_range = formulas_converter.convert_named_ref(ref);

	d_range->table_target_range_address_	= odf_range;
	d_range->table_name_					= name;
	range_start(ref, d_range->range_col_start_, d_range->range_row_start_);
	//d_range->table_display_filter_buttons_= true;

	table_database_ranges_.root->add_child_element(elm);
	table_database_ranges_.elements.push_back(elm);

	table_part_state part_state;
	part_state.name = name;
	part_state.ref = ref;

	size_t pos = ref.rfind(L"!");
	if (pos != std::wstring::npos)
	{
		ref = ref.substr(pos + 1);
	}

	pos = ref.rfind(L":");
	if (pos == std::wstring::npos) return;//Definitely here .. according to OOXML rules

	utils::parsing_ref (ref.substr(0, pos), part_state.col_start, part_state.row_start);
	utils::parsing_ref (ref.substr(pos + 1, ref.size() - pos), part_state.col_end, part_state.row_end);

	state()->table_parts_.push_back(part_state);
}

void ods_table_context::add_table_part_column(std::wstring name)
{
	if (state()->table_parts_.empty()) return;

	size_t column = state()->table_parts_.back().columns.size();

	std::wstring sCol = L"$" + utils::getColAddress(state()->table_parts_.back().col_start + column - 1);

	bool bQuotes = (std::wstring::npos != table_state_list_.back()->office_table_name_.find(L" "));

	std::wstring ref = L"$";
	std::wstring refUse = L"$";

	ref += (bQuotes ? L"'" : L"") + table_state_list_.back()->office_table_name_ + (bQuotes ? L"'" : L"") + L".";
	refUse += (bQuotes ? L"'" : L"") + table_state_list_.back()->office_table_name_ + (bQuotes ? L"'" : L"") + L".";

	ref += sCol + std::to_wstring(state()->table_parts_.back().row_start);
	ref += L":";
	ref += sCol + std::to_wstring(state()->table_parts_.back().row_end);

	refUse += sCol + std::to_wstring(state()->table_parts_.back().row_start + 1);
	refUse += L":";
	refUse += sCol + std::to_wstring(state()->table_parts_.back().row_end);

	state()->mapTabled.insert(std::make_pair(name, refUse));

	state()->table_parts_.back().columns.push_back(std::make_pair(name, refUse));
}
void ods_table_context::set_table_part_autofilter(bool val)
{
	if (!val) return;
	if (table_database_ranges_.elements.empty()) return;

	table_database_range * d_range = dynamic_cast<table_database_range*>(table_database_ranges_.elements.back().get());

	if (!d_range) return;

	d_range->table_display_filter_buttons_= true;
}

void ods_table_context::end_table_part()
{
}
void ods_table_context::set_database_range_filter(const std::vector<table_filter_column_state> & columns)
{
	if (columns.empty()) return;
	if (table_database_ranges_.elements.empty()) return;

	table_database_range * d_range = dynamic_cast<table_database_range*>(table_database_ranges_.elements.back().get());

	if (!d_range) return;

	d_range->filter_columns_ = columns;
}
void ods_table_context::set_database_range_sort(const table_sort_state & sort)
{
	if (sort.keys.empty()) return;
	if (table_database_ranges_.elements.empty()) return;

	table_database_range * d_range = dynamic_cast<table_database_range*>(table_database_ranges_.elements.back().get());

	if (!d_range) return;

	d_range->sort_ = sort;
}
static bool same_sort(const table_sort_state & a, const table_sort_state & b)
{
	if (a.case_sensitive != b.case_sensitive || a.by_column != b.by_column || a.keys.size() != b.keys.size())
		return false;
	for (size_t i = 0; i < a.keys.size(); i++)
	{
		if (a.keys[i].field_number != b.keys[i].field_number || a.keys[i].descending != b.keys[i].descending)
			return false;
	}
	return true;
}
// The sheet part of an ODF range address, with its dot: "Sheet1." for "Sheet1.A1:Sheet1.C6".
static std::wstring sheet_prefix(const std::wstring & odf_address)
{
	size_t pos = 0;
	if (!odf_address.empty() && odf_address[0] == L'\'')
	{
		// the closing quote: a doubled quote ('') belongs to the name
		for (pos = 1; ; pos += 2)
		{
			pos = odf_address.find(L'\'', pos);
			if (pos == std::wstring::npos) return L"";
			if (pos + 1 >= odf_address.size() || odf_address[pos + 1] != L'\'') break;
		}
	}
	pos = odf_address.find(L'.', pos);
	return pos == std::wstring::npos ? L"" : odf_address.substr(0, pos + 1);
}
void ods_table_context::set_sheet_sort(std::wstring ref, const table_sort_state & sort)
{
	if (ref.empty() || sort.keys.empty()) return;
	// the sortState of a worksheet is on that sheet; a reference to another sheet is not
	if (std::wstring::npos != ref.find(L"!")) return;

	const std::wstring & sheet = table_state_list_.back()->office_table_name_;

	formulasconvert::oox2odf_converter formulas_converter;

	const std::wstring odf_range = formulas_converter.convert_named_ref(quoted_sheet_ref(sheet, ref));

	// Excel writes the sortState of a range without its header row (ECMA-376 18.3.1.92): the
	// database range that starts one row higher is the same range. Only for sorts of rows: the
	// keys of a column sort count rows from the first row of the sortState.
	std::wstring odf_range_header;
	const size_t pos = ref.find(L":");
	if (pos != std::wstring::npos && !sort.by_column)
	{
		_INT32 col_start = -1, row_start = -1, col_end = -1, row_end = -1;
		utils::parsing_ref(ref.substr(0, pos), col_start, row_start);
		utils::parsing_ref(ref.substr(pos + 1), col_end, row_end);
		if (col_start > 0 && row_start > 1 && col_end >= col_start && row_end >= row_start)
			odf_range_header = formulas_converter.convert_named_ref(quoted_sheet_ref(sheet,
				utils::getColAddress(col_start - 1) + std::to_wstring(row_start - 1) + L":"
				+ utils::getColAddress(col_end - 1) + std::to_wstring(row_end)));
	}

	table_database_range * header_range = NULL;
	for (size_t i = 0; i < table_database_ranges_.elements.size(); i++)
	{
		table_database_range * d_range = dynamic_cast<table_database_range*>(table_database_ranges_.elements[i].get());

		if (!d_range || !d_range->table_target_range_address_) continue;

		const bool same_address = *d_range->table_target_range_address_ == odf_range;
		const bool header_address = !odf_range_header.empty() && *d_range->table_target_range_address_ == odf_range_header;

		if (!same_address && !header_address) continue;

		// a range that already has its own sort (a table with a sortState) keeps it; the
		// worksheet sort goes to another range at that address, or to a new one
		if (!d_range->sort_.keys.empty())
		{
			if (same_sort(d_range->sort_, sort)) return;
			continue;
		}
		if (same_address)
		{
			d_range->sort_ = sort;
			return;
		}
		if (!header_range)
			header_range = d_range;
	}
	if (header_range)
	{
		header_range->sort_ = sort;
		return;
	}
	// LibreOffice keeps one anonymous database range per sheet, the last one it reads: a second
	// one would replace the range of the sheet's autoFilter, and its filter would be lost. Then
	// the worksheet sort is left out.
	const std::wstring prefix = sheet_prefix(odf_range);
	for (size_t i = 0; i < table_database_ranges_.elements.size(); i++)
	{
		table_database_range * d_range = dynamic_cast<table_database_range*>(table_database_ranges_.elements[i].get());

		if (!d_range || !d_range->table_target_range_address_ || !d_range->table_name_) continue;

		if (0 == d_range->table_name_->rfind(L"__Anonymous_Sheet_DB__", 0)
			&& (prefix.empty() || 0 == d_range->table_target_range_address_->rfind(prefix, 0)))
			return;
	}
	// no such range without a sort: a new one with the range of the sortState as it is (the
	// ODS -> XLSX conversion writes the range with its header row)
	add_autofilter(quoted_sheet_ref(sheet, ref));
	if (table_database_ranges_.elements.empty()) return;

	table_database_range * d_range = dynamic_cast<table_database_range*>(table_database_ranges_.elements.back().get());

	if (!d_range) return;

	d_range->table_display_filter_buttons_ = boost::none;
	d_range->sort_ = sort;
}
void ods_table_context::add_autofilter(std::wstring ref)
{
	if (ref.empty()) return;

	if (!table_database_ranges_.root) create_element(L"table", L"database-ranges", table_database_ranges_.root, &context_);

	office_element_ptr elm;
	create_element(L"table", L"database-range", elm, &context_);
	table_database_range * d_range = dynamic_cast<table_database_range*>(elm.get());

	if (!d_range)return;

	if (std::wstring::npos == ref.find(L"!") )
	{
		ref = quoted_sheet_ref(table_state_list_.back()->office_table_name_, ref);
	}
	formulasconvert::oox2odf_converter formulas_converter;

	std::wstring odf_range = formulas_converter.convert_named_ref(ref);

	d_range->table_target_range_address_ = odf_range;
	d_range->table_display_filter_buttons_= true;
	range_start(ref, d_range->range_col_start_, d_range->range_row_start_);

	d_range->table_name_ = L"__Anonymous_Sheet_DB__" + std::to_wstring(table_database_ranges_.elements.size() + 1);

	table_database_ranges_.root->add_child_element(elm);
	table_database_ranges_.elements.push_back(elm);

}
// sheet!ref for oox2odf_converter, with the sheet name quoted unless it is a plain word.
static std::wstring pivot_sheet_ref(const std::wstring &sheet, const std::wstring &ref)
{
	for (wchar_t c : sheet)
	{
		if (!iswalnum(c) && c != L'_')
			return L"'" + boost::algorithm::replace_all_copy(sheet, L"'", L"''") + L"'!" + ref;
	}
	return sheet + L"!" + ref;
}
office_element_ptr ods_table_context::start_pivot_table(const std::wstring &name, const std::wstring &target_ref,
														const std::wstring &source_sheet, const std::wstring &source_ref)
{
	office_element_ptr elm;
	// A pilot table without its source and place is not valid ODF; write none at all.
	if (target_ref.empty() || source_sheet.empty() || source_ref.empty()) return elm;

	create_element(L"table", L"data-pilot-table", elm, &context_);
	table_data_pilot_table *pilot_table = dynamic_cast<table_data_pilot_table*>(elm.get());

	if (!pilot_table) return office_element_ptr();

	formulasconvert::oox2odf_converter formulas_converter;

	pilot_table->table_name_ = name;
	pilot_table->table_target_range_address_ =
		formulas_converter.convert_named_ref(pivot_sheet_ref(state()->office_table_name_, target_ref));

	office_element_ptr source_elm;
	create_element(L"table", L"source-cell-range", source_elm, &context_);
	table_source_cell_range *source = dynamic_cast<table_source_cell_range*>(source_elm.get());
	if (source)
	{
		source->table_cell_range_address_ =
			formulas_converter.convert_named_ref(pivot_sheet_ref(source_sheet, source_ref));
		pilot_table->add_child_element(source_elm);
	}

	if (!table_pivots_.root) create_element(L"table", L"data-pilot-tables", table_pivots_.root, &context_);
	table_pivots_.root->add_child_element(elm);

	state()->start_pilot_table(elm);
	return elm;
}
void ods_table_context::end_pivot_table()
{
	state()->end_pilot_table();
}
bool ods_table_context::start_data_validation( const std::wstring &strRef, int type)
{
	if (!table_content_validations_.root) create_element(L"table", L"content-validations", table_content_validations_.root, &context_);

	office_element_ptr elm;
	create_element(L"table", L"content-validation", elm, &context_);
	table_content_validation *validation = dynamic_cast<table_content_validation*>(elm.get());

	if (!validation) return false;

	std::vector<std::wstring> arRefs;
	boost::algorithm::split(arRefs, strRef, boost::algorithm::is_any_of(L" "), boost::algorithm::token_compress_on);
	
	data_validation_state validation_state;
	validation_state.name	= L"DataValidation_" + std::to_wstring(++count_validations_);
	validation_state.elm	= elm;
	validation_state.type	= type;
	
	for (size_t i = 0; i < arRefs.size(); i++)
	{
		data_validation_state::_ref ref;
		ref.ref = arRefs[i];
		
		size_t r = arRefs[i].rfind(L":");
		if (r == std::wstring::npos)
		{
			utils::parsing_ref (arRefs[i].substr(0, r), ref.col_start, ref.row_start);
			ref.col_end = ref.col_start;
			ref.row_end = ref.row_start;
		}
		else
		{
			utils::parsing_ref (arRefs[i].substr(0, r), ref.col_start, ref.row_start);
			utils::parsing_ref (arRefs[i].substr(r + 1, arRefs[i].size() - r), ref.col_end, ref.row_end);
		}

		validation_state.refs.push_back(ref);	
	}

	if (validation_state.refs.empty()) return false;

	validation->table_base_cell_address_	= state()->office_table_name_ + L"." + getCellAddress(validation_state.refs[0].col_start - 1, validation_state.refs[0].row_start - 1);
	validation->table_name_					= validation_state.name;

	table_content_validations_.root->add_child_element(elm);
	table_content_validations_.elements.push_back(elm);

	state()->data_validations_.push_back(validation_state);

	return true;
}
void ods_table_context::set_data_validation_allow_empty(bool val)
{
	if (state()->data_validations_.empty()) return;
	
	table_content_validation *validation = dynamic_cast<table_content_validation*>(state()->data_validations_.back().elm.get());
	validation->table_allowempty_cell_ = val;
}
void ods_table_context::set_data_validation_operator(int val)
{
	if (state()->data_validations_.empty()) return;

	state()->data_validations_.back().operator_ = val;
}
void ods_table_context::set_data_validation_content( std::wstring oox_formula1, std::wstring oox_formula2)
{
	if (state()->data_validations_.empty()) return;
	if (oox_formula1.empty() && oox_formula2.empty()) return;
	
	std::wstring odf_formula1, odf_formula2;
	if (false == oox_formula1.empty() && oox_formula1[0] == L'\"' && oox_formula1[oox_formula1.length() - 1] == L'\"')
	{
		oox_formula1 = oox_formula1.substr(1, oox_formula1.length() - 2);

		std::vector<std::wstring> arItems;
		boost::algorithm::split(arItems, oox_formula1, boost::algorithm::is_any_of(L","), boost::algorithm::token_compress_on);
		
		for (size_t i = 0; i < arItems.size(); ++i)
		{
			odf_formula1 += L"\"" + arItems[i] + L"\"" + (i < arItems.size() - 1 ? L";" : L"");
		}
	}
	else
	{
		formulasconvert::oox2odf_converter formulas_converter;

		odf_formula1 = formulas_converter.convert_formula(oox_formula1);

		if (false == odf_formula1.empty())
		{
			odf_formula1 = odf_formula1.substr(4);
		}
    }
    if (false == oox_formula2.empty() && oox_formula2[0] == L'\"' && oox_formula2[oox_formula2.length() - 1] == L'\"')
    {
        oox_formula2 = oox_formula1.substr(1, oox_formula2.length() - 2);
        
        std::vector<std::wstring> arItems;
        std::wstring str = oox_formula2.substr(1, oox_formula1.length() - 2);
        boost::algorithm::split(arItems, str,
                                boost::algorithm::is_any_of(L","),
                                boost::algorithm::token_compress_on);
        
        for (size_t i = 0; i < arItems.size(); ++i)
        {
            odf_formula2 += L"\"" + arItems[i] + L"\"" + (i < arItems.size() - 1 ? L";" : L"");
        }
    }
    else
    {
		formulasconvert::oox2odf_converter formulas_converter;

		odf_formula2 = formulas_converter.convert_formula(oox_formula2);

		if (false == odf_formula2.empty())
		{
			odf_formula2 = odf_formula2.substr(4);
		}
	}
	table_content_validation *validation = dynamic_cast<table_content_validation*>(state()->data_validations_.back().elm.get());
	
	std::wstring odf_condition;

	if (state()->data_validations_.back().type == 5) odf_condition = L"cell-content-text-length";
	else odf_condition = L"cell-content";

	switch(state()->data_validations_.back().operator_)
	{
		case 1: // SimpleTypes::spreadsheet::operatorNotBetween
			odf_condition += L"-is-not-between(" + odf_formula1 + L"," + odf_formula2 + L")"; break;
		case 2: // SimpleTypes::spreadsheet::operatorEqual
			odf_condition += L"()==" + odf_formula1; break;
		case 3: // SimpleTypes::spreadsheet::operatorNotEqual
			odf_condition += L"()!=" + odf_formula1; break;
		case 4: // SimpleTypes::spreadsheet::operatorLessThan
			odf_condition += L"()<" + odf_formula1; break;
		case 5: // SimpleTypes::spreadsheet::operatorLessThanOrEqual
			odf_condition += L"()<=" + odf_formula1; break;
		case 6: // SimpleTypes::spreadsheet::operatorGreaterThan
			odf_condition += L"()>" + odf_formula1; break;
		case 7: // SimpleTypes::spreadsheet::operatorGreaterThanOrEqual
			odf_condition += L"()>=" + odf_formula1; break;
		case 0: // SimpleTypes::spreadsheet::operatorBetween
		default:
			odf_condition +=  + L"-is-between(" + odf_formula1 + L"," + odf_formula2 + L")"; break;
	}
	switch (state()->data_validations_.back().type)
	{
		case 0://SimpleTypes::spreadsheet::validationTypeNone:
		{
			odf_condition.clear();
		}break;
		case 1://SimpleTypes::spreadsheet::validationTypeCustom:
		{
			odf_condition = L"of:is-true-formula(" + odf_formula1 + L")";
		}break;
		case 2://SimpleTypes::spreadsheet::validationTypeDate:
		{
			odf_condition = L"of:cell-content-is-date() and " + odf_condition;
		}break;
		case 3://SimpleTypes::spreadsheet::validationTypeDecimal:
		{
			odf_condition = L"of:cell-content-is-decimal-number() and " + odf_condition;
		}break;
		case 4://SimpleTypes::spreadsheet::validationTypeList:	
		{
			odf_condition = L"of:cell-content-is-in-list(" + odf_formula1 + L")";
		}break;
		case 6://SimpleTypes::spreadsheet::validationTypeTime:
		{
			odf_condition = L"of:cell-content-is-time() and " + odf_condition;
		}break;
		case 7://SimpleTypes::spreadsheet::validationTypeWhole:
		{
			odf_condition = L"of:cell-content-is-whole-number() and " + odf_condition;
		}break;
		case 5://SimpleTypes::spreadsheet::validationTypeTextLength:
		default:
		{
			odf_condition = L"of:" + odf_condition;
		}break;	
	}
	state()->data_validations_.back().condition = odf_condition;
	
	validation->table_condition_ = odf_condition;
}
void ods_table_context::set_data_validation_error(const std::wstring &title, const std::wstring &content, bool display, int type)
{
	if (state()->data_validations_.empty()) return;

	office_element_ptr elm;
	create_element(L"table", L"error-message", elm, &context_);

	table_content_validations_.elements.back()->add_child_element(elm);

	table_error_message *error_message = dynamic_cast<table_error_message*>(elm.get());

	if (error_message)
	{
		error_message->table_message_type_ = (odf_types::message_type::type)type;
		error_message->table_display_ = display;
		if (false == title.empty()) error_message->table_title_ = title;

		//error_message->message_type_

		if (false == content.empty())
		{
			error_message->create_child_element(L"text", L"p");
			text_p *p = dynamic_cast<text_p*>(error_message->content_.back().get());
			if (p)
			{
				p->add_text(content);
			}
		}
	}
}
void ods_table_context::set_data_validation_promt(const std::wstring &title, const std::wstring &content, bool display)
{
	if (state()->data_validations_.empty()) return;

	office_element_ptr elm;
	create_element(L"table", L"help-message", elm, &context_);
	
	table_content_validations_.elements.back()->add_child_element(elm);
	
	table_help_message *help_message = dynamic_cast<table_help_message*>(elm.get());

	if (help_message)
	{
		help_message->table_display_ = display;
		
		if (false == title.empty()) help_message->table_title_ = title;

		if (false == content.empty())
		{
			help_message->create_child_element(L"text", L"p");
			text_p *p = dynamic_cast<text_p*>(help_message->content_.back().get());
			if (p)
			{
				p->add_text(content);
			}
		}	
	}
}
void ods_table_context::end_data_validation()
{
}

void ods_table_context::start_defined_expressions(office_element_ptr & root_elm)
{
	table_defined_expressions_.root = root_elm;
}

void ods_table_context::add_defined_range(const std::wstring & name, const std::wstring & cell_range, int sheet_id, bool printable)
{
	office_element_ptr elm;
	create_element(L"table", L"named-range",elm, &context_);
	
	table_named_range* named_range = dynamic_cast<table_named_range*>(elm.get());
	if (named_range == NULL)return;

	formulasconvert::oox2odf_converter formulas_converter;

	std::wstring odf_range = formulas_converter.convert_named_ref(cell_range);//todo - split conversion of ranges/ranges into with [] and without
	
	std::wstring odf_base_cell = formulas_converter.get_table_name();

	named_range->table_name_ = name;
	named_range->table_cell_range_address_ = odf_range;
	
	if (printable)
		named_range->table_range_usable_as_ = L"print-range";
	
	if (false == odf_base_cell.empty())
		named_range->table_base_cell_address_ = odf_base_cell;

	table_defined_expressions_.elements.push_back(elm);
	
	if (sheet_id >= 0 && sheet_id < (int)table_state_list_.size())
	{
		table_state_list_[sheet_id]->add_definded_expression(elm);

		if (printable)
		{
			XmlUtils::replace_all( odf_range, L"[", L"");
			XmlUtils::replace_all( odf_range, L"]", L"");
			XmlUtils::replace_all( odf_range, L";", L" ");

			table_state_list_[sheet_id]->set_table_print_ranges(odf_range);
		}
	}
	else
	{
		if (!table_defined_expressions_.root)create_element(L"table", L"named-expressions",table_defined_expressions_.root,&context_);

		table_defined_expressions_.root->add_child_element(elm);
	}

}
void ods_table_context::add_defined_expression(const std::wstring & name, const std::wstring & value, int sheet_id, bool printable)
{
	formulasconvert::oox2odf_converter formulas_converter;
	
	bool simple_range = formulas_converter.is_simple_ref(value);

	if (simple_range)//if simple - range, complex - expression
		return add_defined_range (name, value, sheet_id, printable);

	office_element_ptr elm;
	create_element(L"table", L"named-expression",elm, &context_);
	
	table_named_expression* named_expression = dynamic_cast<table_named_expression*>(elm.get());
	if (named_expression == NULL)return;


	std::wstring odf_value		= formulas_converter.convert_named_formula(value);
	std::wstring odf_base_cell	= formulas_converter.get_table_name();

	named_expression->table_name_		= name;
	named_expression->table_expression_ = odf_value;
	
	if (sheet_id >=0 && sheet_id < table_state_list_.size())
	{
		odf_base_cell = L"$" + table_state_list_[sheet_id]->office_table_name_ + L".$A$1";
		table_state_list_[sheet_id]->add_definded_expression(elm);
		
		if ( printable)
		{
			// table:print-ranges holds cell range addresses, not a formula: convert the print area as a
			// reference, as add_defined_range does, instead of passing on the "of:=" formula.
			std::wstring odf_ranges = formulas_converter.convert_named_ref(value);

			XmlUtils::replace_all( odf_ranges, L"[", L"");
			XmlUtils::replace_all( odf_ranges, L"]", L"");
			XmlUtils::replace_all( odf_ranges, L";", L" ");

			table_state_list_[sheet_id]->set_table_print_ranges(odf_ranges);
		}
	}
	else
	{
		if (!table_defined_expressions_.root)create_element(L"table", L"named-expressions", table_defined_expressions_.root, &context_);
		table_defined_expressions_.root->add_child_element(elm);
	}

	if (!odf_base_cell.empty())
		named_expression->table_base_cell_address_ =  odf_base_cell;

	table_defined_expressions_.elements.push_back(elm);
}

void ods_table_context::start_table(office_element_ptr & elm)
{
	table_state_list_.push_back( boost::make_shared<ods_table_state>(&context_, elm) );
	
	std::wstring style_name_new = L"ta" + boost::lexical_cast<std::wstring>(table_state_list_.size());

	office_element_ptr& style = context_.styles_context()->add_or_find(style_name_new, style_family::Table, true);
	style->create_child_element(L"style", L"table-properties");

	state()->set_table_style(style);
	state()->set_table_hidden(false);

	//for page properties, not table properties, need to create a master-page with page layout and link it by name to the table style
	//and here, because on the other hand, these are STILL sheet properties. that is, the sheet properties are divided into page and table properties ..
	//TODO
	//????
}

void ods_table_context::end_table()
{
	state()->check_spanned_cells();
}

}
}
