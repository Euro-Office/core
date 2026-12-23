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

#include "table_named_expressions.h"

#include <boost/make_shared.hpp>
#include <xml/xmlchar.h>

#include "serialize_elements.h"
#include "odfcontext.h"
#include "odf_document.h"


namespace cpdoccore { 
namespace odf_reader {

namespace
{
	const wchar_t print_area_name[] = L"_xlnm.Print_Area";

	// Built-in names compare case-insensitively (ASCII), as in Excel.
	bool is_print_area_name(const std::wstring & name)
	{
		const std::wstring builtin(print_area_name);
		if (name.size() != builtin.size())
			return false;
		for (size_t i = 0; i < name.size(); i++)
		{
			wchar_t a = name[i], b = builtin[i];
			if (a >= L'A' && a <= L'Z') a = a - L'A' + L'a';
			if (b >= L'A' && b <= L'Z') b = b - L'A' + L'a';
			if (a != b)
				return false;
		}
		return true;
	}

	// A sheet-local "_xlnm.Print_Area" named range or expression (as earlier XLSX -> ODS conversions wrote it)
	// is the built-in print area of its sheet. A sheet has one print area: a table with table:print-ranges has
	// it already (xlsx_table_context::set_print_area runs before the table's named expressions), so a second
	// definition is dropped, and each further save would otherwise add one more name. Built-in names are
	// scoped by localSheetId, so they do not take part in the renaming of user names.
	// Returns true when the name was handled here.
	bool convert_sheet_print_area(oox::xlsx_conversion_context & Context, const std::wstring & name,
								  const std::wstring & ref, bool formula, int tableId)
	{
		if (tableId < 0 || !is_print_area_name(name))
			return false;

		if (!Context.get_xlsx_defined_names().contains(print_area_name, tableId))
			Context.get_xlsx_defined_names().add(print_area_name, ref, formula, tableId);
		return true;
	}

	// Defined names are unique per scope: the workbook, or one sheet. ODF and OOXML both allow the same name
	// in different scopes (a formula uses its sheet's name before the workbook's), so such a name is kept;
	// renaming it would leave the formulas that use it pointing at the other scope or at nothing. Only a
	// repeat in the same scope, or the name of a database range, gets a suffix. A table name may not repeat
	// any defined name, and whether a database range is written as a table is decided later, so it is
	// treated like one. The suffixed name is recorded in its scope too, so a later name cannot repeat it.
	std::wstring unique_defined_name(oox::xlsx_conversion_context & Context, const std::wstring & name, int tableId)
	{
		std::map<std::wstring, int>::iterator pFind = Context.mapUsedNames_.find(name);
		if (pFind == Context.mapUsedNames_.end())
			pFind = Context.mapUsedNames_.insert(std::make_pair(name, 1)).first;

		const bool repeated = !Context.setUsedScopedNames_.insert(std::make_pair(tableId, name)).second;
		if (!repeated && Context.setDatabaseRangeNames_.find(name) == Context.setDatabaseRangeNames_.end())
			return name;

		std::wstring renamed;
		do
		{
			renamed = name + L"_" + std::to_wstring(pFind->second);
			pFind->second++;
		} while (!Context.setUsedScopedNames_.insert(std::make_pair(tableId, renamed)).second
				 || Context.setDatabaseRangeNames_.find(renamed) != Context.setDatabaseRangeNames_.end());
		return renamed;
	}
}



// table:table-source
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * table_named_expressions::ns = L"table";
const wchar_t * table_named_expressions::name = L"named-expressions";

void table_named_expressions::add_attributes(const xml::attributes_wc_ptr & Attributes )
{

}

void table_named_expressions::add_child_element(xml::sax * Reader,
                                                const std::wstring & Ns,
                                                const std::wstring & Name)
{
    CP_CREATE_ELEMENT(content_);
}

void table_named_expressions::docx_convert(oox::docx_conversion_context & Context)
{
}

void table_named_expressions::xlsx_convert(oox::xlsx_conversion_context & Context)
{
	for (size_t i = 0; i < content_.size(); i++)
    {
        content_[i]->xlsx_convert(Context);
    }
}

// table:named-range
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * table_named_range::ns = L"table";
const wchar_t * table_named_range::name = L"named-range";

void table_named_range::docx_convert(oox::docx_conversion_context & Context)
{

}

void table_named_range::xlsx_convert(oox::xlsx_conversion_context & Context)
{
    if (table_cell_range_address_ && table_name_)
    {
		int tableId = -1;
		if (Context.get_table_context().state())
		{
			tableId = Context.get_table_context().state()->get_table_id();
		}
		std::wstring name = table_name_.get();
		if (convert_sheet_print_area(Context, name, table_cell_range_address_.get(), false, tableId))
			return;

		name = unique_defined_name(Context, name, tableId);
		
		Context.get_xlsx_defined_names().add(name, table_cell_range_address_.get(), false, tableId);
    }
}

void table_named_range::add_attributes(xml::attributes_wc_ptr const & Attributes)
{
    CP_APPLY_ATTR(L"table:name",				table_name_);
    CP_APPLY_ATTR(L"table:cell-range-address",	table_cell_range_address_);
    CP_APPLY_ATTR(L"table:base-cell-address",	table_base_cell_address_);
}

void table_named_range::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}

// table:named-expression
//////////////////////////////////////////////////////////////////////////////////////////////////
const wchar_t * table_named_expression::ns = L"table";
const wchar_t * table_named_expression::name = L"named-expression";

void table_named_expression::docx_convert(oox::docx_conversion_context & Context)
{

}

void table_named_expression::xlsx_convert(oox::xlsx_conversion_context & Context)
{
    if (table_expression_ && table_name_)
    {
 		int tableId = -1;
		if (Context.get_table_context().state())
		{
			tableId = Context.get_table_context().state()->get_table_id();
		}
		std::wstring name = table_name_.get();
		if (convert_sheet_print_area(Context, name, table_expression_.get(), true, tableId))
			return;

		name = unique_defined_name(Context, name, tableId);
        Context.get_xlsx_defined_names().add(name, table_expression_.get(), true, tableId);
    }
}

void table_named_expression::add_attributes(xml::attributes_wc_ptr const & Attributes)
{
    CP_APPLY_ATTR(L"table:name", table_name_);
    CP_APPLY_ATTR(L"table:expression", table_expression_);
    CP_APPLY_ATTR(L"table:base-cell-address", table_base_cell_address_);
}

void table_named_expression::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM();
}

}
}
