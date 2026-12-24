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
#include <boost/algorithm/string.hpp>

#include <iostream>
#include <utility>
#include <xml/utils.h>

#include "xlsx_drawing.h"
#include "xlsx_drawings.h"
#include "xlsx_utils.h"
#include "xlsx_drawing_context.h"
#include "xlsx_table_metrics.h"

#include "../Format/draw_common.h"
#include "../../Formulas/formulasconvert.h"

#include "drawing_object_description.h"

#include "../../../OOXML/Base/Unit.h"

namespace cpdoccore {
namespace oox {

namespace
{
	// Whether the object is a line (draw:line), which LibreOffice places by its own coordinates
	bool is_line(const drawing_object_description & obj)
	{
		return obj.type_ == typeShape && obj.shape_type_ == 5;
	}
}

class xlsx_drawing_context_handle::Impl
{
public:
    Impl(mediaitems_ptr & items) : items_(items), next_drawing_id_(1), next_vml_drawing_id_(1)
    {
    }  

    mediaitems_ptr & get_mediaitems() { return items_; }

    std::pair<std::wstring, std::wstring> add_drawing_vml(std::wstring const & content, xlsx_drawings_ptr drawings)
    {
        const std::wstring id = std::to_wstring(next_vml_drawing_id_++);
        const std::wstring fileName = std::wstring(L"vmlDrawing") + id + L".vml";
        
		drawings_vml_.push_back(drawing_elm(fileName, content, drawings, typeDefault));
        const std::wstring rId = std::wstring(L"rVId") + id;
       
		return std::pair<std::wstring, std::wstring>(fileName, rId);
    }

    std::pair<std::wstring, std::wstring> add_drawing_xml(std::wstring const & content, xlsx_drawings_ptr drawings, _rels_type const & type_)
    {
        const std::wstring id = std::to_wstring(next_drawing_id_++);
        const std::wstring fileName = std::wstring(L"drawing") + id + L".xml";
        
		drawings_.push_back(drawing_elm(fileName, content, drawings, type_));
        const std::wstring rId = std::wstring(L"rDrId") + id;
       
		return std::pair<std::wstring, std::wstring>(fileName, rId);
    }

	const std::vector<drawing_elm> & content() const
	{
		return drawings_;
	}
	 const std::vector<drawing_elm> & content_vml() const
	 {
        return drawings_vml_;
	 }
private:
    mediaitems_ptr				items_;    
    
	std::vector<drawing_elm>	drawings_;
    std::vector<drawing_elm>	drawings_vml_;

    size_t						next_drawing_id_;
    size_t						next_vml_drawing_id_;
};

xlsx_drawing_context_handle::xlsx_drawing_context_handle(mediaitems_ptr & items) :
	next_rId_(1024), impl_(new xlsx_drawing_context_handle::Impl(items))
{
}

xlsx_drawing_context_handle::~xlsx_drawing_context_handle()
{
}

std::pair<std::wstring, std::wstring> xlsx_drawing_context_handle::add_drawing_xml(std::wstring const & content, xlsx_drawings_ptr drawings, _rels_type const & type_)
{
    return impl_->add_drawing_xml(content, drawings, type_);
}
std::pair<std::wstring, std::wstring> xlsx_drawing_context_handle::add_drawing_vml(std::wstring const & content, xlsx_drawings_ptr drawings)
{
    return impl_->add_drawing_vml(content, drawings);
}

const std::vector<drawing_elm> & xlsx_drawing_context_handle::content() const
{
    return impl_->content();
}
const std::vector<drawing_elm> & xlsx_drawing_context_handle::content_vml() const
{
    return impl_->content_vml();
}
class xlsx_drawing_context::Impl
{
public:    
    Impl(xlsx_drawing_context_handle_ptr & handle) : xlsx_drawings_(xlsx_drawings::create(false)), handle_(handle)
    {
		current_level_			= &objects_;
		use_image_replacement_	= false;
	} 

    xlsx_drawing_context_handle_ptr				handle_;
    drawing_object_description					object_description_;    

	std::vector<drawing_object_description>		objects_;
	std::vector<drawing_object_description*>	groups_;

	std::vector<drawing_object_description>	*	current_level_;
	bool										use_image_replacement_;
//-----------------------------------------------------------------------------------

	mediaitems_ptr & get_mediaitems() { return handle_->impl_->get_mediaitems(); }

	void serialize(std::wostream & strm, const std::wstring & ns, bool local)
    {
        xlsx_drawings_->serialize(strm, ns, local);
    }
	void serialize_vml(std::wostream & strm)
    {
        xlsx_drawings_->serialize_vml(strm);
    }
    bool empty() const
    {
        return xlsx_drawings_->empty();
    }
    bool vml_empty() const
    {
        return xlsx_drawings_->vml_empty();
    }
    size_t next_rId()
    {
        return handle_->next_rId();
    }

