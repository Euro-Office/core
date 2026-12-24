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

#include "logging.h"

#include <boost/algorithm/string.hpp>

#include "../../Formulas/formulasconvert.h"

#include <cmath>
#include <iostream>
#include <locale>
#include <sstream>

#include "odf_chart_context.h"
#include "odf_text_context.h"
#include "odf_style_context.h"
#include "odf_drawing_context.h"
 
#include "odf_conversion_context.h"

#include "ods_table_state.h"//???
#include "table.h"
#include "text_elements.h"

#include "office_chart.h"

#include "styles.h"

#include "style_table_properties.h"
#include "style_text_properties.h"
#include "style_paragraph_properties.h"
#include "style_graphic_properties.h"
#include "style_chart_properties.h"

namespace cpdoccore 
{
	using namespace odf_types;

namespace odf_writer
{
	static const std::wstring default_MS_series_colors[] = 
	{
        L"#355a86", L"#883533", L"#6e963c", L"#594573", L"#327a8d", L"#3d679a", L"#9d3e3b", L"#7e9945", L"#674f84", L"#398ba2", L"#cb7934",
        //TODO - continue .... while a copy of the first
        L"#355a86", L"#883533", L"#6e963c", L"#594573", L"#327a8d", L"#3d679a", L"#9d3e3b", L"#7e9945", L"#674f84", L"#398ba2", L"#cb7934",
        L"#355a86", L"#883533", L"#6e963c", L"#594573", L"#327a8d", L"#3d679a", L"#9d3e3b", L"#7e9945", L"#674f84", L"#398ba2", L"#cb7934",
        L"#355a86", L"#883533", L"#6e963c", L"#594573", L"#327a8d", L"#3d679a", L"#9d3e3b", L"#7e9945", L"#674f84", L"#398ba2", L"#cb7934",
        L"#355a86", L"#883533", L"#6e963c", L"#594573", L"#327a8d", L"#3d679a", L"#9d3e3b", L"#7e9945", L"#674f84", L"#398ba2", L"#cb7934",
        L"#355a86", L"#883533", L"#6e963c", L"#594573", L"#327a8d", L"#3d679a", L"#9d3e3b", L"#7e9945", L"#674f84", L"#398ba2", L"#cb7934"
	};

	struct 	odf_axis_state
	{
		unsigned int		oox_id;
		int					dimension;//1 -x, 2, -y, 3 -z
		std::wstring		name;
		office_element_ptr	elm;
	};
	struct 	odf_cash_state
	{
		std::wstring ref;
		std::wstring format_code;

		bool categories;
		bool label;

		std::vector<std::wstring> data_str;
	};
	struct 	odf_chart_state
	{
		odf_chart_state() {clear();}
		void clear()
		{
			elements_.clear();
			chart_width_pt = chart_height_pt = 0;
		}
		double chart_width_pt;
		double chart_height_pt;

		std::vector<odf_element_state>	elements_;
	};

	struct odf_chart_level_state
	{
		text_format_properties* text_properties;
		graphic_format_properties*	graphic_properties;
		paragraph_format_properties* paragraph_properties;
		chart_format_properties* chart_properties;
		
		office_element_ptr elm;		
		odf_chart_level_state(office_element_ptr &elm_) : elm(elm_), graphic_properties(NULL), paragraph_properties(NULL), text_properties(NULL), chart_properties (NULL) {}
		~odf_chart_level_state()
		{
			graphic_properties = NULL;
			paragraph_properties = NULL;
			text_properties = NULL;
			chart_properties = NULL;
		}
	};
	struct odf_category_state
	{
		std::wstring ref;
		std::wstring format_code;
		int type = 1;
		bool has_formula = false;
		bool cache_present = false;
		bool is_string = false;
		std::vector<std::wstring> values;
	};
	struct odf_local_series_data
	{
		chart_series* series = nullptr;
		chart_domain* domain = nullptr;

		bool has_values_formula = false;
		bool values_cache_present = false;
		bool values_is_string = false;
		std::wstring values_ref;
		std::vector<std::wstring> values;

		bool has_label_formula = false;
		bool label_cache_present = false;
		bool has_label = false;
		std::wstring label_ref;
		std::wstring label_value;

		bool has_domain = false;
		bool has_domain_formula = false;
		bool domain_cache_present = false;
		bool domain_is_string = false;
		std::wstring domain_ref;
		std::vector<std::wstring> domain_values;
	};
	enum odf_data_target_kind
	{
		target_none = 0,
		target_series_values,
		target_series_label,
		target_series_domain,
		target_categories
	};
class odf_chart_context::Impl
{
public:
	Impl(odf_conversion_context *odf_context) : odf_context_(odf_context)
    {	
		styles_context_			= NULL;
		current_series_count_	= 0;
		current_data_points_series_count_ = 0;
		local_table_reset_ref_	= false;
		last_data_target_		= target_none;

		if (odf_context_->type == SpreadsheetDocument)
		{
			local_table_enabled_ = false;
		}
		else
		{
			local_table_enabled_ = true;
		}
		
	} 

	odf_chart_state							current_chart_state_;
	int										current_series_count_;
	int										current_data_points_series_count_;
	
	std::vector<odf_category_state>			categories_;
	std::vector<odf_axis_state>				axis_;
	std::vector<office_element_ptr>			series_;
	std::vector<odf_local_series_data>		local_series_;
	office_element_ptr						plot_area_;

	std::vector<office_element_ptr>			group_series_;
	std::vector<unsigned int>				axis_group_series_;

	_CP_OPT(int)							bar_overlap;
	_CP_OPT(int)							bar_gap_width;

	struct _range
	{
		_range(const std::wstring &r, const std::wstring &fmt_code, bool l, chart_series *s)
			: label(l),	index_cash(-1), series(s), ref(r), format_code(fmt_code)
		{}
		_range()											
			: label(false), index_cash(-1), series(NULL)
		{}
		
		chart_series	*series;
		std::wstring	ref;
		std::wstring	format_code;
		bool			label;
		int				index_cash;
	};
	std::vector<_range>					data_cell_ranges_;
	
	std::vector<odf_cash_state>			cash_;
	odf_data_target_kind				last_data_target_;
	bool								local_table_enabled_;
	bool								local_table_reset_ref_;

	std::vector<odf_chart_level_state>	current_level_;	//constantly changing list of inheritance levels
	std::vector<odf_chart_state>		chart_list_;		//all elements .. for convenience, divided into "tops"
////////
	void set_default_series_color();
	void clear_current();
	odf_style_context_ptr		styles_context_;
	odf_conversion_context		*odf_context_;

	chart_chart					*get_current_chart();
	chart_axis					*get_current_axis();
	chart_series				*get_current_series();

	odf_types::chart_class::type get_current_chart_class();

	std::wstring convert_formula(std::wstring oox_ref);

