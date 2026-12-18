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
#pragma once

#include <iosfwd>
#include <string>
#include <vector>
#include <CPOptional.h>
#include <xml/xmlelement.h>
#include <xml/nodetype.h>

#include "office_elements_create.h"

#include "../../DataTypes/bool.h"

namespace cpdoccore { 
namespace odf_writer {

/// \brief  one table:filter-condition of a database range filter
struct table_filter_condition_state
{
	int							field_number = 0;	// column offset in the range
	std::wstring				operator_;			// table:operator
	std::wstring				value;
	bool						is_number = false;	// table:data-type="number"
	std::vector<std::wstring>	set_items;			// table:filter-set-item values
};

/// \brief  the conditions of one filtered column, joined by and or by or
struct table_filter_column_state
{
	bool										is_or = false;
	std::vector<table_filter_condition_state>	conditions;
};

/// \brief  one table:sort-by key of a database range sort
struct table_sort_key_state
{
	int		field_number = 0;	// column offset in the range (row offset when the range sorts columns)
	bool	descending = false;	// table:order
};

/// \brief  the table:sort of a database range
struct table_sort_state
{
	bool								case_sensitive = false;	// table:case-sensitive
	bool								by_column = false;		// table:orientation="column" on the range
	std::vector<table_sort_key_state>	keys;
};

/// \brief  table:named-expressions
class table_database_ranges : public office_element_impl<table_database_ranges>
{
public:
    static const wchar_t * ns;
    static const wchar_t * name;

    static const ElementType type = typeTableDatabaseRanges;

    

	virtual void create_child_element(const std::wstring & Ns, const std::wstring & Name);
    virtual void add_child_element( const office_element_ptr & child_element);

    virtual void serialize(std::wostream & _Wostream);

    office_element_ptr_array database_ranges_;

};

CP_REGISTER_OFFICE_ELEMENT2(table_database_ranges);

/// \brief  table:named-range
class table_database_range: public office_element_impl<table_database_range>
{
public:
    static const wchar_t * ns;
    static const wchar_t * name;

    static const ElementType type = typeTableDatabaseRange;

    

	virtual void create_child_element(const std::wstring & Ns, const std::wstring & Name){}
	virtual void add_child_element( const office_element_ptr & child_element){}

    virtual void serialize(std::wostream & _Wostream);
	void serialize_filter_conditions(std::wostream & _Wostream,
		const std::vector<table_filter_condition_state> & conditions, int field_shift);

    _CP_OPT(std::wstring)		table_name_;
    _CP_OPT(std::wstring)		table_target_range_address_;

	_CP_OPT(odf_types::Bool)	table_display_filter_buttons_;

	// table:filter: the columns are joined by and
	std::vector<table_filter_column_state> filter_columns_;

	// table:sort, written after table:filter
	table_sort_state sort_;

	// first column and row of the range (0-based, -1 = not known): with table:orientation="column"
	// LibreOffice counts the field numbers of the filter from the first row of the range
	int range_col_start_ = -1;
	int range_row_start_ = -1;

};

CP_REGISTER_OFFICE_ELEMENT2(table_database_range);


}
}
