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

#include "table.h"
#include "text_elements.h"

#include <xml/utils.h>
#include "odf_document.h"
#include <xml/simple_xml_writer.h>

#include <boost/lexical_cast.hpp>

#include <algorithm>
#include <map>
#include <cmath>

#include "serialize_elements.h"
#include "odfcontext.h"
#include "number_style.h"
#include "calcs_styles.h"
#include "search_table_cell.h"

#include "../../Reader/Converter/xlsx_utils.h"
#include "../../Reader/Converter/xlsx_cell_format.h"
#include "../../Formulas/formulasconvert.h"

namespace cpdoccore { 

	using namespace odf_types;

namespace odf_reader {

static formulasconvert::odf2oox_converter formulas_converter;


int table_table_cell_content::xlsx_convert(oox::xlsx_conversion_context & Context, text_format_properties_ptr text_properties, bool need_cache)
{
	if (elements_.empty()) return -1;

    Context.get_table_context().start_cell_content();
	Context.get_text_context()->set_cell_text_properties(text_properties);
    
	for (size_t i = 0 ; i < elements_.size(); i++)
    {
        elements_[i]->xlsx_convert(Context);
		if ((i < elements_.size() - 1) && (elements_[i + 1]->get_type() == typeTextP))
		{
			Context.get_text_context()->start_paragraph(L"");
			Context.get_text_context()->start_span(L"");
			Context.get_text_context()->add_text(L"\n");
			Context.get_text_context()->end_span();
			Context.get_text_context()->end_paragraph();
		}
	}
   
	const int sharedStrId = Context.get_table_context().end_cell_content(need_cache);
    return sharedStrId;
}

// Rows that get no row element. The first row after a closed group still gets one, with collapsed="1" (see
// xlsx_table_state::take_row_collapsed).
void table_table_row::add_skipped_rows(oox::xlsx_conversion_context & Context)
{
	unsigned int count = attlist_.table_number_rows_repeated_;
	if (count > 0 && Context.get_table_context().state()->take_row_collapsed())
	{
		Context.get_table_context().state()->add_empty_row(1, bHeader);
		CP_XML_WRITER(Context.current_sheet().sheetData())
		{
			CP_XML_NODE(L"row")
			{
				CP_XML_ATTR(L"r", Context.current_table_row() + 1);
				CP_XML_ATTR(L"collapsed", 1);
				if (attlist_.table_visibility_.get_type() != table_visibility::Visible)
					CP_XML_ATTR(L"hidden", 1);
			}
		}
		count--;
	}
	if (count > 0)
		Context.get_table_context().state()->add_empty_row(count, bHeader);
}

void table_table_row::xlsx_convert(oox::xlsx_conversion_context & Context)
{
	// After a long run of empty rows (below) the rest of the table is skipped, except rows with content: LibreOffice
	// usually writes a gap of more than 0x0f00 empty rows as one such run, and the data after the gap would be lost.
	// Empty rows stay skipped, even with a cell style, and so do rows starting past the last sheet row (1048576).
	bool bEndTable = Context.get_table_context().state()->get_end_table() &&
		(empty_content_cells(false) || Context.current_table_row() + 1 >= 1048576);
	
	if (attlist_.table_number_rows_repeated_ > 1 && empty())
	{
		add_skipped_rows(Context);
		return;
	}
	if (attlist_.table_number_rows_repeated_ > 0x0f00 && empty_content_cells(false) || bEndTable)//0xf000 - conv_KDZO3J3xLIbZ5fC0HR0__xlsx.ods
	{
		Context.get_table_context().state()->set_end_table();
		add_skipped_rows(Context);
		return;		//conv_hSX8n3lVbhALjt0aafg__xlsx.ods, conv_MA2CauoNfX_7ejKS5eg__xlsx.ods
	}

    std::wostream & strm = Context.current_sheet().sheetData();
/// processing styles for row -
	size_t Default_Cell_style_in_row_ = 0; 

    const std::wstring rowStyleName			= attlist_.table_style_name_.get_value_or(L"");
    const std::wstring defaultCellStyleName = attlist_.table_default_cell_style_name_.get_value_or( L"");

	style_instance * instStyle_CellDefault = 
				Context.root()->odf_context().styleContainer().style_by_name(defaultCellStyleName, style_family::TableCell, false/*false*/);
	
	style_table_cell_properties * prop_CellDefault = NULL;
	
	if ((instStyle_CellDefault) && (instStyle_CellDefault->content())) 
		prop_CellDefault = instStyle_CellDefault->content()->get_style_table_cell_properties();
//custom cell style settings in a given row

	if (prop_CellDefault) //Check that there is a custom for row, and then we'll calculate the style
	{
		odf_reader::style_table_cell_properties_attlist	cellFormatProperties = calc_table_cell_properties(instStyle_CellDefault);
		Default_Cell_style_in_row_ = Context.get_style_manager().xfId(NULL,NULL, &cellFormatProperties, NULL, L"", 0, true);	
	}
	//There is no cell style for the row: take the style of the last cell if it repeats to the end of the row
	//(then there is no need to write empty cells)
	size_t trailing_xf = 0;
	const bool bTrailingFormat = !prop_CellDefault && trailing_cells_format(Context, trailing_xf);
	if (bTrailingFormat)
		Default_Cell_style_in_row_ = trailing_xf;

	for (size_t i = 0; i < content_.size(); i++)
	{
		if (table_table_cell * cell = dynamic_cast<table_table_cell*>(content_[i].get()))
		{
			cell->row_has_format_ = bTrailingFormat && trailing_xf > 0;
			cell->is_row_format_ = bTrailingFormat && i == content_.size() - 1;
		}
		else if (table_covered_table_cell * covered = dynamic_cast<table_covered_table_cell*>(content_[i].get()))
			covered->row_has_format_ = bTrailingFormat && trailing_xf > 0;
	}
//////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
	bool skip_next_row = false;

    std::wstring ht		= L"";
	bool custom_height	= false;
	// A row without a row height has the standard height of LibreOffice (256 twips = 12.8 pt), and the shapes on the
	// sheet are placed in rows of that height. Such a row gets no ht, so the spreadsheet application draws it at its
	// default height. The table metrics measure the shapes with this height, as with 2.26 cm for a column without a
	// width
	double row_height	= 12.8;
	bool fit_height		= false;

	bool bBreakAfter = false, bBreakBefore = false;

    odf_read_context & odfContext = Context.root()->odf_context();

    odf_reader::style_instance * rowStyle = odfContext.styleContainer().style_by_name(rowStyleName, odf_types::style_family::TableRow,false/*false*/);
    if ((rowStyle) && (rowStyle->content()))
	{
		const odf_reader::style_table_row_properties * prop = rowStyle->content()->get_style_table_row_properties();
		if ((prop) && (prop->attlist_.style_row_height_))
		{
			row_height = prop->attlist_.style_row_height_->get_value_unit(odf_types::length::pt);
			custom_height = !(prop->attlist_.style_use_optimal_row_height_ && *prop->attlist_.style_use_optimal_row_height_);

			if ((prop->attlist_.style_use_optimal_row_height_) && 
						(*prop->attlist_.style_use_optimal_row_height_==true))
			{
				// LibreOffice fits such a row to its content when it loads the file, and so does the spreadsheet
				// application for a row without a custom height; the stored height may come from other fonts.
				fit_height = !cells_padded(Context);
			}

			std::wstringstream ht_s;
			ht_s.precision(3);
			ht_s << std::fixed << row_height;
			ht = ht_s.str();    
		}
		if ((prop->attlist_.common_break_attlist_.fo_break_before_) && 
			(prop->attlist_.common_break_attlist_.fo_break_before_->get_type() == odf_types::fo_break::Page))
		{
			bBreakBefore = true;
		}
		else if ((prop) && ((prop->attlist_.common_break_attlist_.fo_break_after_) && 
			(prop->attlist_.common_break_attlist_.fo_break_after_->get_type() == odf_types::fo_break::Page)))
		{
			bBreakAfter = true;
		}
	}
	int row_current = Context.current_table_row() + 1;

    bool hidden = attlist_.table_visibility_.get_type() == table_visibility::Collapse;
	bool filter = attlist_.table_visibility_.get_type() == table_visibility::Filter;

    for (unsigned int i = 0; i < attlist_.table_number_rows_repeated_; ++i)
    {
		// The repeat count comes from the file: no repetition past the last sheet row is written.
		if (Context.current_table_row() + 1 >= 1048576)
			break;
        Context.get_table_context().state()->start_row(rowStyleName, defaultCellStyleName, bHeader);
		
		if (bBreakBefore)	Context.get_table_context().state()->set_row_break_before();
		if (bBreakAfter)	Context.get_table_context().state()->set_row_break_after();

        if (!skip_next_row)
        {
           CP_XML_WRITER(strm)
            {
                CP_XML_NODE(L"row")
                {
                    CP_XML_ATTR(L"r", Context.current_table_row() + 1);

					if (false == Context.get_table_context().state()->group_rows_.empty())
					{
						//std::wstring str_spans = std::to_wstring(Context.get_table_context().state()->group_row_.count);
						//str_spans = str_spans + L":";
						int columns = Context.get_table_context().columns_count();
						if (columns > 0x4000) columns = 0x4000;
						std::wstring str_spans = L"1:" + std::to_wstring(columns);

						CP_XML_ATTR(L"outlineLevel", Context.get_table_context().state()->group_rows_.size());
						CP_XML_ATTR(L"spans", str_spans);						
					}					
					if (Context.get_table_context().state()->take_row_collapsed())
					{
						CP_XML_ATTR(L"collapsed", 1);
					}

                    if (hidden || filter)
                    {
                        CP_XML_ATTR(L"hidden", 1);                        
                    }

                    if (!ht.empty())
                    {
                        CP_XML_ATTR(L"ht", ht);                                            
                        if (!fit_height)
                            CP_XML_ATTR(L"customHeight", 1);
                    }
					if (Default_Cell_style_in_row_ > 0)
					{
						CP_XML_ATTR(L"customFormat", 1);
						CP_XML_ATTR(L"s", Default_Cell_style_in_row_ );
					}


                    CP_XML_STREAM();

					for (size_t i = 0 ; i < content_.size(); i++)
                    {
						office_element_ptr & elm = content_[i];

						if (i  == content_.size() - 1) //mark last cell in row (for skip empty styled)
						{
							table_table_cell			*cell			= dynamic_cast<table_table_cell*>		(elm.get());
							table_covered_table_cell	*covered_cell	= dynamic_cast<table_covered_table_cell*>(elm.get());
							
							if (cell)				cell->last_cell_			= true;
							else if (covered_cell)	covered_cell->last_cell_	= true;
						}
						elm->xlsx_convert(Context);
                    }
					if (bTrailingFormat && trailing_xf > 0) // a formatted row is not empty: write every repetition of it
						Context.get_table_context().state()->non_empty_row();
                }
            }
        }
        Context.get_table_context().state()->end_row();

		if (Context.get_table_context().state()->is_empty_row() && Context.get_table_context().state()->group_rows_.empty())
		{
			// empty rows with a fixed height still need one row element each; optimal-height
			// gaps stay one element, LibreOffice writes them for every run of empty rows
			skip_next_row = !custom_height;
			if (attlist_.table_number_rows_repeated_ > 0xf000)
				break;//Уведомление_о_вручении.ods (sheet 1)
		}
		if (content_.size() > 0 && attlist_.table_number_rows_repeated_ > 1000)
		{
			table_table_cell * table_cell = dynamic_cast<table_table_cell *>(content_[0].get());
			if ((table_cell) && (table_cell->attlist_.table_number_columns_repeated_ > 1000))
			{
				break;//Уведомление_о_вручении.ods (sheet 2)
			}
		}
    }

    Context.get_table_metrics().add_rows(attlist_.table_number_rows_repeated_, row_height, hidden);

}

void table_table_rows::xlsx_convert(oox::xlsx_conversion_context & Context)
{
   	for (size_t i = 0; i < content_.size(); i++)
	{
		content_[i]->xlsx_convert(Context);
    }
}

void table_table_header_rows::xlsx_convert(oox::xlsx_conversion_context & Context)
{
   	for (size_t i = 0; i < content_.size(); i++)
	{
		content_[i]->xlsx_convert(Context);
    }
}

void table_rows::xlsx_convert(oox::xlsx_conversion_context & Context)
{
    if (table_table_rows_)
        table_table_rows_->xlsx_convert(Context);
    else
    {
		while (table_table_row_.size() > 1)
		{
			table_table_row* row_last	= dynamic_cast<table_table_row*>(table_table_row_[table_table_row_.size() - 1].get());
			table_table_row* row_last_1	= dynamic_cast<table_table_row*>(table_table_row_[table_table_row_.size() - 2].get());

			std::wstring style		= row_last->attlist_.table_style_name_.get_value_or(L"");
			std::wstring style_1	= row_last_1->attlist_.table_style_name_.get_value_or(L"");
				
			if (style != style_1)break;			
			if (row_last_1->empty_content_cells() == false) break;				
			if (row_last->empty_content_cells() == false) break;

			row_last_1->attlist_.table_number_rows_repeated_ += row_last->attlist_.table_number_rows_repeated_;
			table_table_row_.pop_back();
		}
   		for (size_t i = 0; i < table_table_row_.size(); i++)
        {
            table_table_row_[i]->xlsx_convert(Context);
        }
    }    
}

void table_rows_no_group::xlsx_convert(oox::xlsx_conversion_context & Context)
{
    table_rows_1_.xlsx_convert(Context);
    
    if (table_table_header_rows_)
        table_table_header_rows_->xlsx_convert(Context);

    table_rows_2_.xlsx_convert(Context);    
}

void table_rows_and_groups::xlsx_convert(oox::xlsx_conversion_context & Context)
{
 	for (size_t i = 0; i < content_.size(); i++)
    {
        content_[i]->xlsx_convert(Context);
    }
}

void table_table_row_group::xlsx_convert(oox::xlsx_conversion_context & Context)
{
	Context.get_table_context().state()->start_table_row_group(attlist_.table_display_);
		table_rows_and_groups_.xlsx_convert(Context);
	Context.get_table_context().state()->end_table_row_group();
}

void table_table::xlsx_convert(oox::xlsx_conversion_context & Context)
{
    std::wstring tableStyleName	= attlist_.table_style_name_.get_value_or(L"");
    std::wstring tableName		= attlist_.table_name_.get_value_or(L"");

    _CP_LOG << L"[info][xlsx] process table \"" << tableName << L"\"\n" << std::endl;

	if (office_forms_)
	{
		office_forms_->xlsx_convert(Context);
	}

	std::wstring externalRef;
	std::wstring externalRef2;

	if (table_table_source_)
	{
		table_table_source* table_source = dynamic_cast<table_table_source*>( table_table_source_.get() );
		if ( table_source)
		{
			if (table_source->table_linked_source_attlist_.xlink_attlist_.href_)
			{
				externalRef = *table_source->table_linked_source_attlist_.xlink_attlist_.href_;
			}
			if (table_source->attlist_.table_table_name_)
			{
				externalRef2 = tableName; // - used in formula 
				tableName = *table_source->attlist_.table_table_name_;  // - only link to file

				size_t pos = externalRef2.find(L"#");
				if (pos != std::wstring::npos) externalRef2 = externalRef2.substr(0, pos);
				XmlUtils::replace_all(externalRef2, L"'", L"");
			}
		}
	}
    Context.start_table(tableName, tableStyleName, externalRef2);

	if (attlist_.table_protected_)
	{
		Context.get_table_context().set_protection(true, attlist_.table_protection_key_.get_value_or(L""), 
															attlist_.table_protection_key_digest_algorithm_.get_value_or(L""));
		table_table_protection* prot = dynamic_cast<table_table_protection*>( table_protection_.get() );
		if (prot)
		{
			if (prot->select_protected_cells)
				Context.get_table_context().state()->set_protection_select_protected_cells(*prot->select_protected_cells);
			if (prot->select_unprotected_cells)
				Context.get_table_context().state()->set_protection_select_unprotected_cells(*prot->select_unprotected_cells);

			if (prot->insert_columns)
				Context.get_table_context().state()->set_protection_insert_columns(*prot->insert_columns);
			if (prot->insert_rows)
				Context.get_table_context().state()->set_protection_insert_rows(*prot->insert_rows);
			if (prot->delete_columns)
				Context.get_table_context().state()->set_protection_delete_columns(*prot->delete_columns);
			if (prot->delete_rows)
				Context.get_table_context().state()->set_protection_delete_rows(*prot->delete_rows);
		}
	}

	if (attlist_.table_print_ranges_)
	{
		Context.get_table_context().set_print_area(*attlist_.table_print_ranges_);
	}
	table_columns_and_groups_.xlsx_convert(Context);

// check last rows for equal style and empties - collapsed

//<table:table-row table:style-name="ro3" table:number-rows-repeated="65353">
// <table:table-cell table:style-name="ce14" table:number-columns-repeated="5"/>
// <table:table-cell table:number-columns-repeated="1019"/>
//</table:table-row>
//<table:table-row table:style-name="ro3" table:number-rows-repeated="983017">
// <table:table-cell table:number-columns-repeated="1024"/>
//</table:table-row>
//<table:table-row table:style-name="ro3">
// <table:table-cell table:number-columns-repeated="1024"/>
//</table:table-row>

	if (table_rows_and_groups_.content_.empty() == false && table_rows_and_groups_.content_.back()->get_type() == typeTableTableRowNoGroup)
	{
		table_rows_no_group * rows = dynamic_cast<table_rows_no_group*>(table_rows_and_groups_.content_.back().get());
		rows->table_rows_1_.remove_equals_empty();
		rows->table_rows_2_.remove_equals_empty();
	}

    table_rows_and_groups_.xlsx_convert(Context);

    if (table_shapes_)
        table_shapes_->xlsx_convert(Context);

 	if (conditional_formats_)
		conditional_formats_->xlsx_convert(Context);

	if (sparkline_groups_)
	{
		sparkline_groups_->xlsx_convert(Context);
	}

	for (size_t i = 0 ; i < table_named_.size(); i++)
	{
		table_named_[i]->xlsx_convert(Context);
	}

	Context.end_table();
}

void table_columns::xlsx_convert(oox::xlsx_conversion_context & Context) 
{
    if (table_table_columns_)
        table_table_columns_->xlsx_convert(Context);

  	for (size_t i = 0; i < table_table_column_.size(); i++)
    {
        table_table_column_[i]->xlsx_convert(Context);
    }
}

void table_columns_no_group::xlsx_convert(oox::xlsx_conversion_context & Context)
{
    table_columns_1_.xlsx_convert(Context);
    
    if (table_table_header_columns_)
        table_table_header_columns_->xlsx_convert(Context);

    table_columns_2_.xlsx_convert(Context);
}

void table_columns_and_groups::xlsx_convert(oox::xlsx_conversion_context & Context) 
{
  	for (size_t i = 0; i < content_.size(); i++)
    {
		office_element_ptr & elm = content_[i];
        elm->xlsx_convert(Context);
    }
}

void table_table_header_columns::xlsx_convert(oox::xlsx_conversion_context & Context)
{
  	for (size_t i = 0; i < content_.size(); i++)
    {
		content_[i]->xlsx_convert(Context);
    }    
}

void table_table_column_group::xlsx_convert(oox::xlsx_conversion_context & Context) 
{
	Context.get_table_context().state()->start_table_column_group(attlist_.table_display_);
	table_columns_and_groups_.xlsx_convert(Context);
	Context.get_table_context().state()->end_table_column_group();
}

namespace {
// see ECMA-376 page 1768

// The column width in characters for a width in pixels. The editor draws a width w as
// (256 * w + 128 / mdw) / 256 * mdw pixels, mdw being the digit width of the default font
// rounded to whole pixels; the width includes the 5-pixel cell padding.
double pixToSize(double pixels, double maxDigitSize)
{ 
	if (pixels < 8) pixels = 8; //УВЕДОМЛЕНИЕ О ПРИБЫТИИ ИНОСТРАННОГО ГРАЖДАНИНА.ods

	const double mdw = std::max(1., std::round(maxDigitSize));
	const double chars = int((pixels - 5) / mdw * 100. + 0.5) / 100.;
	return int((chars * mdw + 5) / mdw * 256.) / 256.;
}

}

void table_table_column::xlsx_convert(oox::xlsx_conversion_context & Context)
{
    std::wostream & strm = Context.current_sheet().cols();

    const unsigned int columnsRepeated		= attlist_.table_number_columns_repeated_;
    const std::wstring styleName			= attlist_.table_style_name_.get_value_or(L"");
    const std::wstring defaultCellStyleName = attlist_.table_default_cell_style_name_.get_value_or(L"");


    int cMin = 0, cMax = 0;
    Context.start_table_column(columnsRepeated, defaultCellStyleName, cMin, cMax, bHeader);

	if ( cMin > 16384 ) return;
	if ( cMax > 16384 ) return;

    double pt_width = 0.0;
	double cm_width = 0.0;  
	double in_width = 0.0;  
    
	const bool hidden = attlist_.table_visibility_.get_type() == table_visibility::Collapse;
	const size_t outlineLevel = Context.get_table_context().state()->group_columns_.size();
	const bool collapsed = Context.get_table_context().state()->take_column_collapsed();

	_CP_OPT(double) xmlWidth;
	bool customWidth = false;

            if (attlist_.table_style_name_)
            {

				if (style_instance * inst = 
					Context.root()->odf_context().styleContainer().style_by_name(defaultCellStyleName, style_family::TableCell, false/*false*/))
				{
                    if (inst->content())
                    {
						if (const style_table_cell_properties * prop = inst->content()->get_style_table_cell_properties())
						{//make a check so that the default, that is, empty, style doesn't appear here
							odf_reader::style_table_cell_properties_attlist	cellFormatProperties = calc_table_cell_properties(inst);
							
							bool set_default = false;
							if (columnsRepeated > 100) set_default = true;

							size_t style_ = Context.get_style_manager().xfId(NULL, NULL, &cellFormatProperties, NULL, L"", 0, set_default);	

							//if (set_default)
							//	CP_XML_ATTR(L"style", style_ );
						}
					}
				}
				_CP_OPT(double) width;
                const std::wstring colStyleName = attlist_.table_style_name_.get_value_or(L"");
                if (style_instance * inst = Context.root()->odf_context().styleContainer().style_by_name(colStyleName, style_family::TableColumn, false))
                {
                    if (inst->content())
                    {
                        if (const style_table_column_properties * prop = inst->content()->get_style_table_column_properties())
                        {  
							if ((prop->attlist_.loext_column_width_sym_) && (*prop->attlist_.loext_column_width_sym_ > 0))
							{
								width = *prop->attlist_.loext_column_width_sym_;

								xmlWidth = *width;
								customWidth = true;
								Context.table_column_last_width(*width);
							}
							if (prop->attlist_.style_column_width_)
                            {
                                pt_width = prop->attlist_.style_column_width_->get_value_unit(length::pt);                        
                                cm_width = prop->attlist_.style_column_width_->get_value_unit(length::cm);        
								in_width = prop->attlist_.style_column_width_->get_value_unit(length::inch);

								if (!width)
								{
									if (hidden)
									{
										in_width = 0.0;
									}

									const double pixDpi = in_width * 96.;
									width = pixToSize(pixDpi, Context.getMaxDigitSize().first);

									// see ECMA-376 page 1768
									if (in_width > 0)
										xmlWidth = *width;

									customWidth = true;
									Context.table_column_last_width(*width);
								}
                            }
							if ((prop->attlist_.common_break_attlist_.fo_break_before_) && 
								(prop->attlist_.common_break_attlist_.fo_break_before_->get_type() == odf_types::fo_break::Page))
							{
								Context.get_table_context().state()->set_column_break_before();
							}
							else if ((prop->attlist_.common_break_attlist_.fo_break_after_) && 
								(prop->attlist_.common_break_attlist_.fo_break_after_->get_type() == odf_types::fo_break::Page))
							{
								Context.get_table_context().state()->set_column_break_after();
							}
                        }
                    }                
                }
				if (!width)//??? default set
				{
					width = 11.52;
                    xmlWidth = *width;
                    customWidth = false;
                    Context.table_column_last_width(*width);
				}
			}
			else
			{//a column without a style has the default width, otherwise it prints with none
				xmlWidth = 11.52;
				customWidth = false;
				Context.table_column_last_width(11.52);
			}

	auto write_col = [&](int first, int last, bool collapsedFlag)
	{
		CP_XML_WRITER(strm)
		{
			CP_XML_NODE(L"col")
			{
				if (outlineLevel > 0)
				{
					CP_XML_ATTR(L"outlineLevel", outlineLevel);
				}
				if (collapsedFlag)
				{
					CP_XML_ATTR(L"collapsed", 1);
				}
				if (hidden)
				{
					CP_XML_ATTR(L"hidden", L"true");
				}
				CP_XML_ATTR(L"max", last);
				CP_XML_ATTR(L"min", first);
				if (xmlWidth)
				{
					CP_XML_ATTR(L"width", *xmlWidth);
				}
				CP_XML_ATTR(L"customWidth", customWidth);
			}
		}
	};
	// "collapsed" marks only the first column after a closed group, as for rows: split a repeated
	// run so that the rest of it does not carry the flag.
	if (collapsed && cMax > cMin + 1)
	{
		write_col(cMin + 1, cMin + 1, true);
		write_col(cMin + 2, cMax, false);
	}
	else
	{
		write_col(cMin + 1, cMax, collapsed);
	}
    
	if (pt_width < 1)
	{
		pt_width = 2.26 * 28.34467120181406; // 2.26 cm default 
	}
	Context.get_table_metrics().add_cols(cMax - cMin, pt_width);
	Context.end_table_column();
}

namespace {

std::wstring SearchCellDataStyle(oox::xlsx_conversion_context & Context, std::wstring const & styleName)
{
    odf_read_context & odfContext = Context.root()->odf_context();
    
    std::wstring styleStr = styleName;
    
    for (;;)
    {
        style_instance * styleInstance = 
			odfContext.styleContainer().style_by_name(styleStr, style_family::TableCell,false);
       
		if (!styleInstance->data_style_name().empty())
            return styleInstance->data_style_name();   

        if (!styleInstance->parent_name().empty())
            styleStr = styleInstance->parent_name();
        else
            break;
    }
    return L"";
}

std::wstring SearchCellDataStyle(oox::xlsx_conversion_context & Context, style_instance * styleInstance)
{
    if (!styleInstance)
        return L"";

    odf_read_context & odfContext = Context.root()->odf_context();

    for (;;)
    {
        if (!styleInstance->data_style_name().empty())
            return styleInstance->data_style_name();   

        if (styleInstance->parent())
            styleInstance = styleInstance->parent();
        else
            break;
    }
    return L"";
}

std::wstring CalcCellDataStyle(oox::xlsx_conversion_context & Context,
                               std::wstring const & defaultColumnCellStyleName,
                               std::wstring const & defaultRowCellStyleName,
                               std::wstring const & cellStyleName
                               )
{
    odf_read_context & odfContext = Context.root()->odf_context();    
    
	style_instance * defaultCellStyle		= odfContext.styleContainer().style_default_by_type(style_family::TableCell);
    style_instance * defaultColumnCellStyle = odfContext.styleContainer().style_by_name	(defaultColumnCellStyleName, style_family::TableCell,false);
    style_instance * defaultRowCellStyle	= odfContext.styleContainer().style_by_name(defaultRowCellStyleName, style_family::TableCell,false);
    style_instance * cellStyle				= odfContext.styleContainer().style_by_name(cellStyleName, style_family::TableCell,false);

    std::wstring data_style = L"";
    if (defaultCellStyle)
        data_style = SearchCellDataStyle(Context, defaultCellStyle);

    // A cell's own style replaces the column and row default cell styles, as it does for the formatting properties:
    // without a data style in its chain, the cell has the format of the default cell style, not the one of its column
    // or row.
    if (cellStyle)
    {
        std::wstring ds1 = SearchCellDataStyle(Context, cellStyle);
        if (!ds1.empty())
            data_style = ds1;
        return data_style;
    }

    {
        std::wstring ds1 = SearchCellDataStyle(Context, defaultColumnCellStyle);
        if (!ds1.empty())
            data_style = ds1;
    }

    {
        std::wstring ds1 = SearchCellDataStyle(Context, defaultRowCellStyle);
        if (!ds1.empty())
            data_style = ds1;
    }
    return data_style;
}

// The number format of a cell data style; sets num_format_type when it converts the style.
std::wstring CellNumFormat(oox::xlsx_conversion_context & Context, const std::wstring & data_style, office_value_type::type & num_format_type)
{
	if (data_style.empty())
		return L"";

	std::wstring num_format = Context.get_num_format_context().find_complex_format(data_style, num_format_type);

	if (num_format.empty())
	{
		office_element_ptr elm = Context.root()->odf_context().numberStyles().find_by_style_name(data_style);
		number_style_base* num_style = dynamic_cast<number_style_base*>(elm.get());

		if (num_style)
		{
			Context.get_num_format_context().start_complex_format(data_style);
			num_style->oox_convert(Context.get_num_format_context());
			Context.get_num_format_context().end_complex_format();

			num_format = Context.get_num_format_context().get_last_format();
			num_format_type = Context.get_num_format_context().type();
		}
	}
	return num_format;
}

// Whether a cell keeps the number format of its data style when its value type differs from the type of that format.
// Follows LibreOffice (ScXMLImport::SetType): a float or currency cell always keeps it, and a percentage, date or time
// cell keeps it unless it is the standard format, approximated here by General. Otherwise the format is cleared and the
// cell shows in General. LibreOffice also keeps a non-standard format on a boolean cell, but a boolean cell shows
// TRUE or FALSE whatever its format.
bool KeepsStyleNumFormat(office_value_type::type cell_type, const std::wstring & num_format)
{
	switch (cell_type)
	{
	case office_value_type::Float:
	case office_value_type::Currency:
		return true;
	case office_value_type::Percentage:
	case office_value_type::Date:
	case office_value_type::Time:
		return num_format != L"General";
	default:
		return false;
	}
}

// The cached result of a formula cell that LibreOffice marks with calcext:value-type="error" (it writes an empty string
// value and the error text as the cell's paragraph): that text when it is one of the error values of XLSX, else none,
// and the cell stays an empty string as before. LibreOffice recalculates such cells on load; the converted file keeps
// the cached error instead, as the editor does not recalculate on open.
_CP_OPT(std::wstring) CachedErrorValue(const office_element_ptr_array & content)
{
	static const wchar_t * const errors[] =
		{ L"#NULL!", L"#DIV/0!", L"#VALUE!", L"#REF!", L"#NAME?", L"#NUM!", L"#N/A" };

	for (size_t i = 0; i < content.size(); ++i)
	{
		const text::p * para = dynamic_cast<const text::p *>(content[i].get());
		if (!para) continue;

		std::wstringstream strm;
		para->text_to_stream(strm, false);
		const std::wstring text = strm.str();

		for (const wchar_t * error : errors)
		{
			if (text == error) return text;
		}
		return boost::none;
	}
	return boost::none;
}

// The xf of an empty cell (no value, formula or paragraphs) with a cell style, as table_table_cell::xlsx_convert
// computes it.
size_t EmptyStyledCellXf(oox::xlsx_conversion_context & Context, const std::wstring & columnStyleName,
						 const std::wstring & rowStyleName, const std::wstring & cellStyleName, style_instance * cellStyle)
{
	std::vector<const style_instance*> instances;
	instances.push_back(Context.root()->odf_context().styleContainer().style_default_by_type(style_family::TableCell));
	instances.push_back(cellStyle);

	text_format_properties_ptr textFormatProperties = calc_text_properties_content(instances);
	paragraph_format_properties parFormatProperties = calc_paragraph_properties_content(instances);
	style_table_cell_properties_attlist cellFormatProperties = calc_table_cell_properties(instances);

	office_value_type::type num_format_type = office_value_type::Custom;
	const std::wstring num_format = CellNumFormat(Context, CalcCellDataStyle(Context, columnStyleName, rowStyleName, cellStyleName), num_format_type);

	oox::xlsx_cell_format cellFormat;
	cellFormat.set_cell_type(oox::XlsxCellType::s);
	cellFormat.set_num_format(oox::odf_string_to_build_in(office_value_type::Custom));

	bool is_visible = true;
	return Context.get_style_manager().xfId(textFormatProperties, &parFormatProperties, &cellFormatProperties,
		&cellFormat, num_format, num_format_type, false, is_visible);
}

}

namespace {
	// LibreOffice adds a cell's top and bottom padding to the optimal height of its row (20 twips = 1 pt a side by
	// default). XLSX has no cell padding, so a row the spreadsheet application fits itself would be lower than in
	// LibreOffice; up to about the default, the difference does not matter.
	const double max_default_vertical_padding_pt = 2.1;