	bool has_complete_cached_data() const;
	void create_local_table();
};

static formulasconvert::oox2odf_converter formulas_converter_chart;

std::wstring odf_chart_context::Impl::convert_formula(std::wstring oox_ref)
{
	std::vector<std::wstring> refs;
	boost::algorithm::split(refs, oox_ref, boost::algorithm::is_any_of(L":"), boost::algorithm::token_compress_on);
	
	if (refs.empty()) return L"";

	if (local_table_enabled_)
	{
		if (local_table_reset_ref_) return L"";

		//remove table name
		if (!refs.empty())
		{		
			size_t pos = refs[0].rfind(L"!");//the table name may contain...
			if (std::wstring::npos != pos)
			{
				refs[0] = L"local-table!" + refs[0].substr(pos + 1, refs[0].size() - pos);
			}
			int col = -1, row = -1;
			utils::parsing_ref( refs[0], col, row);
			
			if (col < 0 && row < 0)
				return L"";

			oox_ref = refs[0];
			if (refs.size() > 1)
			{
				size_t r = refs[1].rfind(L"!");
				if (std::wstring::npos != r)
				{
					refs[1] = L"local-table!" + refs[1].substr(r + 1, refs[1].size() - r);
				}
				oox_ref += L":" + refs[1];
			}	
		}
	}
	else
	{
		//open office dont support defined names in chart formula 
		// 7501214.xlsx - partial filling of local-table
		int col = -1, row = -1;
		utils::parsing_ref( refs[0], col, row);
		
		if (col < 0 && row < 0 && (odf_context_->type != SpreadsheetDocument))
		{
			local_table_enabled_	= true;
			//find defined name ????
			local_table_reset_ref_	= true;

			return L"";
		}
	}
	std::wstring odf_ref = formulas_converter_chart.convert_ref_distances(oox_ref, L",", L" ");
	
	//XmlUtils::replace_all( odf_ref, L"$", L"");
	return odf_ref;
}

chart_chart* odf_chart_context::Impl::get_current_chart()
{
	for (long i = (long)current_level_.size() - 1; i >= 0; i--)
	{
		chart_chart * chart = dynamic_cast<chart_chart*>(current_level_[i].elm.get());
		if (chart) return chart;
	}
	return NULL;
}
odf_types::chart_class::type odf_chart_context::Impl::get_current_chart_class()
{
	for (long i = (long)current_level_.size() - 1; i >= 0; i--)
	{
		chart_chart * chart = dynamic_cast<chart_chart*>(current_level_[i].elm.get());
		if (chart)
		{
			return chart->chart_chart_attlist_.chart_class_.get_type();
		}
	}
	return odf_types::chart_class::none;
}
chart_series* odf_chart_context::Impl::get_current_series()
{
	if (!series_.empty())
		return dynamic_cast<chart_series*>(series_.back().get());
	else
		return NULL;
}
chart_axis * odf_chart_context::Impl::get_current_axis()
{
	if (!axis_.empty()) 
		return dynamic_cast<chart_axis*>(axis_.back().elm.get());
	else
		return NULL;
}
void odf_chart_context::Impl::clear_current()
{
	current_chart_state_.clear();
	categories_.clear();
	axis_.clear();
	group_series_.clear();
	data_cell_ranges_.clear();
	cash_.clear();
	series_.clear();
	local_series_.clear();
	
	plot_area_ = office_element_ptr();

	bar_gap_width	= boost::none;
	bar_overlap		= boost::none;

	current_series_count_	= 0;
	current_data_points_series_count_ = 0;
	last_data_target_		= target_none;
	local_table_reset_ref_	= false;
	
	if (odf_context_->type == SpreadsheetDocument)
	{
		local_table_enabled_ = false;
	}
	else
	{
		local_table_enabled_ = true;
	}
}
void odf_chart_context::Impl::set_default_series_color()
{
	if (current_level_.empty()) return;
	if (!current_level_.back().graphic_properties) return;

	// The table has a fixed size, a chart can have more series: start over, as LibreOffice does.
	const int colors_count = static_cast<int>(sizeof(default_MS_series_colors) / sizeof(default_MS_series_colors[0]));
	color col = color(default_MS_series_colors[current_series_count_ % colors_count]);
	
	current_level_.back().graphic_properties->common_draw_fill_attlist_.draw_fill_color_ = col;
	current_level_.back().graphic_properties->svg_stroke_color_ = col;
}
////////////////////////////////////////////////////////////////////////////

odf_chart_context::odf_chart_context(odf_conversion_context *odf_context)  
	: impl_(new  odf_chart_context::Impl(odf_context))
{
}

odf_chart_context::~odf_chart_context()
{
} 
void odf_chart_context::set_styles_context(odf_style_context_ptr style_context)
{
	impl_->styles_context_ = style_context;
	
	impl_->odf_context_->drawing_context()->set_styles_context(style_context);
}
odf_drawing_context* odf_chart_context::drawing_context()
{
	return  impl_->odf_context_->drawing_context();
}
odf_text_context* odf_chart_context::text_context()
{
	return impl_->odf_context_->text_context();
}
////////////////////////////////////////////////////////////////////////////////////////////////
void odf_chart_context::start_chart(office_element_ptr & root)
{
	office_element_ptr chart_elm;
	create_element(L"chart", L"chart", chart_elm, impl_->odf_context_);

	chart_chart *chart = dynamic_cast<chart_chart*>(chart_elm.get());
	if (chart == NULL)return;

	root->add_child_element(chart_elm);
//////////	
	impl_->styles_context_->create_style(L"", style_family::Chart, true, false, -1);		
	
	office_element_ptr & style_elm = impl_->styles_context_->last_state()->get_office_element();
	
	size_t level = impl_->current_level_.size();
	std::wstring style_name;
	
	odf_element_state state(chart_elm, style_name, style_elm, level);

	style* style_ = dynamic_cast<style*>(style_elm.get());
	if (style_)
	{
		style_name = style_->style_name_;
		chart->chart_chart_attlist_.common_attlist_.chart_style_name_ = style_name;
		
		style_->content_.add_get_style_chart_properties();		
		style_->content_.add_get_style_graphic_properties();
	}
	impl_->current_chart_state_.elements_.push_back(state);

	start_element(chart_elm, style_elm, style_name);
}
void odf_chart_context::set_chart_size(_CP_OPT(double) width_pt, _CP_OPT(double) height_pt)
{
	if (!width_pt && !height_pt) return;

	impl_->current_chart_state_.chart_height_pt = *height_pt;
	impl_->current_chart_state_.chart_width_pt = *width_pt;
	
	chart_chart *chart = impl_->get_current_chart();
	if (!chart)return;

	chart->chart_chart_attlist_.common_draw_size_attlist_.svg_width_ = length(length(*width_pt,length::pt).get_value_unit(length::cm), length::cm);
	chart->chart_chart_attlist_.common_draw_size_attlist_.svg_height_ = length(length(*height_pt,length::pt).get_value_unit(length::cm), length::cm);
}
void odf_chart_context::set_chart_type(odf_types::chart_class::type type)
{
	chart_chart *chart = impl_->get_current_chart();
	if (!chart)return;

	chart->chart_chart_attlist_.chart_class_ = type;
}

void odf_chart_context::set_chart_bar_type(int type)
{	
	if (!impl_->current_level_.back().chart_properties) return;
	switch(type)
	{
		case 0:	//	st_shapeCONE = 0,
			impl_->current_level_.back().chart_properties->solid_type_ = chart_solid_type(chart_solid_type::cone); break;
		case 1:	//	st_shapeCONETOMAX = 1,
			impl_->current_level_.back().chart_properties->solid_type_ = chart_solid_type(chart_solid_type::cone); break;
		case 2:	//	st_shapeBOX = 2,
			impl_->current_level_.back().chart_properties->solid_type_ = chart_solid_type(chart_solid_type::cuboid); break;
		case 3:	//	st_shapeCYLINDER = 3,
			impl_->current_level_.back().chart_properties->solid_type_ = chart_solid_type(chart_solid_type::cylinder); break;
		case 4:	//	st_shapePYRAMID = 4,
			impl_->current_level_.back().chart_properties->solid_type_ = chart_solid_type(chart_solid_type::pyramid); break;
		case 5:	//	st_shapePYRAMIDTOMAX = 5
			impl_->current_level_.back().chart_properties->solid_type_ = chart_solid_type(chart_solid_type::pyramid); break;
	}
	if (type == -1)
	{
		//need to pull out the property from a higher level.
		size_t sz = impl_->current_level_.size();
		if (sz > 1)
			impl_->current_level_.back().chart_properties->solid_type_ = 
					impl_->current_level_[sz-2].chart_properties->solid_type_;
	}
}

void odf_chart_context::set_chart_bar_direction(int type)
{	
	if (!impl_->current_level_.back().chart_properties) return;
	switch(type)
	{
		case 0:	//	st_bardirBAR = 0,
			impl_->current_level_.back().chart_properties->vertical_ = true; break;
		case 1:	//	st_bardirCOL = 1
			break;
	}
}
void odf_chart_context::set_chart_bar_gap_width(std::wstring val)
{
	size_t res = val.find(L"%");

	bool percent=false;
	if (std::wstring::npos != res)
	{
		val = val.substr(0,res);
		percent=true;
	}
	double dVal = boost::lexical_cast<double>(val);
	
	impl_->bar_gap_width = (int)dVal;
}
void odf_chart_context::set_chart_bar_overlap(std::wstring val)
{
	size_t res = val.find(L"%");

	bool percent = false;
	if (std::wstring::npos != res)
	{
		val = val.substr(0,res);
		percent = true;
	}
	double dVal = boost::lexical_cast<double>(val);

	impl_->bar_overlap = (int)dVal;
}

void odf_chart_context::set_chart_stock_candle_stick(bool val)
{
	if (!impl_->current_level_.back().chart_properties) return;

	impl_->current_level_.back().chart_properties->japanese_candle_stick_ = val;

}

void odf_chart_context::set_chart_radar_type(int type)
{
	switch(type)
	{
		case 0:	//	st_radarstyleSTANDARD = 0,
			break;
		case 1:	//	st_radarstyleMARKER = 1,
			set_marker_type(12);//automatic
			break;
		case 2:	//	st_radarstyleFILLED = 2
			chart_chart *chart = impl_->get_current_chart();
			if (chart)
				chart->chart_chart_attlist_.chart_class_ = chart_class(chart_class::filled_radar);
			break;
	}

}
void odf_chart_context::set_chart_bar_grouping(int type)
{
	if (!impl_->current_level_.back().chart_properties) return;

	switch(type)
	{
		case 0:	//	st_groupingPERCENTSTACKED = 0,
			impl_->current_level_.back().chart_properties->percentage_ = true; break;
		case 1:	//	st_bargroupingCLUSTERED = 1,
		case 2:	//	st_bargroupingSTANDARD = 2,
			break;
		case 3:	//	st_bargroupingSTACKED = 3
			impl_->current_level_.back().chart_properties->stacked_ = true; break;
	}
}
void odf_chart_context::set_chart_grouping(int type)
{
	if (!impl_->current_level_.back().chart_properties) return;

	switch(type)
	{
		case 0:	//	st_groupingPERCENTSTACKED = 0,
			impl_->current_level_.back().chart_properties->percentage_ = true; break;
		case 1:	//	st_groupingSTANDARD = 1,
			break;
		case 2:	//	st_groupingSTACKED = 2
			impl_->current_level_.back().chart_properties->stacked_ = true; break;
	}
}
void odf_chart_context::set_chart_3D(bool val)
{
	if (!impl_->current_level_.back().chart_properties) return;
	impl_->current_level_.back().chart_properties->three_dimensional_ = val;

	impl_->current_level_.back().chart_properties->treat_empty_cells_ = boost::none;
	//impl_->current_level_.back().chart_properties->series_source_ = chart_series_source(chart_series_source::rows);

	//impl_->current_level_.back().chart_properties->
	//chart:treat-empty-cells="leave-gap" 
	//chart:series-source="rows"
		  //impl_->current_level_.back().chart_properties->deep_ = true;
	//if (!plot_area)return;

	//plot_area->chart_plot_area_attlist_.dr3d_shade_mode=L"gouraud";
	chart_plot_area *plot_area = dynamic_cast<chart_plot_area*>(impl_->plot_area_.get());

	if (val && plot_area)
	{
		plot_area->chart_plot_area_attlist_.common_dr3d_attlist_.vpn_ = odf_types::vector3D(0, 0, 0);
		plot_area->chart_plot_area_attlist_.common_dr3d_attlist_.vup_ = odf_types::vector3D(0, 0, 0); 
		plot_area->chart_plot_area_attlist_.common_dr3d_attlist_.projection_ = L"parallel";
		plot_area->chart_plot_area_attlist_.common_dr3d_attlist_.distance_ = odf_types::length(4.2, odf_types::length::cm);
		plot_area->chart_plot_area_attlist_.common_dr3d_attlist_.focal_length_ = odf_types::length(8, odf_types::length::cm);
		plot_area->chart_plot_area_attlist_.common_dr3d_attlist_.lighting_mode_ = L"false";

		//plot_area->chart_plot_area_attlist_.common_dr3d_attlist_.projection_ = L"perspective";
		//plot_area->chart_plot_area_attlist_.common_dr3d_attlist_.distance_ = odf_types::length(4.2, odf_types::length::cm);
		//plot_area->chart_plot_area_attlist_.common_dr3d_attlist_.focal_length_ = odf_types::length(8, odf_types::length::cm);
		//plot_area->chart_plot_area_attlist_.common_dr3d_attlist_.vpn_ = odf_types::vector3D(0.416199821709347,0.173649045905254,0.892537795986984);
		//plot_area->chart_plot_area_attlist_.common_dr3d_attlist_.vup_ = odf_types::vector3D(-0.0733876362771618,0.984807599917971,-0.157379306090273); 

		plot_area->chart_plot_area_attlist_.common_dr3d_attlist_.vrp_ = odf_types::vector3D(17634.6218373783, 10271.4823817647, 24594.8639082739); 
	}
}
void odf_chart_context::set_view3D(int rotX, int rotY, int depthPercent, int perspective, int hPercent, bool angAx)
{
	odf_types::chart_class::type chart_class = impl_->get_current_chart_class();

	if (chart_class == chart_class::circle ||
		chart_class == chart_class::radar ||
		chart_class == chart_class::filled_radar ||
		chart_class == chart_class::ring)
	{
		rotX += 90;
	}
	if (rotX < 0) rotX += 360;
	if (rotY < 0) rotY += 360;

	int rotZ = 0;
  
	const double DEG2RAD = 3.1415926 / 180;
    double sx, sy, sz, cx, cy, cz, theta;

    // rotation angle about X-axis (pitch)
    theta = -rotX * DEG2RAD;
    sx = sin(theta);
    cx = cos(theta);

    // rotation angle about Y-axis (yaw)
    theta = rotY * DEG2RAD;
    sy = sin(theta);
    cy = cos(theta);

    // rotation angle about Z-axis (roll)
    theta = rotZ * DEG2RAD;
    sz = sin(theta);
    cz = cos(theta);

    // determine left axis
	double left_x = cy*cz;
    double left_y = sx*sy*cz + cx*sz;
    double left_z = -cx*sy*cz + sx*sz;

    // determine up axis
    double up_x = -cy*sz;
    double up_y = -sx*sy*sz + cx*cz;
    double up_z = cx*sy*sz + sx*cz;

    // determine forward axis
    double forward_x = sy;
    double forward_y = -sx*cy;
    double forward_z = cx*cy;

	std::wstringstream sTransform;

	sTransform << L"matrix(" << left_x << L" " << up_x << L" " << forward_x << L" " << left_y << L" " << up_y << L" " << forward_y << L" " << left_z << L" " << up_z << L" " << forward_z << L" 0cm 0cm 0cm)";

	chart_plot_area *plot_area = dynamic_cast<chart_plot_area*>(impl_->plot_area_.get());
	if (plot_area)
	{
		plot_area->chart_plot_area_attlist_.common_dr3d_attlist_.transform_ = sTransform.str();

		if (impl_->current_level_.back().chart_properties)
		{
			impl_->current_level_.back().chart_properties->right_angled_axes_ = angAx;

			if (!angAx)
			{
				plot_area->chart_plot_area_attlist_.common_dr3d_attlist_.projection_ = L"perspective";
			}
		}
	}
}
void odf_chart_context::set_chart_colored(bool val)
{
	if (!impl_->current_level_.back().chart_properties) return;
	impl_->current_level_.back().chart_properties->three_dimensional_ = val;
}
void odf_chart_context::set_marker_size(int size)
{
	if (!impl_->current_level_.back().chart_properties) return;

	impl_->current_level_.back().chart_properties->symbol_width_ = length(size,length::pt);
	impl_->current_level_.back().chart_properties->symbol_height_ = length(size,length::pt);
}
void odf_chart_context::set_marker_type(int type)
{
	if (!impl_->current_level_.back().chart_properties) return;

	impl_->current_level_.back().chart_properties->symbol_type_ = chart_symbol_type(chart_symbol_type::namedSymbol);

	switch(type)
	{
	case 0://st_markerstyleCIRCLE = 0,
		impl_->current_level_.back().chart_properties->symbol_name_ = chart_symbol_name(chart_symbol_name::circleSymbol);	break;
	case 1://st_markerstyleDASH = 1,
		impl_->current_level_.back().chart_properties->symbol_name_ = chart_symbol_name(chart_symbol_name::horizontal_barSymbol);	break;
	case 2://st_markerstyleDIAMOND = 2,
		impl_->current_level_.back().chart_properties->symbol_name_ = chart_symbol_name(chart_symbol_name::diamondSymbol);	break;
	case 3://st_markerstyleDOT = 3,
		impl_->current_level_.back().chart_properties->symbol_name_ = chart_symbol_name(chart_symbol_name::circleSymbol);	break;
	case 4://st_markerstyleNONE = 4,
		impl_->current_level_.back().chart_properties->symbol_type_ = chart_symbol_type(chart_symbol_type::noneSymbol);	break;
	case 5://st_markerstylePICTURE = 5,
		impl_->current_level_.back().chart_properties->symbol_name_ = chart_symbol_name(chart_symbol_name::asteriskSymbol);	break;
	case 6://st_markerstylePLUS = 6,
		impl_->current_level_.back().chart_properties->symbol_name_ = chart_symbol_name(chart_symbol_name::plusSymbol);	break;
	case 7://st_markerstyleSQUARE = 7,
		impl_->current_level_.back().chart_properties->symbol_name_ = chart_symbol_name(chart_symbol_name::squareSymbol);	break;
	case 8://st_markerstyleSTAR = 8,
		impl_->current_level_.back().chart_properties->symbol_name_ = chart_symbol_name(chart_symbol_name::starSymbol);	break;
	case 9://st_markerstyleTRIANGLE = 9,
		impl_->current_level_.back().chart_properties->symbol_name_ = chart_symbol_name(chart_symbol_name::arrow_upSymbol);	break;
	case 10://st_markerstyleX = 10,
		impl_->current_level_.back().chart_properties->symbol_name_ = chart_symbol_name(chart_symbol_name::xSymbol);	break;
	case 11://st_markerstyleAUTO = 11
		impl_->current_level_.back().chart_properties->symbol_name_ = chart_symbol_name(chart_symbol_name::autoSymbol);	break;
	default:
		impl_->current_level_.back().chart_properties->symbol_type_ = chart_symbol_type(chart_symbol_type::autoSymbol);
	}

}
void odf_chart_context::set_chart_scatter_type(int type)
{
	if (!impl_->current_level_.back().chart_properties) return;

	switch(type)
	{
	case 0://st_scatterstyleNONE
		break;
	case 1://st_scatterstyleLINE
		impl_->current_level_.back().chart_properties->symbol_type_ = chart_symbol_type(chart_symbol_type::noneSymbol);
		break;
	case 2://st_scatterstyleLINEMARKER
		impl_->current_level_.back().chart_properties->symbol_type_ = chart_symbol_type(chart_symbol_type::autoSymbol);
		break;
	case 3://st_scatterstyleMARKER
		impl_->current_level_.back().chart_properties->symbol_type_ = chart_symbol_type(chart_symbol_type::autoSymbol);
		break;	
	case 4://st_scatterstyleSMOOTH
		impl_->current_level_.back().chart_properties->symbol_type_ = chart_symbol_type(chart_symbol_type::noneSymbol);
		impl_->current_level_.back().chart_properties->interpolation_ = chart_interpolation(chart_interpolation::cubicSpline);
		break;	
	case 5://st_scatterstyleSMOOTHMARKER
		impl_->current_level_.back().chart_properties->interpolation_ = chart_interpolation(chart_interpolation::cubicSpline);
		impl_->current_level_.back().chart_properties->symbol_type_ = chart_symbol_type(chart_symbol_type::autoSymbol);
		break;	
	}
}
void odf_chart_context::start_group_series()
{
}
void odf_chart_context::start_series(odf_types::chart_class::type type)
{
	office_element_ptr elm;
	create_element(L"chart", L"series", elm, impl_->odf_context_);
	
	chart_series *series = dynamic_cast<chart_series*>(elm.get());
	if (series == NULL) return;
//////////	
	impl_->styles_context_->create_style(L"", style_family::Chart, true, false, -1);		
	
	office_element_ptr & style_elm = impl_->styles_context_->last_state()->get_office_element();
	
	std::wstring style_name;

	style* style_ = dynamic_cast<style*>(style_elm.get());
	if (style_)
	{
		style_name = style_->style_name_;
		series->chart_series_attlist_.common_attlist_.chart_style_name_ = style_name;
		series->chart_series_attlist_.chart_class_ = chart_class(type);

		style_->content_.add_get_style_chart_properties();
		style_->content_.add_get_style_graphic_properties();
	}
	start_element(elm, style_elm, style_name);

	impl_->series_.push_back(elm);
	impl_->group_series_.push_back(elm);

	odf_local_series_data local_ser;
	local_ser.series = series;
	impl_->local_series_.push_back(local_ser);
	impl_->current_data_points_series_count_ = 0;
	impl_->last_data_target_ = target_none;

	//can store the general chart class separately??
	if (type == chart_class::radar || (impl_->get_current_chart_class() == chart_class::stock && type == chart_class::line))
	{
		series->chart_series_attlist_.chart_class_ = impl_->get_current_chart_class();
	}

	impl_->set_default_series_color();
	impl_->current_series_count_++;
}
void odf_chart_context::end_series()
{
	if (!impl_->local_series_.empty() && impl_->local_series_.back().has_domain)
	{
		add_domain(impl_->local_series_.back().domain_ref);
	}
	end_element();
}
void odf_chart_context::set_label_delete(bool val)
{
	if (!impl_->current_level_.back().chart_properties)return;
	impl_->current_level_.back().chart_properties->display_label_ = !val;
}
void odf_chart_context::set_label_show_bubble_size(bool val)
{
}
void odf_chart_context::set_label_show_cat_name(bool val)
{
}
void odf_chart_context::set_label_show_leader_line(bool val)
{
}
void odf_chart_context::set_label_show_legend_key(bool val)
{
}
void odf_chart_context::set_label_formula(const std::wstring & oox_ref) //not supported in odf
{
	std::wstring odf_ref = impl_->convert_formula(oox_ref);
	
	if (!odf_ref.empty())
	{
	}
}

void odf_chart_context::set_label_show_percent(bool val)
{
	if (!impl_->current_level_.back().chart_properties)return;
	//impl_->current_level_.back().chart_properties->percentage_ = val;
}
void odf_chart_context::set_label_show_ser_name(bool val)
{
}
void odf_chart_context::set_label_show_values(bool val)
{
	if (!impl_->current_level_.back().chart_properties || !val)return;
	impl_->current_level_.back().chart_properties->data_label_number_=chart_data_label_number(chart_data_label_number::value);
}
void odf_chart_context::add_axis_group_series(unsigned int id)
{
	impl_->axis_group_series_.push_back(id);
}
void odf_chart_context::end_group_series()
{
	if (impl_->axis_.empty() && false == impl_->categories_.empty())
	{//without axes, MS Office doesn't understand!!! - and the axes for MS must necessarily come before the series
		start_axis();
			set_axis_dimension(1);
		end_element();
		start_axis();
			set_axis_dimension(2);
		end_element();
	}

	std::wstring axis_name;

	long countX = 0;
	long countY = 0;
	long countZ = 0;
	
	for (size_t j = 0; j < impl_->axis_.size(); j++)
	{
			 if (impl_->axis_[j].dimension == 1)	countX++;
		else if (impl_->axis_[j].dimension == 2)	countY++;
		else if (impl_->axis_[j].dimension == 3)	countZ++;
	}
	
	if (countX < 1 && countY > 1)
	{
		impl_->axis_[0].dimension = 1;
		chart_axis *axis = dynamic_cast<chart_axis*>(impl_->axis_[0].elm.get());
		axis->chart_axis_attlist_.chart_dimension_ = L"x";
		countY--;
	}

	long nameIdxX = 0, nameIdxY = 0, nameIdxZ = 0;
	for (size_t j = 0; j < impl_->axis_.size(); j++)
	{
		chart_axis *axis = dynamic_cast<chart_axis*>(impl_->axis_[j].elm.get());
		if (!axis) continue;

		if (impl_->axis_[j].dimension == 1)
		{
			++nameIdxX;
			if (impl_->axis_[j].name.empty())
				impl_->axis_[j].name = (nameIdxX == 1) ? L"primary-x" : (nameIdxX == 2 ? L"secondary-x" : L"axis-x-" + std::to_wstring(nameIdxX));
		}
		else if (impl_->axis_[j].dimension == 2)
		{
			++nameIdxY;
			if (impl_->axis_[j].name.empty())
				impl_->axis_[j].name = (nameIdxY == 1) ? L"primary-y" : (nameIdxY == 2 ? L"secondary-y" : L"axis-y-" + std::to_wstring(nameIdxY));
		}
		else if (impl_->axis_[j].dimension == 3)
		{
			++nameIdxZ;
			if (impl_->axis_[j].name.empty())
				impl_->axis_[j].name = (nameIdxZ == 1) ? L"primary-z" : (nameIdxZ == 2 ? L"secondary-z" : L"axis-z-" + std::to_wstring(nameIdxZ));
		}
		if (!impl_->axis_[j].name.empty())
			axis->chart_axis_attlist_.chart_name_ = impl_->axis_[j].name;
	}
	//if (countZ > 0 && impl_->axis_group_series_.size() == 3 && (countY > 1 || countX > 1))
	//{
	//	impl_->axis_.back().dimension == 3;
	//	chart_axis *axis = dynamic_cast<chart_axis*>(impl_->axis_.back().elm.get());
	//	axis->chart_axis_attlist_.chart_dimension_ = L"z";
	//	countY--;
	//}

	for (size_t i = 0; i < impl_->axis_group_series_.size(); i++)
	{
		for (size_t j = 0; j < impl_->axis_.size(); j++)
		{
			if (impl_->axis_[j].oox_id == impl_->axis_group_series_[i] && impl_->axis_[j].dimension ==2)
			{
				axis_name = impl_->axis_[j].name;//Y axis binding
				break;
			}
		}
		if (axis_name.length() > 0)break;
	}


	for (size_t i = 0; i < impl_->group_series_.size() && axis_name.length() > 0; i++)
	{
		chart_series *series= dynamic_cast<chart_series*>(impl_->group_series_[i].get());
		if (series)
		{
			series->chart_series_attlist_.chart_attached_axis_ = axis_name;
		}		
	}
	impl_->group_series_.clear();
	impl_->axis_group_series_.clear();
}

void odf_chart_context::add_domain(const std::wstring & odf_ref)
{
	size_t level = impl_->current_level_.size();
	if (level == 0) return;

	office_element_ptr elm;
	create_element(L"chart", L"domain", elm, impl_->odf_context_);
		
	chart_domain *domain = dynamic_cast<chart_domain*>(elm.get());
	if (domain == NULL)return;

	if (!odf_ref.empty())
		domain->table_cell_range_address_ = odf_ref;
	
	if (impl_->current_level_.back().elm) impl_->current_level_.back().elm->add_child_element(elm);
	if (!impl_->local_series_.empty()) impl_->local_series_.back().domain = domain;

	odf_element_state state(elm, L"", office_element_ptr(), level);
	impl_->current_chart_state_.elements_.push_back(state);
}

void odf_chart_context::add_categories(const std::wstring & odf_ref, const std::wstring & format_code, office_element_ptr & axis_elm)
{
	size_t level = impl_->current_level_.size();

	bool bDataScale = false;

	if (std::wstring::npos != format_code.find(L"mm") &&
		std::wstring::npos != format_code.find(L"yy") &&
		std::wstring::npos != format_code.find(L"d"))
			bDataScale = true;
	
	if (bDataScale && axis_elm)
	{
		office_element_ptr date_elm;
		create_element(L"chartooo", L"date-scale", date_elm, impl_->odf_context_);
	
		axis_elm->add_child_element(date_elm);
		
		odf_element_state state(date_elm, L"", office_element_ptr(), level);
		impl_->current_chart_state_.elements_.push_back(state);

		chart_axis *axis = dynamic_cast<chart_axis*>(axis_elm.get());
		axis->chart_axis_attlist_.axis_type_ = L"auto";
	}
//--------------------------------------------------------------------------------------
	office_element_ptr elm;
	create_element(L"chart", L"categories", elm, impl_->odf_context_);
		
	chart_categories *categories = dynamic_cast<chart_categories*>(elm.get());
	if (categories== NULL)return;

	categories->table_cell_range_address_ = odf_ref;
		
	if (axis_elm) axis_elm->add_child_element(elm);

	odf_element_state state(elm, L"", office_element_ptr(), level);
	impl_->current_chart_state_.elements_.push_back(state);
}
void odf_chart_context::start_data_table()
{
	office_element_ptr elm;
	create_element(L"loext", L"data-table", elm, impl_->odf_context_);
	
	chart_data_table *data_table = dynamic_cast<chart_data_table*>(elm.get());
	if (data_table == NULL)return;
//////////	
	impl_->styles_context_->create_style(L"", style_family::Chart, true, false, -1);

	office_element_ptr & style_elm = impl_->styles_context_->last_state()->get_office_element();

	std::wstring style_name;

	style* style_ = dynamic_cast<style*>(style_elm.get());
	if (style_)
	{
		style_name = style_->style_name_;
		data_table->common_attlist_.chart_style_name_ = style_name;

		style_->content_.add_get_style_chart_properties();
		style_->content_.add_get_style_graphic_properties();
		style_->content_.add_get_style_text_properties();
	}
	start_element(elm, style_elm, style_name);
}
void odf_chart_context::set_showHorzBorder(bool val)
{
	if (!impl_->current_level_.back().chart_properties)return;

	impl_->current_level_.back().chart_properties->show_horizontal_border_ = val;
}
void odf_chart_context::set_m_showVertBorder(bool val)
{
	if (!impl_->current_level_.back().chart_properties)return;

	impl_->current_level_.back().chart_properties->show_vertical_border_ = val;
}
void odf_chart_context::set_showOutline(bool val)
{
	if (!impl_->current_level_.back().chart_properties)return;

	impl_->current_level_.back().chart_properties->show_outline_ = val;
}
void odf_chart_context::set_showKeys(bool val)
{
	if (!impl_->current_level_.back().chart_properties)return;

	impl_->current_level_.back().chart_properties->show_keys_ = val;
}
void odf_chart_context::start_axis()
{
	office_element_ptr elm;
	create_element(L"chart", L"axis", elm, impl_->odf_context_);
	
	chart_axis *axis = dynamic_cast<chart_axis*>(elm.get());
	if (axis == NULL)return;
//////////	
	impl_->styles_context_->create_style(L"", style_family::Chart, true, false, -1);		
	
	office_element_ptr & style_elm = impl_->styles_context_->last_state()->get_office_element();
	
	std::wstring style_name;

	style* style_ = dynamic_cast<style*>(style_elm.get());
	if (style_)
	{
		style_name = style_->style_name_;
		axis->chart_axis_attlist_.common_attlist_.chart_style_name_ = style_name;
		
		style_->content_.add_get_style_chart_properties();
		style_->content_.add_get_style_graphic_properties();
	}
	start_element(elm, style_elm, style_name);

	odf_axis_state axis_state = {0, 0, L"", elm};
	impl_->axis_.push_back(axis_state);
/////////////////////defaults
	impl_->current_level_.back().chart_properties->reverse_direction_ = false;
	
	if (impl_->bar_overlap)
	{
		impl_->current_level_.back().chart_properties->overlap_ = impl_->bar_overlap.get();
	}
	if (impl_->bar_gap_width)
	{
		impl_->current_level_.back().chart_properties->gap_width_ = impl_->bar_gap_width.get();
	}
}
void odf_chart_context::start_grid(int type)
{
	office_element_ptr chart_elm;
	create_element(L"chart", L"grid", chart_elm, impl_->odf_context_);
	
	chart_grid *grid = dynamic_cast<chart_grid*>(chart_elm.get());
	if (grid == NULL)return;
//////////	
	if (type == 1) grid->chart_grid_attlist_.chart_class_ = L"major";
	if (type == 2) grid->chart_grid_attlist_.chart_class_ = L"minor";

	impl_->styles_context_->create_style(L"", style_family::Chart, true, false, -1);		
	
	office_element_ptr & style_elm = impl_->styles_context_->last_state()->get_office_element();
	
	std::wstring style_name;

	style* style_ = dynamic_cast<style*>(style_elm.get());
	if (style_)
	{
		style_name = style_->style_name_;
		grid->chart_grid_attlist_.common_attlist_.chart_style_name_ = style_name;

		style_->content_.add_get_style_chart_properties();
		style_->content_.add_get_style_graphic_properties();
	}
	start_element(chart_elm, style_elm, style_name);
}

void odf_chart_context::start_title()
{
	office_element_ptr chart_elm;
	create_element(L"chart", L"title", chart_elm, impl_->odf_context_);
	
	chart_title *title = dynamic_cast<chart_title*>(chart_elm.get());
	if (title == NULL)return;
//////////	
	impl_->styles_context_->create_style(L"", style_family::Chart, true, false, -1);		
	
	office_element_ptr & style_elm = impl_->styles_context_->last_state()->get_office_element();
	
	std::wstring style_name;

	style* style_ = dynamic_cast<style*>(style_elm.get());
	if (style_)
	{
		style_name = style_->style_name_;
		title->chart_title_attlist_.common_attlist_.chart_style_name_ = style_name;
		
		style_->content_.add_get_style_chart_properties();
		style_->content_.add_get_style_graphic_properties();
		style_->content_.add_get_style_text_properties();
	}
	start_element(chart_elm, style_elm, style_name);
}
void odf_chart_context::start_plot_area()
{
	create_element(L"chart", L"plot-area", impl_->plot_area_, impl_->odf_context_);
	
	chart_plot_area *plot_area = dynamic_cast<chart_plot_area*>(impl_->plot_area_.get());
	if (plot_area == NULL) return;

	plot_area->chart_plot_area_attlist_.chart_data_source_has_labels_ = L"both";
//////////	
	impl_->styles_context_->create_style(L"", style_family::Chart, true, false, -1);		
	
	office_element_ptr & style_elm = impl_->styles_context_->last_state()->get_office_element();
	
	std::wstring style_name;

	style* style_ = dynamic_cast<style*>(style_elm.get());
	if (style_)
	{
		style_name = style_->style_name_;
		plot_area->chart_plot_area_attlist_.common_attlist_.chart_style_name_ = style_name;
		
		style_->content_.add_get_style_chart_properties();
		style_->content_.add_get_style_graphic_properties();
	}
	start_element(impl_->plot_area_, style_elm, style_name);
	
	// ODF 1.2 §20.61 valid values: leave-gap, use-zero, ignore (OOXML default: gap -> leave-gap).
	impl_->current_level_.back().chart_properties->treat_empty_cells_ = L"leave-gap";
}
void odf_chart_context::set_treat_empty_cells(int type)
{
	if (impl_->current_level_.empty() || !impl_->current_level_.back().chart_properties) return;

	switch (type)
	{
	case 0: // st_dispblanksasSPAN
		impl_->current_level_.back().chart_properties->treat_empty_cells_ = L"ignore";
		break;
	case 1: // st_dispblanksasGAP
		impl_->current_level_.back().chart_properties->treat_empty_cells_ = L"leave-gap";
		break;
	case 2: // st_dispblanksasZERO
		impl_->current_level_.back().chart_properties->treat_empty_cells_ = L"use-zero";
		break;
	}
}
void odf_chart_context::end_plot_area()
{
	chart_plot_area *plot_area = dynamic_cast<chart_plot_area*>(impl_->plot_area_.get());
	if (plot_area)
	{
		std::wstring cell_range;
		for (size_t i = 0; i < impl_->data_cell_ranges_.size(); i++)
		{
			cell_range = cell_range + impl_->data_cell_ranges_[i].ref + L" ";
		}
		//plot_area->chart_plot_area_attlist_.table_cell_range_address_ = cell_range; - this is definitely unnecessary for local diagrams!!!
	}
	end_element();
}
void odf_chart_context::start_text()
{
	impl_->odf_context_->start_text_context();
	impl_->odf_context_->text_context()->set_styles_context(impl_->styles_context_);

	style *style_ = dynamic_cast<style*>(impl_->current_chart_state_.elements_.back().style_elm.get());
	if (style_)
	{
		impl_->current_level_.back().paragraph_properties	= style_->content_.add_get_style_paragraph_properties();
		impl_->current_level_.back().text_properties		= style_->content_.add_get_style_text_properties();
	}
	
	impl_->odf_context_->text_context()->set_single_object(true, impl_->current_level_.back().paragraph_properties, impl_->current_level_.back().text_properties);
}
void odf_chart_context::end_text(bool only_properties)
{
	odf_text_context *text_context_ = text_context();
	
	if (text_context_ == NULL || impl_->current_level_.empty())return;

	for (size_t i = 0; false == only_properties && i < text_context_->text_elements_list_.size(); i++)
	{
		if (text_context_->text_elements_list_[i].level == 0)
		{
			impl_->current_level_.back().elm->add_child_element(text_context_->text_elements_list_[i].elm);
		}
		size_t level_root = impl_->current_level_.size() + 1;
		
		odf_element_state state(text_context_->text_elements_list_[i].elm, 
							 	text_context_->text_elements_list_[i].style_name, 
								text_context_->text_elements_list_[i].style_elm, 
								text_context_->text_elements_list_[i].level + level_root);

		impl_->current_chart_state_.elements_.push_back(state);
	}

	impl_->odf_context_->end_text_context();
}

void odf_chart_context::add_text(const std::wstring & val)
{
	office_element_ptr paragr_elm;
	create_element(L"text", L"p", paragr_elm, impl_->odf_context_);

	text_p* p = dynamic_cast<text_p*>(paragr_elm.get());
	if (p)
		p->add_text(val);

	impl_->current_level_.back().elm->add_child_element(paragr_elm);
	
	odf_element_state state(paragr_elm, L"", office_element_ptr(), impl_->current_level_.size() + 1);
	impl_->current_chart_state_.elements_.push_back(state);
}
void odf_chart_context::set_textarea_vertical_align(int align)
{
	if (!impl_->current_level_.back().chart_properties)return;
	//switch(align)
	//{
	//case 0://SimpleTypes::textanchoringtypeB: 
	//		impl_->current_graphic_properties->draw_textarea_vertical_align_ = odf_types::vertical_align(odf_types::vertical_align::Bottom);	break;
	//case 1://SimpleTypes::textanchoringtypeCtr: 
	//		impl_->current_graphic_properties->draw_textarea_vertical_align_ = odf_types::vertical_align(odf_types::vertical_align::Middle);	break;
	//case 2://SimpleTypes::textanchoringtypeDist: 
	//		impl_->current_graphic_properties->draw_textarea_vertical_align_ = odf_types::vertical_align(odf_types::vertical_align::Baseline);break;
	//case 3://SimpleTypes::textanchoringtypeJust: 
	//		impl_->current_graphic_properties->draw_textarea_vertical_align_ = odf_types::vertical_align(odf_types::vertical_align::Justify);	break;
	//case 4://SimpleTypes::textanchoringtypeT: 
	//		impl_->current_graphic_properties->draw_textarea_vertical_align_ = odf_types::vertical_align(odf_types::vertical_align::Top);		break;
	//}
}
void odf_chart_context::set_textarea_rotation(double val)
{
	if (!impl_->current_level_.back().chart_properties)return;
	if (val < 0.001 && val > -0.001) return;
	if (val < -360 || val > 360) return;

	if (val < 0) val += 360;
	val = 360 - val;

	impl_->current_level_.back().chart_properties->common_rotation_angle_attlist_.style_rotation_angle_ = (unsigned int)val;
}

void odf_chart_context::set_textarea_padding(_CP_OPT(double) & left, _CP_OPT(double) & top, _CP_OPT(double) & right, _CP_OPT(double) & bottom)//in pt
{
	if (!impl_->current_level_.back().chart_properties)return;

	//if (left)	impl_->current_graphic_properties->common_padding_attlist_.fo_padding_left_		= length(*left,	length::pt);
	//if (top)	impl_->current_graphic_properties->common_padding_attlist_.fo_padding_top_		= length(*top,	length::pt);
	//if (right)	impl_->current_graphic_properties->common_padding_attlist_.fo_padding_right_	= length(*right,length::pt);
	//if (bottom)	impl_->current_graphic_properties->common_padding_attlist_.fo_padding_bottom_	= length(*bottom,length::pt);
}

void odf_chart_context::start_floor()
{
	office_element_ptr elm;
	create_element(L"chart", L"floor", elm, impl_->odf_context_);

	chart_floor *floor = dynamic_cast<chart_floor*>(elm.get());
	//////////	
	impl_->styles_context_->create_style(L"", style_family::Chart, true, false, -1);

	office_element_ptr & style_elm = impl_->styles_context_->last_state()->get_office_element();

	std::wstring style_name;
	style* style_ = dynamic_cast<style*>(style_elm.get());
	if (style_ && floor)
	{
		style_name = style_->style_name_;
		floor->common_attlist_.chart_style_name_ = style_name;

		style_->content_.add_get_style_chart_properties();
		style_->content_.add_get_style_graphic_properties();
	}
	start_element(elm, style_elm, style_name);
}
void odf_chart_context::start_wall()
{
	office_element_ptr elm;
	create_element(L"chart", L"wall", elm, impl_->odf_context_);
	
	chart_wall *wall = dynamic_cast<chart_wall*>(elm.get());
//////////	
	impl_->styles_context_->create_style(L"",style_family::Chart, true, false, -1);		
	
	office_element_ptr & style_elm = impl_->styles_context_->last_state()->get_office_element();
	
	std::wstring style_name;
	style* style_ = dynamic_cast<style*>(style_elm.get());
	if (style_ && wall)
	{
		style_name = style_->style_name_;
		wall->chart_wall_attlist_.common_attlist_.chart_style_name_ = style_name;
		
		style_->content_.add_get_style_chart_properties();
		style_->content_.add_get_style_graphic_properties();
	}
	start_element(elm, style_elm, style_name);

	if (impl_->current_level_.back().graphic_properties)
		impl_->current_level_.back().graphic_properties->common_draw_fill_attlist_.draw_fill_color_ = color(L"#ffffff");
}
void odf_chart_context::start_legend()
{
	office_element_ptr elm;
	create_element(L"chart", L"legend", elm, impl_->odf_context_);
	
	chart_legend *legend = dynamic_cast<chart_legend*>(elm.get());
//////////	
	impl_->styles_context_->create_style(L"",style_family::Chart, true, false, -1);		
	
	office_element_ptr & style_elm = impl_->styles_context_->last_state()->get_office_element();
	
	std::wstring style_name;
	style* style_ = dynamic_cast<style*>(style_elm.get());
	if (style_ && legend)
	{
		style_name = style_->style_name_;
		legend->chart_legend_attlist_.common_attlist_.chart_style_name_ = style_name;
		
		style_->content_.add_get_style_chart_properties();
		style_->content_.add_get_style_graphic_properties();
		style_->content_.add_get_style_text_properties();
	}
	start_element(elm, style_elm, style_name);
}
void odf_chart_context::start_stock_range_line()
{
	office_element_ptr elm;
	create_element(L"chart", L"stock-range-line", elm, impl_->odf_context_);
	
	chart_stock_range_line *line = dynamic_cast<chart_stock_range_line*>(elm.get());
//////////	
	impl_->styles_context_->create_style(L"",style_family::Chart, true, false, -1);		
	
	office_element_ptr & style_elm = impl_->styles_context_->last_state()->get_office_element();
	
	std::wstring style_name;
	style* style_ = dynamic_cast<style*>(style_elm.get());
	if (style_ && line)
	{
		style_name = style_->style_name_;
		line->common_attlist_.chart_style_name_ = style_name;
		
		impl_->current_level_.back().graphic_properties = style_->content_.get_graphic_properties();
		impl_->set_default_series_color();
	}
	start_element(elm, style_elm, style_name);
}
void odf_chart_context::start_stock_gain_marker()
{
	office_element_ptr elm;
	create_element(L"chart", L"stock-gain-marker", elm, impl_->odf_context_);
	
	chart_stock_gain_marker *marker = dynamic_cast<chart_stock_gain_marker*>(elm.get());
//////////	
	impl_->styles_context_->create_style(L"",style_family::Chart, true, false, -1);		
	
	office_element_ptr & style_elm = impl_->styles_context_->last_state()->get_office_element();
	
	std::wstring style_name;
	style* style_ = dynamic_cast<style*>(style_elm.get());
	if (style_ && marker)
	{
		style_name = style_->style_name_;
		marker->common_attlist_.chart_style_name_ = style_name;
		
		style_->content_.add_get_style_graphic_properties();
	}
	start_element(elm, style_elm, style_name);
	
	impl_->set_default_series_color();
}
void odf_chart_context::start_stock_loss_marker()
{
	office_element_ptr elm;
	create_element(L"chart", L"stock-loss-marker", elm, impl_->odf_context_);
	
	chart_stock_loss_marker *marker = dynamic_cast<chart_stock_loss_marker*>(elm.get());
//////////	
	impl_->styles_context_->create_style(L"",style_family::Chart, true, false, -1);		
	
	office_element_ptr & style_elm = impl_->styles_context_->last_state()->get_office_element();
	
	std::wstring style_name;
	style* style_ = dynamic_cast<style*>(style_elm.get());
	if (style_ && marker)
	{
		style_name = style_->style_name_;
		marker->common_attlist_.chart_style_name_ = style_name;
	
		style_->content_.add_get_style_chart_properties();
		style_->content_.add_get_style_graphic_properties();
	}
	start_element(elm, style_elm, style_name);

	impl_->set_default_series_color();	
}
void odf_chart_context::set_stock_gain_marker_width(std::wstring val)
{
	size_t res = val.find(L"%");

	bool percent=false;
	if (std::wstring::npos != res)
	{
		val = val.substr(0,res);
		percent=true;
	}
	double dVal = boost::lexical_cast<double>(val);
}
void odf_chart_context::set_stock_loss_marker_width(std::wstring val)
{
	size_t res = val.find(L"%");

	bool percent=false;
	if (std::wstring::npos != res)
	{
		val = val.substr(0,res);
		percent=true;
	}
	double dVal = boost::lexical_cast<double>(val);
}
long odf_chart_context::get_count_data_points_series()
{
	return impl_->current_data_points_series_count_;
}
void odf_chart_context::start_data_point_series(int count)
{
	office_element_ptr elm;
	create_element(L"chart", L"data-point", elm, impl_->odf_context_);
	
	chart_data_point *data_point = dynamic_cast<chart_data_point*>(elm.get());
	if (data_point == NULL)return;

	if (count < 1) 
		count = get_count_data_points_series();
	if (count >= 1)
		data_point->chart_data_point_attlist_.chart_repeated_ = (unsigned int)count;
//////////	
	impl_->styles_context_->create_style(L"", style_family::Chart, true, false, -1);		
	
	office_element_ptr & style_elm = impl_->styles_context_->last_state()->get_office_element();
	
	std::wstring style_name;
	style* style_ = dynamic_cast<style*>(style_elm.get());
	if (style_)
	{
		style_name = style_->style_name_;
		data_point->chart_data_point_attlist_.common_attlist_.chart_style_name_ = style_name;
		
		style_->content_.add_get_style_chart_properties();
		style_->content_.add_get_style_graphic_properties();
		style_->content_.add_get_style_text_properties();
	}
	start_element(elm, style_elm, style_name);
}
void odf_chart_context::set_legend_position(int val)
{
	chart_legend *legend = dynamic_cast<chart_legend*>(impl_->current_level_.back().elm.get());
	if (legend == NULL)return;
	switch(val)
	{
		case 0: legend->chart_legend_attlist_.chart_legend_position_ = L"bottom";	break;//st_legendposB
		case 1: legend->chart_legend_attlist_.chart_legend_position_ = L"top-end";	break;//st_legendposTR 
		case 2: legend->chart_legend_attlist_.chart_legend_position_ = L"start";	break;//st_legendposL 
		case 3: legend->chart_legend_attlist_.chart_legend_position_ = L"end";		break;//st_legendposR
		case 4:	legend->chart_legend_attlist_.chart_legend_position_ = L"top";		break;//st_legendposT
	}
}
void odf_chart_context::set_layout_x(double val, int mode)//0=edge, 1=factor
{
	// ODF svg:x is an absolute coordinate from the chart's top-left corner (>= 0).
	// OOXML mode==factor (1) is a relative offset from an auto-positioned default; omit svg:x so
	// ODF consumers auto-position cleanly instead of writing negative or corner-piled coordinates.
	if (mode != 0 || val < 0.0 || impl_->current_chart_state_.chart_width_pt <= 0.0)
		return;

	val = impl_->current_chart_state_.chart_width_pt * val;

	length x_cm = length(length(val,length::pt).get_value_unit(length::cm),length::cm);

	chart_legend *legend = dynamic_cast<chart_legend*>(impl_->current_level_.back().elm.get());
	if (legend)legend->chart_legend_attlist_.common_draw_position_attlist_.svg_x_ = x_cm;

	chart_plot_area *plot_area = dynamic_cast<chart_plot_area*>(impl_->current_level_.back().elm.get());
	if (plot_area)plot_area->chart_plot_area_attlist_.common_draw_position_attlist_.svg_x_ = x_cm;
	
	chart_title *title = dynamic_cast<chart_title*>(impl_->current_level_.back().elm.get());
	if (title)title->chart_title_attlist_.common_draw_position_attlist_.svg_x_ = x_cm;
}
void odf_chart_context::set_display_label(bool Val)
{
	if (!impl_->current_level_.back().chart_properties)return;
	impl_->current_level_.back().chart_properties->display_label_ =  Val;
}
void odf_chart_context::set_display_label_position(int type)
{
	if (!impl_->current_level_.back().chart_properties)return;
	//impl_->current_level_.back().chart_properties->chart:label-arrangement_ =  Val;
}
void odf_chart_context::set_axis_orientation(int type)
{
	if (!impl_->current_level_.back().chart_properties)return;
	if (type == 0) impl_->current_level_.back().chart_properties->reverse_direction_ =  true;
}
void odf_chart_context::set_axis_max(double val)
{
	if (!impl_->current_level_.back().chart_properties)return;
	impl_->current_level_.back().chart_properties->maximum_ =  val;
}
void odf_chart_context::set_axis_min(double val)
{
	if (!impl_->current_level_.back().chart_properties)return;
	impl_->current_level_.back().chart_properties->minimum_ =  val;
}
void odf_chart_context::set_axis_tick_minor(int type)
{
	if (!impl_->current_level_.back().chart_properties)return;

	switch (type)
	{
		case 0: break;//		st_tickmarkCROSS = 0,		
		case 1: //		st_tickmarkIN = 1,
		impl_->current_level_.back().chart_properties->tick_marks_minor_inner_ = true;	
		impl_->current_level_.back().chart_properties->tick_marks_minor_outer_ = false; break;
		case 2: //		st_tickmarkNONE = 2,
		impl_->current_level_.back().chart_properties->tick_marks_minor_inner_ = false;	
		impl_->current_level_.back().chart_properties->tick_marks_minor_outer_ = false; break;
		case 3: //		st_tickmarkOUT = 3
		impl_->current_level_.back().chart_properties->tick_marks_minor_inner_ = false;	
		impl_->current_level_.back().chart_properties->tick_marks_minor_outer_ = true; break;
	}

}
void odf_chart_context::set_no_fill(bool Val)
{
	if (Val == false)return;
	if (!impl_->current_level_.back().graphic_properties)return;

	impl_->current_level_.back().graphic_properties->common_draw_fill_attlist_.draw_fill_ = draw_fill(draw_fill::none);

}
void odf_chart_context::set_axis_tick_major(int type)
{
	if (!impl_->current_level_.back().chart_properties)return;
	switch (type)
	{
		case 0: break;//		st_tickmarkCROSS = 0,		
		case 1: //		st_tickmarkIN = 1,
		impl_->current_level_.back().chart_properties->tick_marks_major_inner_ = true;	
		impl_->current_level_.back().chart_properties->tick_marks_major_outer_ = false; break;
		case 2: //		st_tickmarkNONE = 2,
		impl_->current_level_.back().chart_properties->tick_marks_major_inner_ = false;	
		impl_->current_level_.back().chart_properties->tick_marks_major_outer_ = false; break;
		case 3: //		st_tickmarkOUT = 3
		impl_->current_level_.back().chart_properties->tick_marks_major_inner_ = false;	
		impl_->current_level_.back().chart_properties->tick_marks_major_outer_ = true; break;
	}
}
void odf_chart_context::set_axis_logarithmic(bool val)
{
	if (!impl_->current_level_.back().chart_properties)return;
	impl_->current_level_.back().chart_properties->logarithmic_ =  val;
}
void odf_chart_context::set_axis_id(unsigned int id)
{
	if (impl_->axis_.size()>0)impl_->axis_.back().oox_id = id;
}
void odf_chart_context::set_axis_visible(bool val)
{
	if (!impl_->current_level_.back().chart_properties)return;
	impl_->current_level_.back().chart_properties->visible_ =  val;
}
void odf_chart_context::set_axis_dimension(int type)
{
	chart_axis *axis = impl_->get_current_axis();
	if (!axis)return;

	std::wstring val;
	if (type == 1) val = L"x";
	if (type == 2) val = L"y";
	if (type == 3) val = L"z";
	
	axis->chart_axis_attlist_.chart_dimension_ = val;
	//axis->chart_axis_attlist_.chart_name_ = std::wstring(L"axis-") + boost::lexical_cast<std::wstring>(impl_->axis_.size()+1); 

	if (impl_->axis_.size()>0)
	{
		impl_->axis_.back().dimension = type;
		//impl_->axis_.back().name = *axis->chart_axis_attlist_.chart_name_;
	}
}
void odf_chart_context::set_axis_position(int type)
{	
	if (!impl_->current_level_.back().chart_properties)return;
			//st_axposB = 0,
			//st_axposL = 1,
			//st_axposR = 2,
			//st_axposT = 3
	//if (type ==0 || type ==2)
	//	impl_->current_level_.back().chart_properties->axis_position_ = L"end";
	//if (type ==1 || type ==3)
	//	impl_->current_level_.back().chart_properties->axis_position_ = L"start";
//a value of type double – the axis line is placed at the given value on the crossing axis. 
//If the crossing axis is an axis displaying categories rather than values, a value of 1 indicates that the axis should be placed at the first category, a value of 2 indicates that the axis should be placed at the second category and so forth.
}
void odf_chart_context::set_axis_label_position(int type)
{	
	if (!impl_->current_level_.back().chart_properties)return;
			//st_ticklblposHIGH = 0,
			//st_ticklblposLOW = 1,
			//st_ticklblposNEXTTO = 2,
			//st_ticklblposNONE = 3
	if (type ==1)impl_->current_level_.back().chart_properties->axis_label_position_ = L"outside-start";
	if (type ==0)impl_->current_level_.back().chart_properties->axis_label_position_ = L"outside-end";
	if (type ==2)impl_->current_level_.back().chart_properties->axis_label_position_ = L"near-axis";

	//near-axis-other-side
	//near-axis //default

}
void odf_chart_context::set_layout_y(double val,int mode)//0=edge, 1=factor
{
	if (mode != 0 || val < 0.0 || impl_->current_chart_state_.chart_height_pt <= 0.0)
		return;

	val = impl_->current_chart_state_.chart_height_pt * val;

	length y_cm = length(length(val, length::pt).get_value_unit(length::cm),length::cm);

	chart_legend *legend = dynamic_cast<chart_legend*>(impl_->current_level_.back().elm.get());
	if (legend)legend->chart_legend_attlist_.common_draw_position_attlist_.svg_y_ = y_cm;

	chart_plot_area *plot_area = dynamic_cast<chart_plot_area *>(impl_->current_level_.back().elm.get());
	if (plot_area)plot_area->chart_plot_area_attlist_.common_draw_position_attlist_.svg_y_ = y_cm;
	
	chart_title *title = dynamic_cast<chart_title*>(impl_->current_level_.back().elm.get());
	if (title)title->chart_title_attlist_.common_draw_position_attlist_.svg_y_ = y_cm;
}
void odf_chart_context::set_layout_w(double val,int mode)//0=edge, 1=factor
{
	if (val <= 0.0 || impl_->current_chart_state_.chart_width_pt <= 0.0)
		return;

	double width_pt = impl_->current_chart_state_.chart_width_pt * val;

	chart_legend *legend = dynamic_cast<chart_legend*>(impl_->current_level_.back().elm.get());
	chart_plot_area *plot_area = dynamic_cast<chart_plot_area *>(impl_->current_level_.back().elm.get());

	if (mode == 0)
	{
		if (legend && legend->chart_legend_attlist_.common_draw_position_attlist_.svg_x_)
			width_pt -= legend->chart_legend_attlist_.common_draw_position_attlist_.svg_x_->get_value_unit(length::pt);
		else if (plot_area && plot_area->chart_plot_area_attlist_.common_draw_position_attlist_.svg_x_)
			width_pt -= plot_area->chart_plot_area_attlist_.common_draw_position_attlist_.svg_x_->get_value_unit(length::pt);
		if (width_pt <= 0.0)
			return;
	}

	length width_cm = length(length(width_pt,length::pt).get_value_unit(length::cm),length::cm);

	if (legend)legend->chart_legend_attlist_.chartooo_width_ = width_cm;
	if (plot_area)plot_area->chart_plot_area_attlist_.common_draw_size_attlist_.svg_width_ = width_cm;
}
void odf_chart_context::set_layout_h(double val, int mode)//0=edge, 1=factor
{
	if (val <= 0.0 || impl_->current_chart_state_.chart_height_pt <= 0.0)
		return;

	double height_pt = impl_->current_chart_state_.chart_height_pt * val;

	chart_legend *legend = dynamic_cast<chart_legend*>(impl_->current_level_.back().elm.get());
	chart_plot_area *plot_area = dynamic_cast<chart_plot_area *>(impl_->current_level_.back().elm.get());

	if (mode == 0)
	{
		if (legend && legend->chart_legend_attlist_.common_draw_position_attlist_.svg_y_)
			height_pt -= legend->chart_legend_attlist_.common_draw_position_attlist_.svg_y_->get_value_unit(length::pt);
		else if (plot_area && plot_area->chart_plot_area_attlist_.common_draw_position_attlist_.svg_y_)
			height_pt -= plot_area->chart_plot_area_attlist_.common_draw_position_attlist_.svg_y_->get_value_unit(length::pt);
		if (height_pt <= 0.0)
			return;
	}

	length height_cm = length(length(height_pt,length::pt).get_value_unit(length::cm),length::cm);

	if (legend)legend->chart_legend_attlist_.chartooo_height_ = height_cm;
	if (plot_area)plot_area->chart_plot_area_attlist_.common_draw_size_attlist_.svg_height_ = height_cm;
}

void odf_chart_context::start_element(office_element_ptr & elm, office_element_ptr & style_elm, const std::wstring & style_name)
{
	size_t level = impl_->current_level_.size();
	
	drawing_context()->start_element(elm, style_elm);
	//if (!impl_->current_level_.empty()) impl_->current_level_.back()->add_child_element(elm); no need...inheritance via start_element in drawing
	
	odf_element_state state = {elm, style_name, style_elm, level, 0};	
	impl_->current_chart_state_.elements_.push_back(state);
	
	odf_chart_level_state level_state(elm);
	style* style_ = dynamic_cast<style*>(style_elm.get());
	if (style_)
	{
		level_state.chart_properties = style_->content_.get_chart_properties(); 
		level_state.graphic_properties = style_->content_.get_graphic_properties();
		level_state.paragraph_properties = style_->content_.get_paragraph_properties();
		level_state.text_properties = style_->content_.get_text_properties();
	}
	impl_->current_level_.push_back(level_state);
}

void odf_chart_context::end_element()
{
	if (impl_->current_level_.back().paragraph_properties)
	{
		if (impl_->current_level_.back().paragraph_properties->style_writing_mode_)
		{
			switch (impl_->current_level_.back().paragraph_properties->style_writing_mode_->get_type())
			{
			case writing_mode::LrTb:
			case writing_mode::RlTb:
			case writing_mode::Lr:
				impl_->current_level_.back().chart_properties->style_direction_ = direction(direction::Ltr); break;
			case writing_mode::TbRl:
			case writing_mode::TbLr:
			case writing_mode::Tb:
				impl_->current_level_.back().chart_properties->style_direction_ = direction(direction::Ttb); break;
			}
			impl_->current_level_.back().chart_properties->common_rotation_angle_attlist_.style_rotation_angle_ = 0;
		}
	}
	impl_->current_level_.pop_back();
	drawing_context()->end_element();
}

void odf_chart_context::end_chart()
{
	if (impl_->current_chart_state_.elements_.empty()) return;

	impl_->create_local_table();
	
	end_element();
///////////////////


	size_t cat = 0;
	for (size_t i = 0; i < impl_->axis_.size() && false == impl_->categories_.empty(); i++)
	{
		if (impl_->axis_[i].elm == NULL) continue;
		
		if (impl_->axis_[i].dimension == 1 )
		{
			if (cat < impl_->categories_.size())
			{
				if (impl_->categories_[cat].type == 1) 
				{
					add_categories(impl_->categories_[cat].ref, impl_->categories_[cat].format_code, impl_->axis_[i].elm);
				}
				else
				{
					if (i == 0) 
					{
						chart_axis *axis = dynamic_cast<chart_axis*>(impl_->axis_[i].elm.get());
						axis->chart_axis_attlist_.chart_dimension_ = L"x";
					}
				}
				cat++;
			}
		}
	}
///////////////
	impl_->chart_list_.push_back(impl_->current_chart_state_);

	impl_->clear_current();
}

void odf_chart_context::set_series_value_formula(const std::wstring & oox_ref, const std::wstring & format_code)
{
	std::wstring odf_ref = impl_->convert_formula(oox_ref);

	chart_series *series = impl_->get_current_series();
	if (series == NULL)return;

	Impl::_range r (odf_ref, format_code, false, series);
	impl_->data_cell_ranges_.push_back(r);
	impl_->last_data_target_ = target_series_values;

	if (!impl_->local_series_.empty())
	{
		impl_->local_series_.back().has_values_formula = !oox_ref.empty();
		impl_->local_series_.back().values_ref = odf_ref;
	}

	if (false == odf_ref.empty())
	{
		series->chart_series_attlist_.chart_values_cell_range_address_ = odf_ref;
		impl_->current_data_points_series_count_ = formulas_converter_chart.get_count_value_points(oox_ref);
	}
	else
	{
		impl_->current_data_points_series_count_ = 0;
	}
}

void odf_chart_context::set_series_label_formula(const std::wstring & oox_ref)
{
	std::wstring odf_ref = impl_->convert_formula(oox_ref);

	chart_series *series = impl_->get_current_series();
	if (series == NULL) return;	

	Impl::_range r (odf_ref, L"", true, series);
	impl_->data_cell_ranges_.push_back(r);
	impl_->last_data_target_ = target_series_label;

	if (!impl_->local_series_.empty())
	{
		impl_->local_series_.back().has_label_formula = !oox_ref.empty();
		impl_->local_series_.back().label_ref = odf_ref;
	}
	
	if (!odf_ref.empty())
	{
		series->chart_series_attlist_.chart_label_cell_address_ = odf_ref;
	}
}

void odf_chart_context::set_category_axis_formula(const std::wstring & oox_ref, const std::wstring & format_code, int type)
{
	std::wstring odf_ref = impl_->convert_formula(oox_ref);

	Impl::_range r (odf_ref, format_code, true, NULL);
	impl_->data_cell_ranges_.push_back(r);

	if (type == 2 && !impl_->local_series_.empty())
	{
		impl_->last_data_target_ = target_series_domain;
		impl_->local_series_.back().has_domain = true;
		impl_->local_series_.back().has_domain_formula = !oox_ref.empty();
		impl_->local_series_.back().domain_ref = odf_ref;
	}
	else
	{
		impl_->last_data_target_ = target_categories;
		odf_category_state category_state;
		category_state.ref = odf_ref;
		category_state.format_code = format_code;
		category_state.type = type;
		category_state.has_formula = !oox_ref.empty();
		impl_->categories_.push_back(category_state);
	}
}

void odf_chart_context::set_series_pie_explosion(int val)//or series point
{
	if (!impl_->current_level_.back().chart_properties)return;

	impl_->current_level_.back().chart_properties->pie_offset_ = val;	
}
void odf_chart_context::set_series_pie_bubble(bool val)
{
	if (!impl_->current_level_.back().chart_properties)return;
	
	impl_->current_level_.back().chart_properties->pie_bubble_ = val;	
	
}
//void odf_chart_context::set_cash(std::wstring format_code, std::vector<double> &data_double)
//{
//	if (data_double.size() <1 || impl_->data_cell_ranges_.size() < 1) return;
//
//	std::wstring ref = impl_->data_cell_ranges_.back();
//	std::vector<std::wstring> data_str;
//	
//	odf_cash_state state = {ref, format_code,/*data_double,*/data_str};
//	impl_->cash_.push_back(state);
//}

void odf_chart_context::set_cash(std::wstring format_code, std::vector<std::wstring> & data_str, bool categories, bool label, bool is_string, bool cache_present)
{
	if (impl_->last_data_target_ == target_series_values && !impl_->local_series_.empty())
	{
		odf_local_series_data & ser = impl_->local_series_.back();
		ser.values_cache_present = cache_present;
		ser.values_is_string = is_string;
		ser.values = data_str;
		if (impl_->current_data_points_series_count_ < 1 && !data_str.empty())
			impl_->current_data_points_series_count_ = (int)data_str.size();
	}
	else if (impl_->last_data_target_ == target_series_label && !impl_->local_series_.empty())
	{
		odf_local_series_data & ser = impl_->local_series_.back();
		ser.label_cache_present = cache_present;
		if (!data_str.empty() && !data_str[0].empty())
		{
			ser.has_label = true;
			ser.label_value = data_str[0];
		}
	}
	else if (impl_->last_data_target_ == target_series_domain && !impl_->local_series_.empty())
	{
		odf_local_series_data & ser = impl_->local_series_.back();
		ser.domain_cache_present = cache_present;
		ser.domain_is_string = is_string;
		ser.domain_values = data_str;
	}
	else if (impl_->last_data_target_ == target_categories && !impl_->categories_.empty())
	{
		odf_category_state & cat = impl_->categories_.back();
		cat.cache_present = cache_present;
		cat.is_string = is_string;
		cat.values = data_str;
		if (cat.format_code.empty())
			cat.format_code = format_code;
	}

	if (impl_->data_cell_ranges_.empty())	return;
	if (data_str.empty())					return;

	std::wstring ref = impl_->data_cell_ranges_.back().ref;
	
	int count_cash_values	= 0;
	bool by_row				= true;	
	int start_col			= 0;
	int start_row			= 0;

	if(ref.empty() && label && categories)
	{
		for (size_t i = 0 ; i < impl_->cash_.size(); i++)
		{
			if (impl_->cash_[i].label || impl_->cash_[i].categories)
			{
				ref			= impl_->cash_[i].ref;
				data_str	= impl_->cash_[i].data_str;
				format_code	= impl_->cash_[i].format_code;
				break;
			}
		}
	}
	if (ref.empty() && impl_->data_cell_ranges_.size() > 1)
	{//direction, count cash points
		int index_cash_y = impl_->data_cell_ranges_[impl_->data_cell_ranges_.size() - 2].index_cash;

		std::wstring ref_y = impl_->data_cell_ranges_[impl_->data_cell_ranges_.size() - 2].ref;
		
		std::vector<std::wstring> refs;
		boost::algorithm::split(refs, ref_y, boost::algorithm::is_any_of(L":"), boost::algorithm::token_compress_on);

		int col1 = -1, col2 = -1, row1 = -1, row2 = -1;

		if (refs.size() < 1) return;	
		if (refs[0].empty()) return;

		utils::parsing_ref( refs[0], col1, row1);
		
		if (refs.size() > 1) 
		{
			utils::parsing_ref( refs[1], col2, row2);
		}
		else
		{
			col2 = col1; row2 = row1;
		}
		int count_cols = col2 - col1;
		int count_rows = row2 - row1;
	
		if (count_cols == 0)
		{
			start_col			= col2;
			start_row			= row1;
			count_cash_values	= count_rows + 1;
		}
		else
		{
			start_col			= col1;
			start_row			= row2;

			by_row = false;
			count_cash_values = count_cols + 1;
		}
		if (data_str.empty())
		{
			for (int i = 0 ; i < count_cash_values; i++)
				data_str.push_back(L"non");
		}
		std::wstring ref1, ref2;

		ref1 = std::wstring(L"local-table.") + utils::getColAddress(start_col) + boost::lexical_cast<std::wstring>(start_row);
		//
		if (by_row)
			ref2 = std::wstring(L"local-table.") + utils::getColAddress(start_col) + std::to_wstring(start_row + count_cash_values);
		else
			ref2 = std::wstring(L"local-table.") + utils::getColAddress(start_col + count_cash_values) + std::to_wstring(start_row);
	
		ref = ref1 + L":" + ref2;
	}
	if(ref.empty() && !data_str.empty())
	{
		// the most trivial generation A1... Ahhh

		ref = std::wstring(L"local-table.A1:") + std::wstring(L".A") + boost::lexical_cast<std::wstring>(data_str.size());
	}

	if (!ref.empty() && !data_str.empty())
	{
		odf_cash_state state = {ref, format_code, categories, label, data_str};	
		impl_->cash_.push_back(state);
		int cash_ind = (int)impl_->cash_.size() - 1;

		impl_->data_cell_ranges_.back().index_cash = cash_ind;	

		if (impl_->data_cell_ranges_.back().ref.empty())
			impl_->data_cell_ranges_.back().ref = ref;

		if (!categories && !label && (impl_->data_cell_ranges_.back().series) && 
			(!impl_->data_cell_ranges_.back().series->chart_series_attlist_.chart_values_cell_range_address_))
		{
			impl_->data_cell_ranges_.back().series->chart_series_attlist_.chart_values_cell_range_address_ = ref;
		}
		else if (categories && !impl_->categories_.empty())
		{
			if (impl_->categories_.back().ref.empty())
			{
				impl_->categories_.back().ref = ref;
			}
			if (impl_->categories_.back().format_code.empty())
			{
				impl_->categories_.back().format_code = format_code;
			}
		}
	}
}
bool odf_chart_context::has_complete_cached_data() const
{
	return impl_->has_complete_cached_data();
}
bool odf_chart_context::Impl::has_complete_cached_data() const
{
	if (local_series_.empty())
		return false;

	bool any_series_data = false;
	for (size_t i = 0; i < local_series_.size(); ++i)
	{
		const odf_local_series_data & ser = local_series_[i];
		if (!ser.values.empty() || !ser.domain_values.empty())
			any_series_data = true;
		if (ser.has_values_formula && !ser.values_cache_present)
			return false;
		if (ser.has_domain_formula && !ser.domain_cache_present)
			return false;
		if (ser.has_label_formula && !ser.label_cache_present)
			return false;
	}
	for (size_t i = 0; i < categories_.size(); ++i)
	{
		if (categories_[i].type == 1 && categories_[i].has_formula && !categories_[i].cache_present)
			return false;
	}
	return any_series_data;
}
void odf_chart_context::set_local_table(office_element_ptr & table_elm)
{
	if (!table_elm) return;

	impl_->current_level_[0].elm->add_child_element(table_elm);
	size_t level = impl_->current_level_.size();

	odf_element_state state(table_elm, L"", office_element_ptr(), level + 1);
	impl_->current_chart_state_.elements_.push_back(state);

	impl_->local_table_enabled_ = false;
	impl_->local_table_reset_ref_ = false;
}
void odf_chart_context::set_local_table (bool Val, bool use_cash_only)
{
	impl_->local_table_enabled_ = Val;
	impl_->local_table_reset_ref_ = use_cash_only;
}

// Strict, locale-independent check that a string is a finite xsd:double decimal/scientific number.
// Rejects non-numeric text (e.g. "I(mA)"), hex floats, NaN/Inf, and overflowing exponents.
static bool parse_finite_decimal_number(const std::wstring & raw, std::wstring & trimmed_out)
{
	size_t start = 0;
	while (start < raw.size() && (raw[start] == L' ' || raw[start] == L'\t' || raw[start] == L'\r' || raw[start] == L'\n'))
		++start;
	size_t end = raw.size();
	while (end > start && (raw[end - 1] == L' ' || raw[end - 1] == L'\t' || raw[end - 1] == L'\r' || raw[end - 1] == L'\n'))
		--end;
	if (start == end)
		return false;

	std::string ascii;
	ascii.reserve(end - start);
	for (size_t i = start; i < end; ++i)
	{
		const wchar_t c = raw[i];
		if (c > 0x7f)
			return false;
		ascii.push_back(static_cast<char>(c));
	}

	size_t pos = 0;
	if (pos < ascii.size() && (ascii[pos] == '+' || ascii[pos] == '-'))
		++pos;

	bool has_digits = false;
	while (pos < ascii.size() && ascii[pos] >= '0' && ascii[pos] <= '9')
	{
		has_digits = true;
		++pos;
	}
	if (pos < ascii.size() && ascii[pos] == '.')
	{
		++pos;
		while (pos < ascii.size() && ascii[pos] >= '0' && ascii[pos] <= '9')
		{
			has_digits = true;
			++pos;
		}
	}
	if (!has_digits)
		return false;

	if (pos < ascii.size() && (ascii[pos] == 'e' || ascii[pos] == 'E'))
	{
		++pos;
		if (pos < ascii.size() && (ascii[pos] == '+' || ascii[pos] == '-'))
			++pos;
		bool has_exp_digits = false;
		while (pos < ascii.size() && ascii[pos] >= '0' && ascii[pos] <= '9')
		{
			has_exp_digits = true;
			++pos;
		}
		if (!has_exp_digits)
			return false;
	}
	if (pos != ascii.size())
		return false;

	std::istringstream iss(ascii);
	iss.imbue(std::locale::classic());
	double parsed = 0.0;
	iss >> parsed;
	if (!iss || !iss.eof() || !std::isfinite(parsed))
		return false;

	trimmed_out = raw.substr(start, end - start);
	return true;
}

static void add_local_table_cell(odf_conversion_context * odf_context, office_element_ptr & row_elm,
	const std::wstring & value, bool force_string)
{
	office_element_ptr cell_elm;
	create_element(L"table", L"table-cell", cell_elm, odf_context);
	row_elm->add_child_element(cell_elm);

	if (value.empty())
		return;

	table_table_cell * cell = dynamic_cast<table_table_cell*>(cell_elm.get());
	if (!cell)
		return;

	std::wstring trimmed;
	const bool is_number = !force_string && parse_finite_decimal_number(value, trimmed);

	common_value_and_type_attlist vt;
	std::wstring display_text;
	if (is_number)
	{
		vt.office_value_type_ = office_value_type(office_value_type::Float);
		vt.office_value_ = trimmed;
		display_text = trimmed;
	}
	else
	{
		vt.office_value_type_ = office_value_type(office_value_type::String);
		display_text = value;
	}
	cell->attlist_.common_value_and_type_attlist_ = vt;

	odf_context->start_text_context();
	office_element_ptr p_elm;
	create_element(L"text", L"p", p_elm, odf_context);
	odf_context->text_context()->start_paragraph(p_elm, false);
	odf_context->text_context()->add_text_content(display_text);
	odf_context->text_context()->end_paragraph();
	for (size_t k = 0; k < odf_context->text_context()->text_elements_list_.size(); ++k)
	{
		if (odf_context->text_context()->text_elements_list_[k].level == 0)
			cell_elm->add_child_element(odf_context->text_context()->text_elements_list_[k].elm);
	}
	odf_context->end_text_context();
}

static std::wstring make_local_cell_ref(const std::wstring & table_name, size_t col_zero_based, size_t row_one_based)
{
	return table_name + L".$" + utils::getColAddress(col_zero_based) + L"$" + std::to_wstring(row_one_based);
}

static std::wstring make_local_range_ref(const std::wstring & table_name, size_t col_zero_based,
	size_t start_row_one_based, size_t end_row_one_based)
{
	const std::wstring col = utils::getColAddress(col_zero_based);
	return table_name + L".$" + col + L"$" + std::to_wstring(start_row_one_based) +
		L":" + table_name + L".$" + col + L"$" + std::to_wstring(end_row_one_based);
}

void odf_chart_context::Impl::create_local_table()
{
	if (local_table_enabled_ == false) return;

	const std::wstring table_name = L"local-table";

	// Synthesize a canonical ODF local-table:
	//   - Column A (<table:table-header-columns>): categories (or empty for pure XY scatter)
	//   - Columns B.. (<table:table-columns>): sequential X-domain and Y-value columns
	//   - Row 1 (<table:table-header-rows>): series labels
	//   - Rows 2.. (<table:table-rows>): data points (never row 1)
	std::vector<std::wstring> cat_values;
	bool cat_is_string = true;
	for (size_t i = 0; i < categories_.size(); ++i)
	{
		if (categories_[i].type == 1 && !categories_[i].values.empty())
		{
			cat_values = categories_[i].values;
			cat_is_string = categories_[i].is_string;
			break;
		}
	}
	if (!cat_values.empty())
	{
		const std::wstring cat_range = make_local_range_ref(table_name, 0, 2, 1 + cat_values.size());
		for (size_t i = 0; i < categories_.size(); ++i)
		{
			if (categories_[i].type == 1)
				categories_[i].ref = cat_range;
		}
	}

	struct local_data_column
	{
		std::wstring header;
		bool has_header = false;
		bool is_string = false;
		bool is_domain = false;
		std::vector<std::wstring> cells;
	};
	std::vector<local_data_column> data_cols;

	for (size_t i = 0; i < local_series_.size(); ++i)
	{
		odf_local_series_data & ser = local_series_[i];

		if (ser.has_domain && ser.domain)
		{
			if (!ser.domain_values.empty())
			{
				size_t domain_col_idx = data_cols.size();
				for (size_t c = 0; c < data_cols.size(); ++c)
				{
					if (data_cols[c].is_domain &&
						data_cols[c].is_string == ser.domain_is_string &&
						data_cols[c].cells == ser.domain_values)
					{
						domain_col_idx = c;
						break;
					}
				}
				if (domain_col_idx == data_cols.size())
				{
					local_data_column col;
					col.is_string = ser.domain_is_string;
					col.is_domain = true;
					col.cells = ser.domain_values;
					data_cols.push_back(col);
				}
				// +1 because column 0 (A) is the header/category column.
				ser.domain->table_cell_range_address_ =
					make_local_range_ref(table_name, domain_col_idx + 1, 2, 1 + ser.domain_values.size());
			}
		}

		if (ser.series && (!ser.values.empty() || ser.has_label))
		{
			const size_t col_idx = data_cols.size();
			local_data_column col;
			col.has_header = ser.has_label;
			col.header = ser.label_value;
			col.is_string = ser.values_is_string;
			col.is_domain = false;
			col.cells = ser.values;
			data_cols.push_back(col);

			const size_t odf_col = col_idx + 1; // Column B is 1
			if (!ser.values.empty())
			{
				ser.series->chart_series_attlist_.chart_values_cell_range_address_ =
					make_local_range_ref(table_name, odf_col, 2, 1 + ser.values.size());
			}
			if (ser.has_label)
			{
				ser.series->chart_series_attlist_.chart_label_cell_address_ =
					make_local_cell_ref(table_name, odf_col, 1);
			}
			else
			{
				ser.series->chart_series_attlist_.chart_label_cell_address_ = boost::none;
			}
		}
	}

	bool has_row_labels = false;
	for (size_t c = 0; c < data_cols.size(); ++c)
	{
		if (data_cols[c].has_header)
		{
			has_row_labels = true;
			break;
		}
	}
	const bool has_col_labels = !cat_values.empty();
	if (chart_plot_area * plot_area = dynamic_cast<chart_plot_area*>(plot_area_.get()))
	{
		if (has_row_labels && has_col_labels)
			plot_area->chart_plot_area_attlist_.chart_data_source_has_labels_ = L"both";
		else if (has_row_labels)
			plot_area->chart_plot_area_attlist_.chart_data_source_has_labels_ = L"row";
		else if (has_col_labels)
			plot_area->chart_plot_area_attlist_.chart_data_source_has_labels_ = L"column";
		else
			plot_area->chart_plot_area_attlist_.chart_data_source_has_labels_ = L"none";
	}

	// Build <table:table table:name="local-table"> directly without ods_table_state.
	office_element_ptr table_elm;
	create_element(L"table", L"table", table_elm, odf_context_);
	table_table * table = dynamic_cast<table_table*>(table_elm.get());
	if (!table)
		return;

	table->attlist_.table_name_ = table_name;

	current_level_[0].elm->add_child_element(table_elm);
	const size_t level = current_level_.size();
	odf_element_state state(table_elm, L"", office_element_ptr(), level + 1);
	current_chart_state_.elements_.push_back(state);

	// 1. <table:table-header-columns> (Column A)
	office_element_ptr cols_header_elm;
	create_element(L"table", L"table-header-columns", cols_header_elm, odf_context_);
	office_element_ptr header_col_elm;
	create_element(L"table", L"table-column", header_col_elm, odf_context_);
	cols_header_elm->add_child_element(header_col_elm);
	table_elm->add_child_element(cols_header_elm);

	// 2. <table:table-columns> (Columns B..; ODF 1.2 requires oneOrMore table:table-column inside)
	if (!data_cols.empty())
	{
		office_element_ptr cols_elm;
		create_element(L"table", L"table-columns", cols_elm, odf_context_);
		office_element_ptr data_col_elm;
		create_element(L"table", L"table-column", data_col_elm, odf_context_);
		if (table_table_column * col_obj = dynamic_cast<table_table_column*>(data_col_elm.get()))
		{
			if (data_cols.size() > 1)
				col_obj->attlist_.table_number_columns_repeated_ = (unsigned int)data_cols.size();
		}
		cols_elm->add_child_element(data_col_elm);
		table_elm->add_child_element(cols_elm);
	}

	// 3. <table:table-header-rows> (Row 1: series labels)
	office_element_ptr row_headers_elm;
	create_element(L"table", L"table-header-rows", row_headers_elm, odf_context_);
	office_element_ptr header_row_elm;
	create_element(L"table", L"table-row", header_row_elm, odf_context_);
	add_local_table_cell(odf_context_, header_row_elm, L"", true); // A1
	for (size_t c = 0; c < data_cols.size(); ++c)
	{
		add_local_table_cell(odf_context_, header_row_elm,
			data_cols[c].has_header ? data_cols[c].header : L"", true);
	}
	row_headers_elm->add_child_element(header_row_elm);
	table_elm->add_child_element(row_headers_elm);

	// 4. <table:table-rows> (Rows 2..: data points; always at least one row for ODF 1.2 validity)
	size_t max_rows = cat_values.size();
	for (size_t c = 0; c < data_cols.size(); ++c)
	{
		if (data_cols[c].cells.size() > max_rows)
			max_rows = data_cols[c].cells.size();
	}

	office_element_ptr rows_elm;
	create_element(L"table", L"table-rows", rows_elm, odf_context_);
	const size_t emitted_rows = max_rows > 0 ? max_rows : 1;
	const size_t total_cols = 1 + data_cols.size();
	auto is_row_empty = [&](size_t r) {
		if (r < cat_values.size() && !cat_values[r].empty())
			return false;
		for (size_t c = 0; c < data_cols.size(); ++c)
		{
			if (r < data_cols[c].cells.size() && !data_cols[c].cells[r].empty())
				return false;
		}
		return true;
	};
	for (size_t r = 0; r < emitted_rows; )
	{
		if (is_row_empty(r))
		{
			size_t run = 1;
			while (r + run < emitted_rows && is_row_empty(r + run))
				++run;

			office_element_ptr row_elm;
			create_element(L"table", L"table-row", row_elm, odf_context_);
			if (table_table_row * row_obj = dynamic_cast<table_table_row*>(row_elm.get()))
			{
				if (run > 1)
					row_obj->attlist_.table_number_rows_repeated_ = (unsigned int)run;
			}
			office_element_ptr cell_elm;
			create_element(L"table", L"table-cell", cell_elm, odf_context_);
			if (table_table_cell * cell_obj = dynamic_cast<table_table_cell*>(cell_elm.get()))
			{
				if (total_cols > 1)
					cell_obj->attlist_.table_number_columns_repeated_ = (unsigned int)total_cols;
			}
			row_elm->add_child_element(cell_elm);
			rows_elm->add_child_element(row_elm);
			r += run;
			continue;
		}

		office_element_ptr row_elm;
		create_element(L"table", L"table-row", row_elm, odf_context_);
		add_local_table_cell(odf_context_, row_elm,
			r < cat_values.size() ? cat_values[r] : L"", cat_is_string);
		for (size_t c = 0; c < data_cols.size(); ++c)
		{
			add_local_table_cell(odf_context_, row_elm,
				r < data_cols[c].cells.size() ? data_cols[c].cells[r] : L"",
				data_cols[c].is_string);
		}
		rows_elm->add_child_element(row_elm);
		++r;
	}
	table_elm->add_child_element(rows_elm);
}

}
}