    xlsx_drawings_ptr get_drawings()
    {
        return xlsx_drawings_;
    }
private:
    xlsx_drawings_ptr xlsx_drawings_;
};


xlsx_drawing_context::xlsx_drawing_context(xlsx_drawing_context_handle_ptr & h, bool in_text)
 : impl_(new xlsx_drawing_context::Impl(h))
{
	in_text_ = in_text;
	hlinks_size_ = 0;
	clear();
}

void xlsx_drawing_context::clear()
{
	impl_->object_description_.bInner_				= false;
	impl_->object_description_.type_				= typeUnknown;
	impl_->object_description_.in_group_			= false;
	impl_->object_description_.lined_				= false;
	impl_->object_description_.connector_			= false;
	impl_->object_description_.shape_type_			= 0;
    impl_->object_description_.xlink_href_			= L"";
    impl_->object_description_.name_				= L"";
	impl_->object_description_.anchor_				= L"";
	impl_->object_description_.anchor_rel_			= anchor_none;
	impl_->object_description_.anchor_x_			= 0;
	impl_->object_description_.anchor_y_			= 0;
	impl_->object_description_.start_anchor_		= L"";
	impl_->object_description_.start_anchor_x_		= 0;
	impl_->object_description_.start_anchor_y_		= 0;
 	impl_->object_description_.svg_rect_			= boost::none;
 
	impl_->object_description_.additional_.clear();
	impl_->object_description_.hlinks_.clear();
	impl_->object_description_.action_.clear();
	impl_->object_description_.additional_.clear();

	impl_->use_image_replacement_					= false;
}

xlsx_drawing_context::~xlsx_drawing_context()
{
}

void xlsx_drawing_context::start_group(std::wstring const & name)
{
	start_drawing(name);
	
	impl_->object_description_.type_		= typeGroupShape;
	impl_->object_description_.svg_rect_	= _rect();
	impl_->object_description_.svg_rect_->x = impl_->object_description_.svg_rect_->y = 0x7fffffff;
	
	impl_->current_level_->push_back(impl_->object_description_);
	
	impl_->groups_.push_back(&impl_->current_level_->back());	
	
	impl_->current_level_ = &(impl_->groups_.back()->child_objects_);
	clear();	
}

void xlsx_drawing_context::end_group()
{
	if (impl_->groups_.size() < 1) return;

	if (impl_->groups_.back()->svg_rect_)
	{
		_rect & group_rect = impl_->groups_.back()->svg_rect_.get();

		group_rect.cy -= group_rect.y;
		group_rect.cx -= group_rect.x;

		for (size_t i = 0; i < impl_->groups_.back()->child_objects_.size(); i++)
		{
			if (!impl_->groups_.back()->child_objects_[i].svg_rect_) continue;

			_rect & r = impl_->groups_.back()->child_objects_[i].svg_rect_.get();
			
			r.y -= group_rect.y;
			r.x -= group_rect.x;
		}
	}
	
	if (impl_->groups_.back()->in_group_ && impl_->groups_.back()->svg_rect_)
	{
		_rect & objct_rect = impl_->groups_.back()->svg_rect_.get();
		
		impl_->groups_.pop_back();
		_rect & group_rect = impl_->groups_.back()->svg_rect_.get();	

		if (group_rect.x > objct_rect.x)	group_rect.x = objct_rect.x;
		if (group_rect.y > objct_rect.y)	group_rect.y = objct_rect.y;

		if (group_rect.cx < objct_rect.cx + objct_rect.x)	group_rect.cx = objct_rect.cx + objct_rect.x;
		if (group_rect.cy < objct_rect.cy + objct_rect.y)	group_rect.cy = objct_rect.cy + objct_rect.y;
	}
	else
		impl_->groups_.pop_back();
	
	if (impl_->groups_.size() > 0)
	{
		impl_->current_level_ = &(impl_->groups_.back()->child_objects_);
	}
	else
	{
		impl_->current_level_ = &impl_->objects_;
	}
}
bool xlsx_drawing_context::isDefault()
{
	return impl_->object_description_.type_ == typeUnknown;
}
void xlsx_drawing_context::start_drawing(std::wstring const & name)
{
    impl_->object_description_.name_ = name;

	if (false == impl_->groups_.empty())
		impl_->object_description_.in_group_ = true;
}

void xlsx_drawing_context::end_drawing()
{
	if (impl_->object_description_.in_group_ && 
				impl_->object_description_.svg_rect_)
	{
		_rect & objct_rect = impl_->object_description_.svg_rect_.get();
		_rect & group_rect = impl_->groups_.back()->svg_rect_.get();

		if (group_rect.x > objct_rect.x)	group_rect.x = objct_rect.x;
		if (group_rect.y > objct_rect.y)	group_rect.y = objct_rect.y;

		if (group_rect.cx < objct_rect.cx + objct_rect.x)	group_rect.cx = objct_rect.cx + objct_rect.x;
		if (group_rect.cy < objct_rect.cy + objct_rect.y)	group_rect.cy = objct_rect.cy + objct_rect.y;
	}
}

void xlsx_drawing_context::start_shape(int type)
{
	impl_->object_description_.type_		= typeShape;
	impl_->object_description_.shape_type_	= type; //2,3... 
}

void xlsx_drawing_context::end_shape()
{
	impl_->current_level_->push_back(impl_->object_description_);
	clear();
}
void xlsx_drawing_context::start_comment(int base_col, int base_row)
{
	impl_->object_description_.type_ = typeComment;
	impl_->object_description_.shape_type_ = 0x0019; // OBJ_Note object type for vml 

	set_property(odf_reader::_property(L"base_col", base_col));
	set_property(odf_reader::_property(L"base_row", base_row));
}
void xlsx_drawing_context::end_comment()
{
	impl_->current_level_->push_back(impl_->object_description_);
}
void xlsx_drawing_context::start_control(const std::wstring & ctrlPropId, int type)
{
	impl_->object_description_.type_ = typeControl;
	impl_->object_description_.shape_type_ = type; // object type for vml 
	
	impl_->object_description_.xlink_href_ = ctrlPropId;
}
void xlsx_drawing_context::end_control()
{
	impl_->current_level_->push_back(impl_->object_description_);
	clear();
}
void xlsx_drawing_context::set_use_image_replacement()
{
	impl_->use_image_replacement_ = true;
}
void xlsx_drawing_context::set_text_box()
{
	impl_->object_description_.type_		= typeShape;
	impl_->object_description_.shape_type_	= 2; //2,3... 
}

void xlsx_drawing_context::set_ole_object(const std::wstring & path, const std::wstring & progId)
{
	impl_->object_description_.type_		= typeOleObject;
	impl_->object_description_.xlink_href_	= path; 
	impl_->object_description_.descriptor_	= progId;
}
void xlsx_drawing_context::set_ms_object(const std::wstring & path, const std::wstring & progId)
{
	impl_->object_description_.type_		= typeMsObject;
	impl_->object_description_.xlink_href_	= path; 
	impl_->object_description_.descriptor_	= progId;
}
void xlsx_drawing_context::set_image(const std::wstring & path)
{
	int pos_replaicement = path.find(L"ObjectReplacements"); 
	if (pos_replaicement >= 0)
	{
		if (path.length() - (pos_replaicement + 18) < 2)
			return; //object without image
	}

	if (impl_->object_description_.type_ == typeUnknown)
	{
		impl_->object_description_.type_		= typeImage;	
		impl_->object_description_.xlink_href_	= path; 
	}
	else if (impl_->use_image_replacement_)
	{
		impl_->object_description_.fill_.type	= 2;
		impl_->object_description_.fill_.bitmap = oox::oox_bitmap_fill::create();
		impl_->object_description_.fill_.bitmap->xlink_href_ = path;
	}
}
bool xlsx_drawing_context::start_frame()
{
	if (impl_->object_description_.type_ != typeUnknown)
		impl_->object_description_.bInner_ = true;

	return impl_->object_description_.bInner_;
}
void xlsx_drawing_context::end_frame()
{
	if (impl_->object_description_.bInner_)
		impl_->object_description_.bInner_ = false;
	else
	{
		impl_->current_level_->push_back(impl_->object_description_);
	}	
	clear();
}

void xlsx_drawing_context::set_chart(const std::wstring & path)
{
	impl_->object_description_.type_		= typeChart;
	impl_->object_description_.xlink_href_	= path; 
}

void xlsx_drawing_context::set_rect(double width_pt, double height_pt, double x_pt, double y_pt)
{
	impl_->object_description_.svg_rect_ = _rect(width_pt, height_pt, x_pt, y_pt);
}

void xlsx_drawing_context::set_translate(double x_pt, double y_pt)
{
	if (impl_->object_description_.svg_rect_)
	{
		_rect & r = impl_->object_description_.svg_rect_.get();
		
		r.x += x_pt;
		r.y += y_pt;
	}
}

void xlsx_drawing_context::set_rotate(double angle, bool translate)
{
	set_property(odf_reader::_property(L"svg:rotate", angle));
	
	if (impl_->object_description_.svg_rect_ && translate)
	{
		_rect &r = impl_->object_description_.svg_rect_.get();
		double new_x = (r.cx / 2 * cos(-angle) - r.cy / 2 * sin(-angle) ) - r.cx / 2;
		double new_y = (r.cx / 2 * sin(-angle) + r.cy / 2 * cos(-angle) ) - r.cy / 2;
		
		r.x += new_x;
		r.y	+= new_y;
	}
}
void xlsx_drawing_context::set_scale(double cx_pt, double cy_pt)
{
	if (impl_->object_description_.svg_rect_)
	{
		_rect & r = impl_->object_description_.svg_rect_.get();
		
		r.x *= cx_pt;
		r.y *= cy_pt;

	}
}
void xlsx_drawing_context::set_rel_anchor(_INT32 owner_cx, _INT32 owner_cy)
{
	impl_->object_description_.owner_cx_ = owner_cx;
	impl_->object_description_.owner_cy_ = owner_cy;
}
void xlsx_drawing_context::set_anchor_end(std::wstring anchor, double x_pt, double y_pt, bool group)
{
	if (group)
	{
		impl_->groups_.back()->anchor_rel_ = anchor_end;
		impl_->groups_.back()->anchor_ = anchor;
		impl_->groups_.back()->anchor_x_ = x_pt;
		impl_->groups_.back()->anchor_y_ = y_pt;
	}
	else
	{
		impl_->object_description_.anchor_rel_ = anchor_end;
		impl_->object_description_.anchor_ = anchor;
		impl_->object_description_.anchor_x_ = x_pt;
		impl_->object_description_.anchor_y_ = y_pt;
	}

}

void xlsx_drawing_context::set_anchor_start_cell(std::wstring anchor, double x_pt, double y_pt)
{
	if (impl_->object_description_.anchor_rel_ != anchor_end)
		return;

	impl_->object_description_.anchor_rel_ = anchor_start_end;
	impl_->object_description_.start_anchor_ = anchor;
	impl_->object_description_.start_anchor_x_ = x_pt;
	impl_->object_description_.start_anchor_y_ = y_pt;
}

void xlsx_drawing_context::set_anchor_start(std::wstring anchor, double x_pt, double y_pt, bool group)
{
	if (group)
	{
		impl_->groups_.back()->anchor_rel_ = anchor_start;
		impl_->groups_.back()->anchor_ = anchor;
		impl_->groups_.back()->anchor_x_ = x_pt;
		impl_->groups_.back()->anchor_y_ = y_pt;
	}
	else
	{
		impl_->object_description_.anchor_rel_ = anchor_start;
		impl_->object_description_.anchor_ = anchor;
		impl_->object_description_.anchor_x_ = x_pt;
		impl_->object_description_.anchor_y_ = y_pt;
	}
}
void xlsx_drawing_context::set_property(odf_reader::_property p)
{
	impl_->object_description_.additional_.push_back(p);
}
std::vector<odf_reader::_property> & xlsx_drawing_context::get_properties()
{
	return impl_->object_description_.additional_;
}
void xlsx_drawing_context::set_fill(_oox_fill & fill)
{
	impl_->object_description_.fill_= fill;
}
std::wstring xlsx_drawing_context::add_hyperlink(std::wstring const & href)
{
	++hlinks_size_;
	std::wstring hId = L"hId" + std::to_wstring(hlinks_size_);
	
	std::wstring href_correct = XmlUtils::EncodeXmlString(href);
    XmlUtils::replace_all( href_correct, L" .", L".");//1 (130).odt

	//Correct spelling of the link is important for ms office and not important for open office ->
//TODO
	_hlink_desc desc = {hId, href_correct};
	impl_->object_description_.hlinks_.push_back(desc);

	return hId;
}

bool xlsx_drawing_context::empty() const
{
    return impl_->empty();
}
bool xlsx_drawing_context::vml_empty() const
{
    return impl_->vml_empty();
}
void xlsx_drawing_context::process_common_properties(drawing_object_description & obj, _xlsx_drawing & drawing, xlsx_table_metrics & table_metrics)
{
	if (obj.anchor_rel_ == anchor_none)
	{
		if (obj.owner_cx_ && obj.owner_cy_)
		{
			drawing.type_anchor = 3; // relative
			drawing.owner_cx_ = obj.owner_cx_;
			drawing.owner_cy_ = obj.owner_cy_;
		}
		else
			drawing.type_anchor = 2; // absolute
	}
	
	if (drawing.type_anchor == 1 || obj.type_ == typeMsObject || obj.type_ == typeOleObject || obj.type_ == typeControl)
	{
		xlsx_table_position from, to;
		
		const bool has_end_cell = obj.anchor_rel_ == anchor_end || obj.anchor_rel_ == anchor_start_end;
		process_position_properties	(obj, table_metrics, from, to, has_end_cell);

		// LibreOffice reads a shape with an end cell as anchored "to cell (resize with cell)" unless its style protects
		// the size (LibreOffice 6.0 and older wrote an end cell for every shape in a cell); a line (draw:line) stays
		// "to cell (resize with cell)" also with a protected size. XLSX calls that twoCell
		_CP_OPT(bool) protect_size;
		GetProperty(obj.additional_, L"protect-size", protect_size);
		drawing.resize_with_cell		= has_end_cell && (is_line(obj) || !protect_size.get_value_or(false));

		drawing.from_.type				= xlsx_drawing_position::from;
		drawing.from_.position.col		= from.col;
		drawing.from_.position.colOff	= static_cast<size_t>(odf_types::length(from.colOff, odf_types::length::pt).get_value_unit(odf_types::length::emu));
		drawing.from_.position.row		= from.row;
		drawing.from_.position.rowOff	= static_cast<size_t>(odf_types::length(from.rowOff, odf_types::length::pt).get_value_unit(odf_types::length::emu));

		drawing.to_.type				= xlsx_drawing_position::to;
		drawing.to_.position.col		= to.col;
		drawing.to_.position.colOff		= static_cast<size_t>(odf_types::length(to.colOff, odf_types::length::pt).get_value_unit(odf_types::length::emu));
		drawing.to_.position.row		= to.row;
		drawing.to_.position.rowOff		= static_cast<size_t>(odf_types::length(to.rowOff, odf_types::length::pt).get_value_unit(odf_types::length::emu));
	}

	if (obj.svg_rect_)
	{
		_rect & r = obj.svg_rect_.get();

		//TODO it's not clear what to do with negative values
		_INT32 val = 0;
			
		val = (_INT32) (0.5 + odf_types::length(obj.svg_rect_->x, odf_types::length::pt).get_value_unit(odf_types::length::emu));
		if (val >= 0)	drawing.x = val;
		
		val = (_INT32) (0.5 + odf_types::length(obj.svg_rect_->y, odf_types::length::pt).get_value_unit(odf_types::length::emu));
		if (val >= 0)	drawing.y = val;

		val = (_INT32) (0.5 + odf_types::length(obj.svg_rect_->cx, odf_types::length::pt).get_value_unit(odf_types::length::emu));
		if (val >= 0)	drawing.cx = val;

		val = (_INT32) (0.5 + odf_types::length(obj.svg_rect_->cy, odf_types::length::pt).get_value_unit(odf_types::length::emu));
		if (val >= 0)	drawing.cy = val;
	}
	
	drawing.additional	= obj.additional_;
	drawing.hlinks		= obj.hlinks_;
	drawing.action		= obj.action_;
}
void xlsx_drawing_context::process_position_properties(drawing_object_description & obj, xlsx_table_metrics & table_metrics,xlsx_table_position & from,xlsx_table_position & to, bool byEnd)
{
	size_t column_anchor = 0, row_anchor = 0;

	std::vector<std::wstring> distance;
	boost::algorithm::split(distance, obj.anchor_, boost::algorithm::is_any_of(L" ."), boost::algorithm::token_compress_on);

	double x = 0, y = 0, cx = 0, cy = 0;

	if (obj.svg_rect_)
	{
		x = obj.svg_rect_->x;
		y  = obj.svg_rect_->y;
		cx = obj.svg_rect_->cx;
		cy = obj.svg_rect_->cy;
	}
	to		= table_metrics.calc(x + cx, y + cy);
	from	= table_metrics.calc(x, y);

	if (!distance.empty() && !obj.anchor_.empty())
	{
		int ind_cell = distance.size() - 1;
		
		if (false == getCellAddressInv(distance[ind_cell], column_anchor, row_anchor)) return;
			
		xlsx_table_position pos_anchor = table_metrics.calc(column_anchor, row_anchor, obj.anchor_x_, obj.anchor_y_);
		table_metrics.update_pt(column_anchor, row_anchor, obj.anchor_x_, obj.anchor_y_);

		size_t column_start = 0, row_start = 0;
		if (obj.anchor_rel_ == anchor_start_end && getCellAddressInv(obj.start_anchor_, column_start, row_start))
		{
			// ODF gives the position of a shape in a cell as the offset from that cell, so the start does not
			// depend on the size (which differs from the span when rows or columns between the cells are hidden)
			to = pos_anchor;

			// An offset that is negative or larger than the holding cell moves the start to another cell: search
			// its absolute position
			double cell_x = 0, cell_y = 0, next_x = 0, next_y = 0;
			table_metrics.update_pt(column_start, row_start, cell_x, cell_y);
			table_metrics.update_pt(column_start + 1, row_start + 1, next_x, next_y);

			x = cell_x + obj.start_anchor_x_;
			y = cell_y + obj.start_anchor_y_;

			// A line is placed by its own coordinates: it ends at its start (the holding cell plus the offset) plus
			// its size, and its end cell is ignored. Documents carry lines whose end cell does not match their
			// coordinates, so LibreOffice re-anchors every line from its coordinates as well. The coordinates
			// count hidden rows at their full height (LibreOffice: bHiddenAsZero = false). Any other shape spans
			// from its start to its end cell
			const bool line = is_line(obj);
			xlsx_table_position line_from = {0, 0, 0, 0};
			// Whether the holding cell and the cell the coordinates end in both have a size, hidden cells at their
			// full size. Without one (rows of height 0, or a sheet without table:table-column elements) a
			// line's coordinates cannot be measured in cells along that axis: the search would put the end after
			// the last described cell with the rest of the distance as the offset. There the line starts in its
			// cell and ends in its end cell, as any other shape does
			bool line_col_sized = false, line_row_sized = false;
			if (line)
			{
				double start_x = obj.start_anchor_x_, start_y = obj.start_anchor_y_;
				table_metrics.update_pt_with_hidden(column_start, row_start, start_x, start_y);

				double end_x = start_x + cx, end_y = start_y + cy;
				if (end_x < 0) end_x = 0;
				if (end_y < 0) end_y = 0;

				// The part of a line before the sheet's top-left corner is cut off, and so is its size
				if (start_x < 0) { start_x = 0; cx = end_x; }
				if (start_y < 0) { start_y = 0; cy = end_y; }

				line_from = table_metrics.calc_with_hidden(start_x, start_y);
				const xlsx_table_position line_to = table_metrics.calc_with_hidden(end_x, end_y);

				double full_x = 0, full_y = 0, full_next_x = 0, full_next_y = 0;
				table_metrics.update_pt_with_hidden(column_start, row_start, full_x, full_y);
				table_metrics.update_pt_with_hidden(column_start + 1, row_start + 1, full_next_x, full_next_y);
				double end_cell_x = 0, end_cell_y = 0, end_next_x = 0, end_next_y = 0;
				table_metrics.update_pt_with_hidden(static_cast<int>(line_to.col), static_cast<int>(line_to.row),
													end_cell_x, end_cell_y);
				table_metrics.update_pt_with_hidden(static_cast<int>(line_to.col) + 1, static_cast<int>(line_to.row) + 1,
													end_next_x, end_next_y);
				line_col_sized = full_next_x - full_x > 0 && end_next_x - end_cell_x > 0;
				line_row_sized = full_next_y - full_y > 0 && end_next_y - end_cell_y > 0;

				if (line_col_sized)
				{
					to.col		= line_to.col;
					to.colOff	= line_to.colOff;
				}
				if (line_row_sized)
				{
					to.row		= line_to.row;
					to.rowOff	= line_to.rowOff;
				}
			}

			// A start before the sheet's top-left corner has no cell: start at the corner
			if (x < 0) x = 0;
			if (y < 0) y = 0;

			from = table_metrics.calc(x, y);
			if (line_col_sized)
			{
				from.col	= line_from.col;
				from.colOff	= line_from.colOff;
			}
			if (line_row_sized)
			{
				from.row	= line_from.row;
				from.rowOff	= line_from.rowOff;
			}

			// An offset inside the holding cell stays in that cell. So does any offset in a cell that has no size
			// here (a hidden row, or a column of a sheet without table:table-column elements): the absolute search
			// skips such cells and would start the shape after them. A line measured by its coordinates already
			// starts where they put it, hidden rows counted at their full height, and its end was measured the same
			// way: moving only its start back into a hidden holding row would tilt the line
			const double cell_cx = next_x - cell_x, cell_cy = next_y - cell_y;
			const bool keep_col = obj.start_anchor_x_ >= 0 && (obj.start_anchor_x_ < cell_cx || cell_cx <= 0)
				&& !line_col_sized;
			const bool keep_row = obj.start_anchor_y_ >= 0 && (obj.start_anchor_y_ < cell_cy || cell_cy <= 0)
				&& !line_row_sized;
			if (keep_col)
			{
				from.col	= column_start;
				from.colOff	= obj.start_anchor_x_;
			}
			if (keep_row)
			{
				from.row	= row_start;
				from.rowOff	= obj.start_anchor_y_;
			}

			// Never start after the end. A start kept in its cell comes straight from the document, so the
			// document's rectangle is reversed: swap start and end, as LibreOffice normalizes the rectangle.
			// A start found by the search is clamped to the end
			if (from.col > to.col || (from.col == to.col && from.colOff > to.colOff))
			{
				if (keep_col)
				{
					std::swap(from.col, to.col);
					std::swap(from.colOff, to.colOff);
				}
				else
				{
					from.col	= to.col;
					from.colOff	= to.colOff;
				}
			}
			if (from.row > to.row || (from.row == to.row && from.rowOff > to.rowOff))
			{
				if (keep_row)
				{
					std::swap(from.row, to.row);
					std::swap(from.rowOff, to.rowOff);
				}
				else
				{
					from.row	= to.row;
					from.rowOff	= to.rowOff;
				}
			}
		}
		else if (byEnd)
		{
			to = pos_anchor;
			
			x = obj.anchor_x_ - cx;
			y = obj.anchor_y_ - cy;
			
			if (x < 0) x = 0;
			if (y < 0) y = 0; // calcul dun MS.ods
			
			from = table_metrics.calc(x, y);
		}
		else
		{
			from = pos_anchor;

			// A start left of or above the sheet is moved to its edge (the search above stops at the first cell):
			// move the end by as much, so the shape keeps its size
			x = (obj.anchor_x_ > 0 ? obj.anchor_x_ : 0) + cx;
			y = (obj.anchor_y_ > 0 ? obj.anchor_y_ : 0) + cy;

			to = table_metrics.calc(x, y);
		}

		if (obj.svg_rect_)
		{
			_rect r_old = obj.svg_rect_.get();
			
			obj.svg_rect_= _rect (cx, cy, x, y);	
		}
	}
}


void xlsx_drawing_context::process_image(drawing_object_description & obj, _xlsx_drawing & drawing, xlsx_drawings_ptr xlsx_drawings_)
{
	if (!drawing.fill.bitmap)
	{
		drawing.fill.bitmap = oox_bitmap_fill::create();
		drawing.fill.type	= 2;
	}
	_CP_OPT(std::wstring)	sTextContent;
	
	GetProperty(obj.additional_, L"text-content", sTextContent);
	GetProperty(obj.additional_, L"color-mode", drawing.fill.bitmap->color_mode);
	GetProperty(obj.additional_, L"luminance", drawing.fill.bitmap->luminance);
	GetProperty(obj.additional_, L"contrast", drawing.fill.bitmap->contrast);

	if (sTextContent)//in ms office an inscription can't be put on an image - change the type to rect with an image fill
	{
		drawing.type		= typeShape;
		drawing.sub_type	= 2;//rect
	}
	std::wstring fileName = odf_packet_path_ + FILE_SEPARATOR_STR +  obj.xlink_href_;			
	
	_image_file_::GetResolution(fileName.c_str(), drawing.fill.bitmap->width, drawing.fill.bitmap->height, impl_->get_mediaitems()->applicationFonts());

	if (drawing.fill.bitmap->width && drawing.fill.bitmap->height)
	{
		drawing.fill.bitmap->bCrop = odf_reader::parse_clipping(drawing.fill.clipping, *drawing.fill.bitmap->width, *drawing.fill.bitmap->height, drawing.fill.bitmap->cropRect);
		
		if (drawing.fill.bitmap->sx_pt && drawing.fill.bitmap->sy_pt)
		{
			drawing.fill.bitmap->sx = (*drawing.fill.bitmap->sx_pt * 100. / *drawing.fill.bitmap->width) * 4 / 3;
			drawing.fill.bitmap->sy = (*drawing.fill.bitmap->sy_pt * 100. / *drawing.fill.bitmap->height) * 4 / 3;
		}
	}
	if (!drawing.fill.bitmap->bTile && drawing.fill.bitmap->sx && drawing.fill.bitmap->sy)
	{
		drawing.fill.bitmap->bStretch = true;
	}
	std::wstring ref;/// is a reference to the output external object
	bool isMediaInternal = false;

	drawing.fill.bitmap->rId = impl_->get_mediaitems()->add_or_find(obj.xlink_href_, typeImage, isMediaInternal, ref, oox::document_place);		

	if (drawing.type == typeShape)
	{
		impl_->get_drawings()->add(isMediaInternal, drawing.fill.bitmap->rId, ref, typeImage, false, false);//actually this isn't an object, but an additional rel and ref of the object
	
		isMediaInternal=true;
		std::wstring rId = impl_->get_mediaitems()->add_or_find(L"", typeShape, isMediaInternal, ref, oox::document_place);
		
		xlsx_drawings_->add(drawing, isMediaInternal, rId, ref, typeShape);//object

	}
	else
	{
		xlsx_drawings_->add(drawing, isMediaInternal, drawing.fill.bitmap->rId , ref, typeImage);//object
		
		if (drawing.inGroup)
			impl_->get_drawings()->add(isMediaInternal, drawing.fill.bitmap->rId, ref, obj.type_, false, false); // not an object
	}
}

void xlsx_drawing_context::process_chart(drawing_object_description & obj,_xlsx_drawing & drawing, xlsx_drawings_ptr xlsx_drawings_)
{
	std::wstring ref;
    bool isMediaInternal = true;
	
	drawing.objectId = impl_->get_mediaitems()->add_or_find(obj.xlink_href_, obj.type_, isMediaInternal, ref, oox::document_place);
    xlsx_drawings_->add(drawing, isMediaInternal, drawing.objectId, ref, obj.type_);
	
	if (drawing.inGroup)
		impl_->get_drawings()->add(isMediaInternal, drawing.objectId, ref, obj.type_, false, false); // not an object
}

void xlsx_drawing_context::process_object(drawing_object_description & obj, xlsx_table_metrics & table_metrics, _xlsx_drawing & drawing, xlsx_drawings_ptr xlsx_drawings_)
{
	std::wstring ref;
    bool isMediaInternal = true;
	
	if (drawing.type_anchor == 2) // absolute
	{
		//recount needed
		xlsx_table_position from, to;
		
		process_position_properties	(obj, table_metrics, from, to);

		drawing.from_.type				= xlsx_drawing_position::from;
		drawing.from_.position.col		= from.col;
		drawing.from_.position.colOff	= static_cast<size_t>(odf_types::length(from.colOff, odf_types::length::pt).get_value_unit(odf_types::length::emu));
		drawing.from_.position.row		= from.row;
		drawing.from_.position.rowOff	= static_cast<size_t>(odf_types::length(from.rowOff, odf_types::length::pt).get_value_unit(odf_types::length::emu));

		drawing.to_.type				= xlsx_drawing_position::to;
		drawing.to_.position.col		= to.col;
		drawing.to_.position.colOff		= static_cast<size_t>(odf_types::length(to.colOff, odf_types::length::pt).get_value_unit(odf_types::length::emu));
		drawing.to_.position.row		= to.row;
		drawing.to_.position.rowOff		= static_cast<size_t>(odf_types::length(to.rowOff, odf_types::length::pt).get_value_unit(odf_types::length::emu));
	}	

	if (obj.type_ == typeControl || obj.type_ == typeComment)
	{
		drawing.objectId = obj.xlink_href_;

		xlsx_drawings_->add(drawing, isMediaInternal, drawing.objectId, ref, obj.type_, false);
	}
	else
	{
		drawing.objectId		= impl_->get_mediaitems()->add_or_find(obj.xlink_href_, obj.type_, isMediaInternal, ref, oox::document_place);
		drawing.objectProgId	= obj.descriptor_;
		
		xlsx_drawings_->add(drawing, isMediaInternal, drawing.objectId, ref, obj.type_, true);
	}
	
	if (drawing.inGroup)
	{// not objects
		if (obj.type_ == typeControl || obj.type_ == typeComment)
			impl_->get_drawings()->add(isMediaInternal, drawing.objectId, ref, obj.type_, false, false); 
		else
			impl_->get_drawings()->add(isMediaInternal, drawing.objectId, ref, obj.type_, true, false); 
	}
}
void xlsx_drawing_context::process_shape(drawing_object_description & obj,_xlsx_drawing & drawing, xlsx_drawings_ptr xlsx_drawings_)
{
	std::wstring ref;
    bool isMediaInternal = true;

	std::wstring rId = impl_->get_mediaitems()->add_or_find(L"", obj.type_, isMediaInternal, ref, oox::document_place);
	xlsx_drawings_->add(drawing, isMediaInternal, rId, ref, obj.type_);
}

void xlsx_drawing_context::process_group(drawing_object_description & obj, xlsx_table_metrics & table_metrics, _xlsx_drawing & drawing, xlsx_drawings_ptr xlsx_drawings_)
{
	xlsx_drawings_ptr xlsx_drawings_child(xlsx_drawings::create(true));
	
	process_group_objects( obj.child_objects_, table_metrics, xlsx_drawings_child);	

	drawing.childs_ = xlsx_drawings_child->get();
	
	std::wstringstream strm;

	xlsx_drawings_child->serialize(strm, L"xdr", in_text_);

	drawing.content_group_ = strm.str();

//-----------------------------------------------------------------------------------------------
	std::wstring ref;
    bool isMediaInternal = true;

	std::wstring rId	= impl_->get_mediaitems()->add_or_find(L"", obj.type_, isMediaInternal, ref, oox::document_place);
	xlsx_drawings_->add(drawing, isMediaInternal, rId, ref, obj.type_);

}
void xlsx_drawing_context::process_objects(xlsx_table_metrics & table_metrics)
{
	process_group_objects(impl_->objects_, table_metrics, impl_->get_drawings());
}
void xlsx_drawing_context::process_group_objects(std::vector<drawing_object_description> objects, xlsx_table_metrics & table_metrics, xlsx_drawings_ptr xlsx_drawings_)
{
	for (size_t i = 0 ; i < objects.size(); i++)
	{
		drawing_object_description & obj = objects[i];

		_xlsx_drawing drawing	=_xlsx_drawing();

		drawing.type		= obj.type_;
		drawing.name		= obj.name_;
		drawing.fill		= obj.fill_;
		drawing.inGroup		= obj.in_group_;
		drawing.id			= impl_->next_rId();
		drawing.lined		= obj.lined_;
		drawing.connector	= obj.connector_;

		drawing.sub_type	= obj.shape_type_;
		
		if (drawing.fill.bitmap)
		{
			std::wstring ref;
			bool isMediaInternal = true;
			
			drawing.fill.bitmap->rId = impl_->get_mediaitems()->add_or_find(drawing.fill.bitmap->xlink_href_, typeImage, isMediaInternal, ref, oox::document_place);
			
			bool in_sheet = (obj.type_== typeOleObject || obj.type_== typeMsObject) ? true : false;
			impl_->get_drawings()->add(isMediaInternal, drawing.fill.bitmap->rId, ref, typeImage, in_sheet, false);//actually this isn't an object, but an additional rel and ref of the object

			//object dumps in sheet rels !!
		}
	   
		process_common_properties(obj, drawing, table_metrics);

		switch(obj.type_)
		{
			case typeChart:			process_chart	( obj, drawing, xlsx_drawings_);				break;
			case typeImage:			process_image	( obj, drawing, xlsx_drawings_);				break;
			case typeShape:			process_shape	( obj, drawing, xlsx_drawings_);				break;
			case typeGroupShape:	process_group	( obj, table_metrics, drawing, xlsx_drawings_);	break;
			case typeMsObject:	
			case typeOleObject:
			case typeControl:									
			case typeComment:		process_object	( obj, table_metrics, drawing, xlsx_drawings_);	break;
		}
	}
}

void xlsx_drawing_context::serialize(std::wostream & strm, const std::wstring& ns, bool local)
{
    impl_->serialize(strm, ns, local);
}
void xlsx_drawing_context::serialize_vml(std::wostream & strm)
{
    impl_->serialize_vml(strm);    
}

xlsx_drawings_ptr xlsx_drawing_context::get_drawings()
{
    return impl_->get_drawings();
}
void xlsx_drawing_context::start_action(std::wstring action)
{
	impl_->object_description_.action_.enabled	= true;
}

void xlsx_drawing_context::set_link(std::wstring link, _rels_type typeRels)
{//hyprelinks only
	++hlinks_size_;
	std::wstring hId = L"hId" + std::to_wstring(hlinks_size_);
	
	link = XmlUtils::EncodeXmlString(link);
	
	if (typeRels == typeHyperlink)
		XmlUtils::replace_all( link, L" .", L".");		//1 (130).odt

	impl_->object_description_.action_.hId		= hId;
	impl_->object_description_.action_.hRef		= link;
	impl_->object_description_.action_.typeRels	= typeRels;
}
void xlsx_drawing_context::end_action()
{
}
void xlsx_drawing_context::set_is_line_shape(bool val)
{
	impl_->object_description_.lined_ = val;
}
void xlsx_drawing_context::set_is_connector_shape(bool val)
{
	impl_->object_description_.connector_ = val;
}

}
}