	void cell_properties_chain(const style_instance * style, std::vector<const style_table_cell_properties*> & chain)
	{
		for (int depth = 0; style && depth < 32; style = style->parent(), depth++)
		{
			if (style_content * content = style->content())
			{
				if (const style_table_cell_properties * prop = content->get_style_table_cell_properties())
					chain.push_back(prop);
			}
		}
	}

	// the first style of the chain that sets this side, or fo:padding for all sides, decides
	double padding_side_pt(const std::vector<const style_table_cell_properties*> & chain, bool top)
	{
		for (size_t i = 0; i < chain.size(); i++)
		{
			const odf_types::common_padding_attlist & padding = chain[i]->attlist_.common_padding_attlist_;
			const _CP_OPT(odf_types::length) & side = top ? padding.fo_padding_top_ : padding.fo_padding_bottom_;
			if (side)
				return side->get_value_unit(odf_types::length::pt);
			if (padding.fo_padding_)
				return padding.fo_padding_->get_value_unit(odf_types::length::pt);
		}
		return 0.0;
	}
}

// Whether a cell of the row, empty or not, has more vertical padding than LibreOffice's default. Its style is the
// cell's own, else the row's default cell style, else its column's default cell style.
bool table_table_row::cells_padded(oox::xlsx_conversion_context & Context)
{
	styles_container & styles = Context.root()->odf_context().styleContainer();
	oox::xlsx_table_state_ptr state = Context.get_table_context().state();

	std::map<std::wstring, bool> padded;
	auto style_padded = [&](const std::wstring & name) -> bool
	{
		std::map<std::wstring, bool>::const_iterator found = padded.find(name);
		if (found != padded.end())
			return found->second;

		std::vector<const style_table_cell_properties*> chain;
		if (!name.empty())
		{
			cell_properties_chain(styles.style_by_name(name, style_family::TableCell, false), chain);
		}
		cell_properties_chain(styles.style_by_name(L"Default", style_family::TableCell, false), chain);
		cell_properties_chain(styles.style_default_by_type(style_family::TableCell), chain);

		const double vertical = padding_side_pt(chain, true) + padding_side_pt(chain, false);
		const bool result = vertical > max_default_vertical_padding_pt;
		padded[name] = result;
		return result;
	};

	const std::wstring defaultCellStyleName = attlist_.table_default_cell_style_name_.get_value_or(L"");
	unsigned int column = 0;
	for (size_t i = 0; i < content_.size(); i++)
	{
		const table_table_cell_attlist * cell = NULL;
		if (table_table_cell * c = dynamic_cast<table_table_cell*>(content_[i].get()))
			cell = &c->attlist_;
		else if (table_covered_table_cell * c = dynamic_cast<table_covered_table_cell*>(content_[i].get()))
			cell = &c->attlist_;
		if (!cell)
			continue;

		const unsigned int end = column + cell->table_number_columns_repeated_;
		if (cell->table_style_name_)
		{
			if (style_padded(*cell->table_style_name_))
				return true;
		}
		else if (!defaultCellStyleName.empty())
		{
			if (style_padded(defaultCellStyleName))
				return true;
		}
		else if (state->padded_default_column_cell_style(column, end, style_padded))
		{
			return true;
		}
		column = end;
	}
	return false;
}

// LibreOffice writes a row formatted to the end of the sheet as its cells: an empty cell with a cell style,
// repeated up to the last column (often hundreds of columns). Written one by one, those cells count as used
// (the editor's print range takes in every cell with a fill or border). If the last cell of this row is such
// a run, returns true and its format in xf; the row then carries that format (row/@s, customFormat) instead.
bool table_table_row::trailing_cells_format(oox::xlsx_conversion_context & Context, size_t & xf)
{
	if (content_.empty() || attlist_.table_default_cell_style_name_ || !Context.current_sheet().external_ref().empty())
		return false;

	table_table_cell * cell = dynamic_cast<table_table_cell*>(content_.back().get());
	if (!cell || !cell->empty(false) || !cell->attlist_.table_style_name_ || cell->attlist_.table_content_validation_name_)
		return false;

	const common_value_and_type_attlist & value = cell->attlist_.common_value_and_type_attlist_;
	if (value.office_value_type_ || value.office_value_ || value.office_date_value_ || value.office_time_value_ ||
		value.office_boolean_value_ || value.office_string_value_)
		return false;

	unsigned int start = 0, unstyled = 0;
	for (size_t i = 0; i + 1 < content_.size(); i++)
	{
		if (table_table_cell * c = dynamic_cast<table_table_cell*>(content_[i].get()))
		{
			start += c->attlist_.table_number_columns_repeated_;
			if (c->empty())
				unstyled += c->attlist_.table_number_columns_repeated_;
		}
		else if (table_covered_table_cell * c = dynamic_cast<table_covered_table_cell*>(content_[i].get()))
		{
			start += c->attlist_.table_number_columns_repeated_;
			if (c->empty())
				unstyled += c->attlist_.table_number_columns_repeated_;
		}
	}
	const unsigned int repeated = cell->attlist_.table_number_columns_repeated_;
	const unsigned int columns = Context.get_table_context().columns_count();

	// Only a table as wide as a sheet (256 columns in OpenOffice.org, 1024 or 16384 in LibreOffice) is formatted
	// to the end of the row. The run must also be at least as long as the cells before it. Those that are empty
	// and have no style are then written with the default format, one cell per column and per repetition of the
	// row, so that they don't take the row's: at most 256 of them in all, about as many cells as a run of 199 to
	// 299 styled cells gave before.
	const unsigned long long default_cells = (unsigned long long)unstyled * attlist_.table_number_rows_repeated_;
	if (columns < 256 || start + repeated < columns || repeated < start || default_cells > 256)
		return false;

	// every cell of the run must get the same format, so their columns must share one default cell style
	oox::xlsx_table_state_ptr state = Context.get_table_context().state();
	const std::wstring columnStyleName = state->default_column_cell_style(start);
	if (!state->same_default_column_cell_style(start, start + repeated))
		return false;

	const std::wstring cellStyleName = cell->attlist_.table_style_name_.get();
	style_instance * cellStyle = Context.root()->odf_context().styleContainer().style_by_name(cellStyleName, style_family::TableCell, false);
	if (!cellStyle)
		return false;

	xf = EmptyStyledCellXf(Context, columnStyleName, L"", cellStyleName, cellStyle);
	return true;
}

void table_table_cell::xlsx_convert(oox::xlsx_conversion_context & Context)
{
	if (is_row_format_)
		return; // written as the row's format, see table_table_row::trailing_cells_format

	bool bExternalTable = !Context.current_sheet().external_ref().empty();

	std::wostream & strm = Context.current_sheet().sheetData();
    
	const common_value_and_type_attlist & attr	= attlist_.common_value_and_type_attlist_;
	std::wstring formula = attlist_.table_formula_.get_value_or(L"");
	  

	if (attlist_.table_number_columns_repeated_ < 199 && last_cell_) last_cell_ = false;

	unsigned int cell_repeated_max = Context.current_table_column() + attlist_.table_number_columns_repeated_ + 1;

	std::wstring rowStyleName = Context.get_table_context().default_row_cell_style();
	std::wstring cellStyleName = attlist_.table_style_name_.get_value_or(L"");

	std::wstring			num_format;
	office_value_type::type num_format_type = office_value_type::Custom;

	std::wstring			number_val;
	_CP_OPT(bool)			bool_val;
	_CP_OPT(std::wstring)	str_val;

	oox::XlsxCellType::type	xlsx_value_type = oox::XlsxCellType::s;

	office_value_type::type	odf_value_type = office_value_type::Custom;
	if (attr.office_value_type_)
		odf_value_type = attr.office_value_type_->get_type();

	if ((odf_value_type == office_value_type::Float) ||
		(odf_value_type == office_value_type::Custom && attr.office_value_))// ??
	{
		xlsx_value_type = oox::XlsxCellType::n;
		number_val = attr.office_value_.get_value_or(L"");

		if (num_format_type == office_value_type::Time ||
			num_format_type == office_value_type::Date ||
			num_format_type == office_value_type::Currency)
		{//the data format type from the style doesn't match the cell data format
			num_format.clear();
			num_format_type = office_value_type::Custom;
		}
	}
	else if (odf_value_type == office_value_type::Percentage)
	{
		xlsx_value_type = oox::XlsxCellType::n;
		number_val = attr.office_value_.get_value_or(L"");

		if (num_format_type == office_value_type::Time ||
			num_format_type == office_value_type::Date ||
			num_format_type == office_value_type::Currency)
		{//the data format type from the style doesn't match the cell data format
			num_format.clear();
			num_format_type = office_value_type::Percentage;
		}
	}
	else if (odf_value_type == office_value_type::Currency)
	{
		xlsx_value_type = oox::XlsxCellType::n;
		number_val = attr.office_value_.get_value_or(L"");
	}
	else if ((odf_value_type == office_value_type::Date) ||
		(odf_value_type == office_value_type::Custom && attr.office_date_value_))
	{
		if (attr.office_date_value_)
		{
			int y, m, d;
			_CP_OPT(int) h, min, sec;
			if (oox::parseDateTime(attr.office_date_value_.get(), y, m, d, h, min, sec))
			{
				boost::int64_t intDate = oox::convertDate(y, m, d);
				_CP_OPT(double) dTime;
				if (h && min)
				{
					dTime = oox::convertTime(*h, *min, sec.get_value_or(0));
				}
				if (intDate > 0)
				{
					if (dTime)
					{
						number_val = XmlUtils::ToString(*dTime + intDate);
					}
					else
					{
						number_val = boost::lexical_cast<std::wstring>(intDate);
					}
					xlsx_value_type = oox::XlsxCellType::n;

					if (num_format_type == office_value_type::Currency)
					{//the data format type from the style doesn't match the cell data format
						num_format.clear();
						num_format_type = office_value_type::Date;
					}

					if (num_format.empty())
						num_format = Context.get_num_format_context().get_last_date_format();
				}
				else
				{
					str_val = attr.office_date_value_.get();
				}
			}
		}
	}
	else if ((odf_value_type == office_value_type::Time) ||
		(odf_value_type == office_value_type::Custom && attr.office_time_value_))
	{
		if (attr.office_time_value_)
		{
			const std::wstring tv = attr.office_time_value_.get();
			int h, m;
			double s;
			if (oox::parseTime(tv, h, m, s))
			{
				double dTime = oox::convertTime(h, m, s);
				if (dTime >= 0)
				{
					number_val = boost::lexical_cast<std::wstring>(dTime);
					xlsx_value_type = oox::XlsxCellType::n;

					if (num_format_type == office_value_type::Currency)
					{//the data format type from the style doesn't match the cell data format
						num_format.clear();
						num_format_type = office_value_type::Time;
					}

					if (num_format.empty())
						num_format = Context.get_num_format_context().get_last_time_format();
				}
				else
				{
					str_val = tv;
				}
			}
		}
	}
	else if ((odf_value_type == office_value_type::Boolean) ||
		(odf_value_type == office_value_type::Custom && attr.office_boolean_value_))
	{
		xlsx_value_type = oox::XlsxCellType::b;
		if (attr.office_boolean_value_)	bool_val = oox::parseBoolVal(attr.office_boolean_value_.get());

		num_format.clear();
		num_format_type = office_value_type::Boolean;
	}
	else if ((odf_value_type == office_value_type::String) ||
		(odf_value_type == office_value_type::Custom && attr.office_string_value_))
	{
		xlsx_value_type = oox::XlsxCellType::str;
		if (attr.office_string_value_)	str_val = attr.office_string_value_.get();

		num_format.clear();
		num_format_type = office_value_type::String;
	}

	bool is_data_visible = (false == content_.elements_.empty() ||
		attlist_.table_content_validation_name_ || !formula.empty() || !number_val.empty() || str_val || bool_val);

	if (cell_repeated_max >= 1024 && cellStyleName.empty() && last_cell_ && !is_data_visible)
	{//Book 24.ods
		return;
	}
	int sharedStringId = -1;
	int	 empty_cell_count = 0;
	bool skip_next_cell = false;

	bool need_cache_convert = false;
	if (number_val.empty() && !bool_val)
	{
		if (false == formula.empty())
			xlsx_value_type = oox::XlsxCellType::str;
		else
		{
			need_cache_convert = true;
		}
	}
	// the value an error cell had as a text result: it still names a database range column
	_CP_OPT(std::wstring) text_str_val;
	if (false == bExternalTable && false == formula.empty() && count_paragraph == 1 &&
		attr.calcext_value_type_ && *attr.calcext_value_type_ == L"error")
	{
		_CP_OPT(std::wstring) error_val = CachedErrorValue(content_.elements_);
		if (error_val)
		{
			xlsx_value_type = oox::XlsxCellType::e;
			text_str_val = str_val;
			str_val = error_val;
		}
	}

	for (unsigned int r = 0; r < attlist_.table_number_columns_repeated_; ++r)
	{
// calculate style for cell
//---------------------------------------------------------------------------------------------------------	
		std::wstring columnStyleName = Context.get_table_context().default_column_cell_style(); // there may be different column styles when repeated (Book 24.ods)

		odf_read_context& odfContext = Context.root()->odf_context();

		style_instance* defaultCellStyle = NULL, * defaultColumnCellStyle = NULL, * defaultRowCellStyle = NULL, * cellStyle = NULL;
		try
		{
			if (is_present_hyperlink_)
			{
				defaultCellStyle = odfContext.styleContainer().style_by_name(L"Hyperlink", style_family::TableCell, true);
			}
			if (!defaultCellStyle)
			{
				defaultCellStyle = odfContext.styleContainer().style_default_by_type(style_family::TableCell);
			}

			defaultColumnCellStyle = odfContext.styleContainer().style_by_name(columnStyleName, style_family::TableCell, false);
			defaultRowCellStyle = odfContext.styleContainer().style_by_name(rowStyleName, style_family::TableCell, false);
			cellStyle = odfContext.styleContainer().style_by_name(cellStyleName, style_family::TableCell, false);
		}
		catch (...)
		{
			_CP_LOG << L"[error]: style wrong\n";
		}

		std::wstring data_style = CalcCellDataStyle(Context, columnStyleName, rowStyleName, cellStyleName);

		// styles aren't inherited
		std::vector<const style_instance*> instances;
		instances.push_back(defaultCellStyle);

		if (defaultColumnCellStyle)
			instances.push_back(defaultColumnCellStyle);

		if (defaultRowCellStyle)
		{
			if (instances.size() > 1)
				instances[1] = defaultRowCellStyle;
			else
				instances.push_back(defaultRowCellStyle);
		}

		if (cellStyle)
		{
			if (instances.size() > 1)
				instances[1] = cellStyle;
			else
				instances.push_back(cellStyle);
		}

		text_format_properties_ptr textFormatProperties = calc_text_properties_content(instances);
		paragraph_format_properties parFormatProperties = calc_paragraph_properties_content(instances);
		style_table_cell_properties_attlist cellFormatProperties = calc_table_cell_properties(instances);
//-------------------------------------------------------------------------------------------------------------------------------

		if (false == data_style.empty())
		{
			num_format = CellNumFormat(Context, data_style, num_format_type);

			if (attr.office_value_type_)
			{
				if (attr.office_value_type_.get() != num_format_type && num_format_type != office_value_type::Custom &&
					!KeepsStyleNumFormat(attr.office_value_type_->get_type(), num_format))
				{// reset from cell
					num_format_type = attr.office_value_type_->get_type();
					num_format.clear();
				}

			}
		}
//----------------------------------------------------------------------------------------------------------------------------------
		bool is_style_visible = (!cellStyleName.empty() || defaultColumnCellStyle || !num_format.empty()) ? true : false;

		if (count_paragraph > 1)
		{
			is_style_visible = true;
			cellFormatProperties.fo_wrap_option_ = odf_types::wrap_option::Wrap;
		}
		if (bExternalTable)
		{
			is_style_visible = false;
			xlsx_value_type = oox::XlsxCellType::str;
		}
		oox::xlsx_cell_format cellFormat;
		cellFormat.set_cell_type(xlsx_value_type);
		cellFormat.set_num_format(oox::odf_string_to_build_in(odf_value_type));

		size_t	xfId_last_set = 0;
		if (is_style_visible)
		{
			xfId_last_set = Context.get_style_manager().xfId(textFormatProperties, &parFormatProperties, &cellFormatProperties,
				&cellFormat, num_format, num_format_type, false, is_style_visible);
		}

        Context.start_table_cell (	attlist_extra_.table_number_columns_spanned_	- 1 ,
									attlist_extra_.table_number_rows_spanned_		- 1	);
		if (is_style_visible)
			Context.set_current_cell_style_id(xfId_last_set);
//---------------------------------------------------------------------------------------------------------	
		if (bExternalTable)
		{
			std::wstringstream str;
			content_.text_to_stream(str);
			str_val = str.str();
		}
		else
		{
			sharedStringId = content_.xlsx_convert(Context, textFormatProperties, need_cache_convert);
		}


		if (xlsx_value_type == oox::XlsxCellType::str || xlsx_value_type == oox::XlsxCellType::inlineStr ||
			xlsx_value_type == oox::XlsxCellType::e)
		{
			int index = Context.get_table_context().in_database_range();
			// A table drops its trailing columns without a name: an error cell names its column as its text result did.
			const _CP_OPT(std::wstring) & header_val =
				(xlsx_value_type == oox::XlsxCellType::e) ? text_str_val : str_val;

			if (index >= 0)
			{
				if (sharedStringId >= 0)
				{
					std::wstringstream strm;
					content_.text_to_stream(strm);

					Context.get_table_context().set_database_range_value(index, strm.str());
				}
				else if (header_val)
				{
					Context.get_table_context().set_database_range_value(index, header_val.get());
				}
			}
		}
		if (sharedStringId >= 0)
		{
			xlsx_value_type = oox::XlsxCellType::s;//in the case of text, if there is one, we take the cached value
		}		
//---------------------------------------------------------------------------------------------------------			
		if (skip_next_cell)
		{
			Context.end_table_cell();
			break;
		}
	
	// Skip empty cells.
        if ( is_data_visible || ((cellStyle || defaultColumnCellStyle) && is_style_visible))
        {
			std::wstring ref = oox::getCellAddress(Context.current_table_column(), Context.current_table_row());
			if (attlist_.table_content_validation_name_)
			{
				Context.get_dataValidations_context().activate(*attlist_.table_content_validation_name_, /*ref*/Context.current_table_column(), Context.current_table_row());
			}   
			CP_XML_WRITER(strm)
            {
                CP_XML_NODE(bExternalTable ? L"cell" : L"c")
                {
                    CP_XML_ATTR(L"r", ref);
					
					if (false == bExternalTable)
					{
						CP_XML_ATTR(L"s", xfId_last_set);
					}

					std::wstring type = oox::cellType2Str(xlsx_value_type);
                    if (false == type.empty()) CP_XML_ATTR(L"t", type);                    

                    if (false == bExternalTable && false == formula.empty())
                    {
                        const std::wstring xlsxFormula = formulas_converter.convert(formula);
                        if (!xlsxFormula.empty())
                        {
                            CP_XML_NODE(L"f")
                            {
								if (attlist_extra_.table_number_matrix_columns_spanned_ && attlist_extra_.table_number_matrix_rows_spanned_)
								{
									std::wstring ref = oox::getCellAddress(Context.current_table_column(), Context.current_table_row());
									ref += L":";
									ref += oox::getCellAddress(Context.current_table_column() + *attlist_extra_.table_number_matrix_columns_spanned_ - 1,
										 Context.current_table_row() + *attlist_extra_.table_number_matrix_rows_spanned_ - 1);
									CP_XML_ATTR(L"ref", ref);
									CP_XML_ATTR(L"t", L"array");
									CP_XML_ATTR(L"aca", false);
								}
                                CP_XML_CONTENT(XmlUtils::EncodeXmlString(xlsxFormula));
                            }
                        }
                    }

					if (sharedStringId >= 0 && xlsx_value_type == oox::XlsxCellType::s)
                    {
                        CP_XML_NODE(L"v")	{ CP_XML_CONTENT(sharedStringId); }
                    }
					else if ((xlsx_value_type == oox::XlsxCellType::str || xlsx_value_type == oox::XlsxCellType::inlineStr)  && str_val) 
                    {    
						CP_XML_NODE(L"v")	{ CP_XML_CONTENT(XmlUtils::EncodeXmlString(str_val.get())); }
					}
					else if (xlsx_value_type == oox::XlsxCellType::e && str_val)
					{
						CP_XML_NODE(L"v")	{ CP_XML_CONTENT(XmlUtils::EncodeXmlString(str_val.get())); }
					}
                    else if (!number_val.empty())
                    {
                        CP_XML_NODE(L"v")	{ CP_XML_CONTENT(number_val);}
					}
                    else if (xlsx_value_type == oox::XlsxCellType::b && bool_val)
                    {
                        CP_XML_NODE(L"v")   { CP_XML_CONTENT((int)(bool_val.get())); }
                    }

                }
				if ( is_data_visible || (cellStyle && is_style_visible && !last_cell_))
				{
					Context.get_table_context().state()->non_empty_row();
					empty_cell_count = 0 ;					
				} 
				else
				{
					empty_cell_count++;
					//Уведомление_о_вручении.ods - 13 empty repetitions with cellStyle=NULL - necessary!!!
					if (empty_cell_count > 19 && last_cell_&& (attlist_.table_number_columns_repeated_> 299 || cellStyle == NULL)) 
					{//write a sheet only if a style is specified only for these cells
						skip_next_cell = true;
					}
				}				
			}
		}
        else
        {
			if (row_has_format_ && false == bExternalTable)
			{// the row carries the format of its trailing cells: keep this cell at the default format
				CP_XML_WRITER(strm)
				{
					CP_XML_NODE(L"c")
					{
						CP_XML_ATTR(L"r", oox::getCellAddress(Context.current_table_column(), Context.current_table_row()));
						CP_XML_ATTR(L"s", 0);
					}
				}
			}
            if (last_cell_) // Vehicle log book.ods (row = 24 and more)
				skip_next_cell = true;
        }

        Context.end_table_cell();
    }
}

void table_covered_table_cell::xlsx_convert(oox::xlsx_conversion_context & Context)
{
	bool bExternalTable = !Context.current_sheet().external_ref().empty();

    std::wostream & strm = Context.current_sheet().sheetData();
    
	const common_value_and_type_attlist & attr	= attlist_.common_value_and_type_attlist_;

 	office_value_type::type	odf_value_type	= office_value_type::Custom;
	oox::XlsxCellType::type	xlsx_value_type	= oox::XlsxCellType::s;
	std::wstring formula					= attlist_.table_formula_.get_value_or(L"");
    
	std::wstring			number_val;
    _CP_OPT(bool)			bool_val;
	_CP_OPT(std::wstring)	str_val;
   
	std::wstring			num_format;

	size_t	xfId_last_set		= 0;
	int		empty_cell_count	= 0;
	bool	skip_next_cell		= false;
	bool	is_style_visible	= true;
	bool	is_data_visible		= false;
// calculate style for cell

    std::wstring cellStyleName		= attlist_.table_style_name_.get_value_or(L"");
	std::wstring columnStyleName	= Context.get_table_context().default_column_cell_style();
	std::wstring rowStyleName		= Context.get_table_context().default_row_cell_style();

	if (attlist_.table_number_columns_repeated_ > 1)
		columnStyleName.clear(); // There may be different styles of columns Book 24.ods

	odf_read_context & odfContext = Context.root()->odf_context();   

	style_instance *defaultCellStyle=NULL, *defaultColumnCellStyle = NULL,  *defaultRowCellStyle =NULL, *cellStyle = NULL;
	try
	{
		defaultCellStyle		= odfContext.styleContainer().style_default_by_type(style_family::TableCell);

		defaultColumnCellStyle	= odfContext.styleContainer().style_by_name(columnStyleName,	style_family::TableCell, false);
		defaultRowCellStyle		= odfContext.styleContainer().style_by_name(rowStyleName,		style_family::TableCell, false);        
		cellStyle				= odfContext.styleContainer().style_by_name(cellStyleName,		style_family::TableCell, false);
	}
	catch(...)
	{
        _CP_LOG << L"[error]: style wrong\n";
	}

    std::wstring data_style = CalcCellDataStyle(Context, columnStyleName, rowStyleName, cellStyleName);

    // styles aren't inherited
    std::vector<const style_instance *> instances;
    instances.push_back(defaultCellStyle);

    if (defaultColumnCellStyle)
        instances.push_back(defaultColumnCellStyle);

    if (defaultRowCellStyle)
    {
        if (instances.size() > 1)
            instances[1] = defaultRowCellStyle;
        else
            instances.push_back(defaultRowCellStyle);
    }

    if (cellStyle)
    {
        if (instances.size() > 1)
            instances[1] = cellStyle;
        else
            instances.push_back(cellStyle);
    }

    text_format_properties_ptr textFormatProperties	= calc_text_properties_content (instances);          
	paragraph_format_properties parFormatProperties = calc_paragraph_properties_content	(instances);
    style_table_cell_properties_attlist cellFormatProperties = calc_table_cell_properties (instances);

	if (attr.office_value_type_)
		odf_value_type = attr.office_value_type_->get_type();
	
	if ((odf_value_type == office_value_type::Float) || 
		(odf_value_type == office_value_type::Custom && attr.office_value_))
    {
        xlsx_value_type = oox::XlsxCellType::n;
        number_val = attr.office_value_.get_value_or(L"");
    }
    else if (odf_value_type == office_value_type::Percentage)
    {
        xlsx_value_type = oox::XlsxCellType::n;
        number_val	= attr.office_value_.get_value_or(L"");
    }
    else if (odf_value_type == office_value_type::Currency)
    {
        xlsx_value_type = oox::XlsxCellType::n;
        number_val	= attr.office_value_.get_value_or(L"");
    }
    else if ((odf_value_type == office_value_type::Date) || 
			 (odf_value_type == office_value_type::Custom && attr.office_date_value_))
    { 
        xlsx_value_type = oox::XlsxCellType::n;              
        if (attr.office_date_value_)
        {
            int y, m, d;
			_CP_OPT(int) h, min, s;
            if (oox::parseDateTime(attr.office_date_value_.get(), y, m, d, h, min, s))
            {
				boost::int64_t intDate = oox::convertDate(y, m, d);
				_CP_OPT(double) dTime;

				if (h && min)
				{
					dTime = oox::convertTime(*h, *min,  s.get_value_or(0));
				}
				if (intDate > 0)
				{
					if (dTime)
					{
						number_val = XmlUtils::ToString(*dTime + intDate);
					}
					else
					{
						number_val = std::to_wstring(intDate);
					}
				}
				else
				{
					str_val = attr.office_date_value_.get();
				}
            }
        }
    }
    else if ((odf_value_type == office_value_type::Time) ||
			 (odf_value_type == office_value_type::Custom && attr.office_time_value_))
    {
        xlsx_value_type = oox::XlsxCellType::n;
        if (attr.office_time_value_)
        {
            const std::wstring tv = attr.office_time_value_.get();
            int h,m;
            double s;
            if (oox::parseTime(tv, h, m, s))
            {
                number_val = boost::lexical_cast<std::wstring>(oox::convertTime(h, m, s));
            }                
        }
    }
    else if ((odf_value_type == office_value_type::Boolean) ||
			 (odf_value_type == office_value_type::Custom && attr.office_boolean_value_))
    {
        xlsx_value_type = oox::XlsxCellType::b;
        if (attr.office_boolean_value_)	bool_val = oox::parseBoolVal(attr.office_boolean_value_.get());
    }
    else if ((odf_value_type == office_value_type::String) ||
			 (odf_value_type == office_value_type::Custom && attr.office_string_value_))
    {
        xlsx_value_type = oox::XlsxCellType::str;
		if (attr.office_string_value_)	str_val = attr.office_string_value_.get();
    }

    if (!data_style.empty())
    {
		num_format = Context.get_num_format_context().find_complex_format(data_style, odf_value_type);
		
		if (num_format.empty())
		{
			office_element_ptr elm = odfContext.numberStyles().find_by_style_name(data_style);
			number_style_base *num_style = dynamic_cast<number_style_base*>(elm.get());

			if (num_style)
			{
				Context.get_num_format_context().start_complex_format(data_style);
				num_style->oox_convert(Context.get_num_format_context());
				Context.get_num_format_context().end_complex_format();

				num_format = Context.get_num_format_context().get_last_format();
			}
		}
    }
	is_style_visible = (!cellStyleName.empty() || defaultColumnCellStyle) ? true : false;
    
	if (bExternalTable)
	{
		is_style_visible = false;
		xlsx_value_type = oox::XlsxCellType::inlineStr;
	}	
	
    oox::xlsx_cell_format cellFormat;
	cellFormat.set_cell_type(xlsx_value_type);
    cellFormat.set_num_format(oox::odf_string_to_build_in(odf_value_type));
	
	if ( content_.elements_.size() > 0	|| attlist_.table_content_validation_name_ || 
		!formula.empty()	||
		(	xlsx_value_type == oox::XlsxCellType::n										&& !number_val.empty()) || 
		(	xlsx_value_type == oox::XlsxCellType::b										&& bool_val) ||
		((	xlsx_value_type == oox::XlsxCellType::str || oox::XlsxCellType::inlineStr)	&& str_val))	is_data_visible = true;

	if (attlist_.table_number_columns_repeated_ < 199 && last_cell_)	last_cell_ = false;
	
	int cell_repeated_max = Context.current_table_column() + attlist_.table_number_columns_repeated_ + 1;

	if (cell_repeated_max >= 1024 && cellStyleName.empty() && last_cell_ && !is_data_visible)
	{//Book 24.ods
		return;
	}
    
	if (is_style_visible)
	{
		xfId_last_set = Context.get_style_manager().xfId(textFormatProperties, &parFormatProperties, &cellFormatProperties, &cellFormat, num_format, false, is_style_visible);
	}

	for (unsigned int r = 0; r < attlist_.table_number_columns_repeated_; ++r)
    {
        Context.start_table_covered_cell ();
		
		if (attlist_.table_content_validation_name_)
		{
			Context.get_dataValidations_context().activate(*attlist_.table_content_validation_name_, /*ref*/Context.current_table_column(), Context.current_table_row());
		}
		if (is_style_visible)
			Context.set_current_cell_style_id(xfId_last_set);
		
		const int sharedStringId = content_.xlsx_convert(Context, textFormatProperties);

		if (xlsx_value_type == oox::XlsxCellType::str && sharedStringId >= 0)
			xlsx_value_type = oox::XlsxCellType::s;//in the case of text, if there is one, we take the cached value
			
		if (skip_next_cell) break;

        // Skip empty cells.
        if ( is_data_visible || ((cellStyle || defaultColumnCellStyle) && is_style_visible))
        {
            CP_XML_WRITER(strm)
            {
                CP_XML_NODE(L"c")
                {
                    CP_XML_ATTR(L"r", oox::getCellAddress(Context.current_table_column(), Context.current_table_row()));
					
					std::wstring type = oox::cellType2Str(xlsx_value_type);
                    if (false == type.empty()) CP_XML_ATTR(L"t", type);
                   
					CP_XML_ATTR(L"s", xfId_last_set);

                    if (!formula.empty())
                    {
						const std::wstring xlsxFormula = formulas_converter.convert(formula);
                        if (!xlsxFormula.empty())
                        {
                            CP_XML_NODE(L"f")
                            {
                                CP_XML_CONTENT(xlsxFormula);
                            }
                        }
                    }

					if (sharedStringId >= 0 && xlsx_value_type == oox::XlsxCellType::s)
                    {
                        CP_XML_NODE(L"v")	{ CP_XML_CONTENT(sharedStringId); }
                    }
					else if ((xlsx_value_type == oox::XlsxCellType::str || xlsx_value_type == oox::XlsxCellType::inlineStr)  && str_val) 
                    {    
						CP_XML_NODE(L"v")	{ CP_XML_CONTENT(str_val.get()); }
					}
                    else if (xlsx_value_type == oox::XlsxCellType::n && !number_val.empty())
                    {
                        CP_XML_NODE(L"v")	{ CP_XML_CONTENT(number_val);}
					}
                    else if (xlsx_value_type == oox::XlsxCellType::b && bool_val)
                    {
                        CP_XML_NODE(L"v")   { CP_XML_CONTENT((int)(bool_val.get())); }
                    }
                }
				if ( is_data_visible || (cellStyle && is_style_visible && !last_cell_))
				{
					Context.get_table_context().state()->non_empty_row();
					empty_cell_count = 0 ;					
				} 
				else
				{
					empty_cell_count++;
					//Уведомление_о_вручении.ods - 13 empty repetitions with cellStyle=NULL - necessary!!!
					if (empty_cell_count > 19 && last_cell_&& (attlist_.table_number_columns_repeated_> 299 || cellStyle == NULL)) 
					{//write a sheet only if a style is specified only for these cells
						skip_next_cell = true;
					}
				}				
			}
		}
        else
        {
			if (row_has_format_ && false == bExternalTable)
			{// the row carries the format of its trailing cells: keep this cell at the default format
				CP_XML_WRITER(strm)
				{
					CP_XML_NODE(L"c")
					{
						CP_XML_ATTR(L"r", oox::getCellAddress(Context.current_table_column(), Context.current_table_row()));
						CP_XML_ATTR(L"s", 0);
					}
				}
			}
            if (last_cell_) // Vehicle log book.ods (row = 24 and more)
				skip_next_cell = true;
        }

        Context.end_table_covered_cell();
    }
}

void table_content_validations::xlsx_convert(oox::xlsx_conversion_context & Context) 
{
	for (size_t i = 0 ; i < content_.size(); i++)
	{
		content_[i]->xlsx_convert(Context);
    }
}
void table_content_validation::xlsx_convert(oox::xlsx_conversion_context & Context) 
{
	std::wstring name = table_name_.get_value_or(L"");
	
	Context.get_dataValidations_context().add(name, table_base_cell_address_.get_value_or(L""));
	Context.get_dataValidations_context().add_formula(name, table_condition_.get_value_or(L""));
	
	for (size_t i = 0 ; i < content_.size(); i++)
	{
		if (content_[i]->get_type() == typeTableErrorMassage)
		{
			table_error_message* error = dynamic_cast<table_error_message*>(content_[i].get());

			Context.get_text_context()->start_only_text();
			for (size_t j = 0 ; j < error->content_.size(); j++)
			{
				error->content_[j]->xlsx_convert(Context);
			}
			std::wstring content = Context.get_text_context()->end_only_text();

			Context.get_dataValidations_context().add_error_msg(name, error->table_title_.get_value_or(L""), content, 
																error->table_display_ ? error->table_display_->get() : true,
																error->table_message_type_.get_value_or(message_type::stop).get_type());
		}
		else if (content_[i]->get_type() == typeTableHelpMassage)
		{
			table_help_message* help = dynamic_cast<table_help_message*>(content_[i].get());
			
			Context.get_text_context()->start_only_text();
			for (size_t j = 0 ; j < help->content_.size(); j++)
			{
				help->content_[j]->xlsx_convert(Context);
			}
			std::wstring content = Context.get_text_context()->end_only_text();
			
			Context.get_dataValidations_context().add_help_msg(name, help->table_title_.get_value_or(L""), content, 
																help->table_display_ ? help->table_display_->get() : true);
		}
		content_[i]->xlsx_convert(Context);
    }
}
void table_error_message::xlsx_convert(oox::xlsx_conversion_context & Context) 
{
}
void table_help_message::xlsx_convert(oox::xlsx_conversion_context & Context) 
{
}
}
}
