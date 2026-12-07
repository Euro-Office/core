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

#include <map>
#include <ostream>
#include <sstream>
#include <string>
#include <vector>

#include <boost/regex.hpp>

#include <xml/xmlchar.h>
#include "odf_document.h"

#include "draw_common.h"

#include "serialize_elements.h"
#include "style_graphic_properties.h"
#include "odfcontext.h"

#include "../../Reader/Converter/xlsx_package.h"
#include "../../Reader/Converter/docx_package.h"
#include "../../Reader/Converter/pptx_package.h"

#include "../../DataTypes/length.h"
#include "../../DataTypes/borderstyle.h"

#include "../../../OfficeUtils/src/OfficeUtils.h"
#include "../../../Common/OfficeFileFormatChecker.h"
#include "../../../Common/3dParty/pole/pole.h"

namespace cpdoccore { 
namespace odf_reader {

// draw-image-attlist
void draw_image_attlist::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    CP_APPLY_ATTR(L"draw:filter-name", draw_filter_name_);
}

/// draw-frame-attlist
void draw_frame_attlist::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
	CP_APPLY_ATTR(L"draw:copy-of", draw_copy_of_);
    CP_APPLY_ATTR(L"fo:min-width", fo_min_width_);
    CP_APPLY_ATTR(L"fo:min-height", fo_min_height_);
}
/// draw-gframe-attlist
void draw_g_attlist::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
}
/// draw-chart-attlist

void draw_chart_attlist::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    //CP_APPLY_ATTR(L"draw:filter-name", draw_filter_name_);
}
//------------------------------------------------------------------------------------------------------------
// draw:image
//------------------------------------------------------------------------------------------------------------
const wchar_t * draw_image::ns = L"draw";
const wchar_t * draw_image::name = L"image";

void draw_image::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
	office_element*  last_element = getContext()->get_last_element();
	if ((!last_element) || (last_element->get_type() != typeDrawFrame))
	{
		draw_frame_ptr = office_element_creator::get()->create(L"draw", L"frame", getContext(), false);
		draw_frame_ptr->add_attributes(Attributes);
	}	
	CP_APPLY_ATTR(L"draw:mime-type", draw_mime_type_);
	
	draw_image_attlist_.add_attributes(Attributes);
    xlink_attlist_.add_attributes(Attributes);
}
void draw_image::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    if CP_CHECK_NAME(L"office", L"binary-data")
    {
        CP_CREATE_ELEMENT(office_binary_data_);
    }
    else
    {
        CP_CREATE_ELEMENT(content_);
    }
}
std::wostream & draw_image::text_to_stream(std::wostream & _Wostream, bool bXmlEncode) const
{
    return _Wostream;
}
//------------------------------------------------------------------------------------------------------------
// draw:chart
//------------------------------------------------------------------------------------------------------------
const wchar_t * draw_chart::ns = L"draw";
const wchar_t * draw_chart::name = L"chart";

std::wostream & draw_chart::text_to_stream(std::wostream & _Wostream, bool bXmlEncode) const
{
    return _Wostream;
}

void draw_chart::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    draw_chart_attlist_.add_attributes(Attributes);
    xlink_attlist_.add_attributes(Attributes);
}

void draw_chart::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    //if CP_CHECK_NAME(L"office", L"title")
    //{
    //    CP_CREATE_ELEMENT(title_);
    //}
    //else 
    //{
        CP_CREATE_ELEMENT(content_);
    //}
}


//------------------------------------------------------------------------------------------------------------
// draw:g
//------------------------------------------------------------------------------------------------------------
const wchar_t * draw_g::ns = L"draw";
const wchar_t * draw_g::name = L"g";
void draw_g::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    common_draw_attlists_.shape_with_text_and_styles_.add_attributes(Attributes);
    common_draw_attlists_.position_.add_attributes(Attributes);
    common_draw_attlists_.rel_size_.add_attributes(Attributes);
    
	draw_g_attlist_.add_attributes(Attributes);
}
void draw_g::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
	CP_CREATE_ELEMENT(content_);

	if (content_.empty()) return;

	draw_g		*group = dynamic_cast<draw_g*>		(content_.back().get());
	draw_frame	*frame = dynamic_cast<draw_frame*>	(content_.back().get());
	draw_shape	*shape = dynamic_cast<draw_shape*>	(content_.back().get());

	if (group)
	{		
		int x = 0, y = 0, cx = 0, cy = 0;
		if (group->common_draw_attlists_.position_.svg_x_ && group->common_draw_attlists_.position_.svg_y_)
		{
			x = get_value_emu(group->common_draw_attlists_.position_.svg_x_);
			y = get_value_emu(group->common_draw_attlists_.position_.svg_y_);
		}
		else
		{
			x = group->position_child_x1;
			y = group->position_child_y1;
		}

		if (group->common_draw_attlists_.rel_size_.common_draw_size_attlist_.svg_width_ && 
			group->common_draw_attlists_.rel_size_.common_draw_size_attlist_.svg_height_)
		{
			cx = get_value_emu(group->common_draw_attlists_.rel_size_.common_draw_size_attlist_.svg_width_);
			cy = get_value_emu(group->common_draw_attlists_.rel_size_.common_draw_size_attlist_.svg_height_);
		}
		else
		{
			cx = group->position_child_x2 - group->position_child_x1;
			cy = group->position_child_y2 - group->position_child_y1;
		}
		
		if (position_child_x1 > x || position_child_x1 == 0x7fffffff) position_child_x1 = x;
		if (position_child_y1 > y || position_child_y1 == 0x7fffffff) position_child_y1 = y;
		
		if (position_child_x2 < x + cx || position_child_x2 == 0x7fffffff) position_child_x2 = x + cx;
		if (position_child_y2 < y + cy || position_child_y2 == 0x7fffffff) position_child_y2 = y + cy;
	}
	else if (frame)
	{
		int x = 0, y = 0, cx = 0, cy = 0;
		x = get_value_emu(frame->common_draw_attlists_.position_.svg_x_);
		y = get_value_emu(frame->common_draw_attlists_.position_.svg_y_);

		cx = get_value_emu(frame->common_draw_attlists_.rel_size_.common_draw_size_attlist_.svg_width_);
		cy = get_value_emu(frame->common_draw_attlists_.rel_size_.common_draw_size_attlist_.svg_height_);

		if (position_child_x1 > x || position_child_x1 == 0x7fffffff) position_child_x1 = x;
		if (position_child_y1 > y || position_child_y1 == 0x7fffffff) position_child_y1 = y;
		
		if (position_child_x2 < x + cx || position_child_x2 == 0x7fffffff) position_child_x2 = x + cx;
		if (position_child_y2 < y + cy || position_child_y2 == 0x7fffffff) position_child_y2 = y + cy;

		if (frame->is_object_)
		{
			object_index = content_.size() - 1;
		}
	}
	else if (shape)
	{
		int x = 0, y = 0, cx = 0, cy = 0;
		x = get_value_emu(shape->common_draw_attlists_.position_.svg_x_);
		y = get_value_emu(shape->common_draw_attlists_.position_.svg_y_);

		cx = get_value_emu(shape->common_draw_attlists_.rel_size_.common_draw_size_attlist_.svg_width_);
		cy = get_value_emu(shape->common_draw_attlists_.rel_size_.common_draw_size_attlist_.svg_height_);

		if (position_child_x1 > x || position_child_x1 == 0x7fffffff) position_child_x1 = x;
		if (position_child_y1 > y || position_child_y1 == 0x7fffffff) position_child_y1 = y;
		
		if (position_child_x2 < x + cx || position_child_x2 == 0x7fffffff) position_child_x2 = x + cx;
		if (position_child_y2 < y + cy || position_child_y2 == 0x7fffffff) position_child_y2 = y + cy;
	}
}

std::wostream & draw_g::text_to_stream(std::wostream & _Wostream, bool bXmlEncode) const
{
    CP_SERIALIZE_TEXT(content_, bXmlEncode);
    return _Wostream;
}

//------------------------------------------------------------------------------------------------------------
// draw:frame
//------------------------------------------------------------------------------------------------------------
const wchar_t * draw_frame::ns = L"draw";
const wchar_t * draw_frame::name = L"frame";

std::wostream & draw_frame::text_to_stream(std::wostream & _Wostream, bool bXmlEncode) const
{
    CP_SERIALIZE_TEXT(content_, bXmlEncode);
    return _Wostream;
}
void draw_frame::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
 	idx_in_owner = -1;

	common_draw_attlists_.shape_with_text_and_styles_.add_attributes(Attributes);
    common_draw_attlists_.position_.add_attributes(Attributes);
    common_draw_attlists_.rel_size_.add_attributes(Attributes);
    
	draw_frame_attlist_.add_attributes(Attributes);
}
void draw_frame::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    if (CP_CHECK_NAME(L"draw", L"text-box") ||
        CP_CHECK_NAME(L"draw", L"image")	||
        CP_CHECK_NAME(L"table", L"table")	||
        CP_CHECK_NAME(L"draw", L"object-ole")||
        CP_CHECK_NAME(L"draw", L"applet")	||
        CP_CHECK_NAME(L"draw", L"floating-frame")||
        CP_CHECK_NAME(L"draw", L"plugin")
		)	
    {
        CP_CREATE_ELEMENT(content_);
    }
	else if CP_CHECK_NAME(L"draw", L"object")	//embedded object
    {
        CP_CREATE_ELEMENT(content_);
		is_object_ = true;
    }
    else if CP_CHECK_NAME(L"office", L"event-listeners")
    {
        CP_CREATE_ELEMENT(office_event_listeners_);                    
    }
    else if CP_CHECK_NAME(L"draw", L"glue-point")
    {
        CP_CREATE_ELEMENT(draw_glue_point_);
    }
    else if CP_CHECK_NAME(L"draw", L"image-map")
    {
        CP_CREATE_ELEMENT(draw_image_map_);
    }
    else if (   CP_CHECK_NAME(L"draw", L"contour-polygon") ||
                CP_CHECK_NAME(L"draw", L"contour-path") )
    {
        CP_CREATE_ELEMENT(draw_contour_);        
    }
	else if (CP_CHECK_NAME(L"svg", L"title"))
	{
		CP_CREATE_ELEMENT(svg_title_);
	}
	else if (CP_CHECK_NAME(L"svg", L"desc"))
	{
		CP_CREATE_ELEMENT(svg_desc_);
	}
    else
    {
        CP_NOT_APPLICABLE_ELM();
    }
}

///////////////////////

void draw_text_box_attlist::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
    CP_APPLY_ATTR(L"draw:chain-next-name", draw_chain_next_name_);
    CP_APPLY_ATTR(L"draw:corner-radius", draw_corner_radius_);
    CP_APPLY_ATTR(L"fo:min-width", fo_min_width_);
    CP_APPLY_ATTR(L"fo:min-height", fo_min_height_);
    CP_APPLY_ATTR(L"fo:max-width", fo_max_width_);
    CP_APPLY_ATTR(L"fo:max-height", fo_max_height_);
}

//------------------------------------------------------------------------------------------------------------
// draw:text-box
//------------------------------------------------------------------------------------------------------------
const wchar_t * draw_text_box::ns = L"draw";
const wchar_t * draw_text_box::name = L"text-box";

std::wostream & draw_text_box::text_to_stream(std::wostream & _Wostream, bool bXmlEncode) const
{
    CP_SERIALIZE_TEXT(content_, bXmlEncode);
    return _Wostream;
}

void draw_text_box::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
	office_element*  last_element = getContext()->get_last_element();
	if ((!last_element) || (last_element->get_type() != typeDrawFrame))
	{
		draw_frame_ptr = office_element_creator::get()->create(L"draw", L"frame", getContext(), false);
		draw_frame_ptr->add_attributes(Attributes);
	}
    draw_text_box_attlist_.add_attributes(Attributes);
}

void draw_text_box::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_CREATE_ELEMENT(content_); 
}

//------------------------------------------------------------------------------------------------------------
// draw:object
//------------------------------------------------------------------------------------------------------------
const wchar_t * draw_object::ns = L"draw";
const wchar_t * draw_object::name = L"object";

void draw_object::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
	office_element*  last_element = getContext()->get_last_element();
	if ((!last_element) || (last_element->get_type() != typeDrawFrame))
	{
		draw_frame_ptr = office_element_creator::get()->create(L"draw", L"frame", getContext(), false);
		draw_frame_ptr->add_attributes(Attributes);
	}
	
	draw_object_attlist_.add_attributes(Attributes);
    xlink_attlist_.add_attributes(Attributes);
}

void draw_object::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    if CP_CHECK_NAME(L"office", L"document")
    {
		//embedded
		odf_document_ = odf_document_ptr( new odf_document(Reader, NSDirectory::GetTempPath()));
    }
}

//------------------------------------------------------------------------------------------------------------
// draw:object-ole
//------------------------------------------------------------------------------------------------------------
const wchar_t * draw_object_ole::ns = L"draw";
const wchar_t * draw_object_ole::name = L"object-ole";

void draw_object_ole::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
	CP_APPLY_ATTR(L"draw:class-id", draw_class_id_);

    xlink_attlist_.add_attributes(Attributes);
}

void draw_object_ole::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM(); 
}

void draw_object_ole::detectObject(const std::wstring &fileName, std::wstring &prog, std::wstring &extension, oox::_rels_type &rels)
{
	extension = L".bin";

	POLE::Storage *storage = new POLE::Storage(fileName.c_str());
	if ((storage) && (storage->open(false, false) == true))
	{
		rels = oox::typeOleObject;

		std::wstring prog;
		POLE::Stream* pStream = new POLE::Stream(storage, L"CompObj");
		if ((pStream) && (pStream->size() > 28))
		{
			//skip the CompObjHeader
			pStream->seek(28);

			int sz_obj = (int)pStream->size() - 28;

			std::vector<std::string> str;
			
			while (sz_obj > 4)
			{
				_UINT32 sz = 0;			
				pStream->read((unsigned char*)&sz, 4); sz_obj-= 4;
				
				if (sz > sz_obj) 
					break;
				unsigned char *data  = new unsigned char[sz];
				pStream->read(data, sz);

				str.push_back(std::string((char*)data, sz));
				delete []data;

				sz_obj-= sz;
			}
			if (!str.empty())
			{
				prog = std::wstring (str.back().begin(), str.back().end());
			}
			delete pStream;
		}
		delete storage;
	}
	else
	{
		COfficeFileFormatChecker checker(fileName);
		switch(checker.nFileType)
		{
		case AVS_OFFICESTUDIO_FILE_DOCUMENT_DOC:
		case AVS_OFFICESTUDIO_FILE_DOCUMENT_DOC_FLAT:	extension = L".doc"; prog = L"Word"; rels = oox::typeOleObject; break;
		case AVS_OFFICESTUDIO_FILE_DOCUMENT_DOCX:		extension = L".docx"; prog = L"Word"; rels = oox::typeMsObject; break; 

		case AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLS:		extension = L".xls"; prog = L"Excel"; rels = oox::typeOleObject; break;
		case AVS_OFFICESTUDIO_FILE_SPREADSHEET_XLSX:	extension = L".xlsx"; prog = L"Excel"; rels = oox::typeMsObject; break;

		case AVS_OFFICESTUDIO_FILE_PRESENTATION_PPT:	extension = L".ppt"; prog = L"PowerPoint"; rels = oox::typeOleObject; break;
		case AVS_OFFICESTUDIO_FILE_PRESENTATION_PPTX:	extension = L".pptx"; prog = L"PowerPoint"; rels = oox::typeMsObject; break;

		}
	}
}

namespace
{
// Objects inside objects (draw:object naming a text or sheet document) are converted into documents
// of their own, whose objects are converted in turn. Per thread:
// - nesting: the embedded documents being converted, one inside the other. An object inside an
//   object is converted; one level further down only the replacement image is shown.
// - conversions: what the objects of one top-level conversion share, kept by the outermost
//   draw_object::conversion_scope. A document named by several objects is converted once (its
//   result is written into its folder, so they all use the same file), and at most
//   max_embedded_conversions documents are converted for objects inside embedded documents.
//   Objects in the document itself are not counted: there is one conversion per document they
//   name, so the document bounds them. The type of an object is only known once its document is
//   read, so when the budget is used up, the later objects inside embedded documents are not read:
//   charts and formulas among them show only their replacement image too.
const int max_nesting = 2;
const int max_embedded_conversions = 32;

struct embedded_conversions
{
	embedded_conversions() : count(0) {}

	int count;
	std::map<std::pair<std::wstring, int>, std::wstring> results; // folder and type -> converted file
};

thread_local int nesting = 0;
thread_local embedded_conversions * conversions = NULL;

bool embedded_budget_used()
{
	return nesting > 0 && conversions && conversions->count >= max_embedded_conversions;
}
}

draw_object::conversion_scope::conversion_scope() : owner_(conversions == NULL)
{
	if (owner_) conversions = new embedded_conversions();
}

draw_object::conversion_scope::~conversion_scope()
{
	if (owner_)
	{
		delete conversions;
		conversions = NULL;
	}
}

// The folder of the document an object's href names inside the package folder root, or "" when
// the href names the package itself or a folder above it ("." or "..", also from inside an
// object): such an object would convert its own or an outer document again, so only its
// replacement image is shown. Also "" one level below an object inside an object, and inside
// embedded documents once the budget is used up (see embedded_conversions): such objects show only
// their replacement image, whatever their type, and their documents are not read.
std::wstring draw_object::object_document_path(const std::wstring & href, const std::wstring & root)
{
	if (nesting >= max_nesting || embedded_budget_used()) return L"";

	std::vector<std::wstring> parts;
	for (size_t start = 0; start <= href.size();)
	{
		size_t end = href.find_first_of(L"/\\", start);
		if (end == std::wstring::npos) end = href.size();

		const std::wstring part = href.substr(start, end - start);
		if (part == L"..")
		{
			if (parts.empty()) return L"";
			parts.pop_back();
		}
		else if (!part.empty() && part != L".")
			parts.push_back(part);

		start = end + 1;
	}
	if (parts.empty()) return L"";

	std::wstring path = root;
	for (size_t i = 0; i < parts.size(); ++i)
		path += FILE_SEPARATOR_STR + parts[i];
	return path;
}

std::wstring draw_object::office_convert(odf_document_ptr odfDocument, int type)
{
	if (!odfDocument) return L"";

	// Objects that name their own or an outer document are not opened (object_document_path).
	// As a backstop, objects inside objects stop after max_nesting levels, a document is
	// converted once per top-level conversion, and documents inside embedded documents only
	// while the budget lasts (see embedded_conversions).
	if (nesting >= max_nesting) return L"";

	const std::pair<std::wstring, int> key(odfDocument->get_folder(), type);
	if (conversions)
	{
		std::map<std::pair<std::wstring, int>, std::wstring>::const_iterator done = conversions->results.find(key);
		if (done != conversions->results.end()) return done->second;

		if (embedded_budget_used()) return L"";
		if (nesting > 0) ++conversions->count;
	}
	struct nesting_level
	{
		nesting_level()		{ ++nesting; }
		~nesting_level()	{ --nesting; }
	} level;

	std::wstring href_result;
	std::wstring folderPath		= odfDocument->get_folder();	
    std::wstring objectOutPath	= NSDirectory::CreateDirectoryWithUniqueName(folderPath);
	
	if (objectOutPath.empty()) return L"";

	if (type == 1)
	{
		oox::package::docx_document	outputDocx;
		oox::docx_conversion_context conversionDocxContext ( odfDocument.get());
	   
		conversionDocxContext.set_output_document (&outputDocx);
		//conversionContext.set_font_directory	(fontsPath);
		
		if (odfDocument->docx_convert(conversionDocxContext))
		{	    
			outputDocx.write(objectOutPath);

			href_result = xlink_attlist_.href_.get_value_or(L"Object");
			int pos = href_result.find(L"./");
			if (pos >= 0) href_result = href_result.substr(2);
			
			href_result = L"docx" +  href_result + L".docx";
		}
	}
	if (type == 2)
	{
		oox::package::xlsx_document	outputXlsx;
		oox::xlsx_conversion_context conversionXlsxContext ( odfDocument.get());
	   
		conversionXlsxContext.set_output_document (&outputXlsx);
		//conversionContext.set_font_directory	(fontsPath);
		
		if (odfDocument->xlsx_convert(conversionXlsxContext))
		{	    
			outputXlsx.write(objectOutPath);

			href_result = xlink_attlist_.href_.get_value_or(L"Object");
			int pos = href_result.find(L"./");
			if (pos >= 0) href_result = href_result.substr(2);
			
			href_result = L"xlsx" +  href_result + L".xlsx";
		}
	}
	if (!href_result.empty())
	{
		std::wstring temp_file = folderPath + FILE_SEPARATOR_STR + href_result;

		COfficeUtils oCOfficeUtils(NULL);
		oCOfficeUtils.CompressFileOrDirectory(objectOutPath, temp_file, true);
	}	
    NSDirectory::DeleteDirectory(objectOutPath);

	if (conversions) conversions->results[key] = href_result;
	return href_result;
}
//------------------------------------------------------------------------------------------------------------
// draw:param
//------------------------------------------------------------------------------------------------------------
const wchar_t * draw_param::ns = L"draw";
const wchar_t * draw_param::name = L"param";

void draw_param::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
	CP_APPLY_ATTR(L"draw:name", draw_name_);
	CP_APPLY_ATTR(L"draw:value", draw_value_);
}

void draw_param::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_NOT_APPLICABLE_ELM(); 
}
//------------------------------------------------------------------------------------------------------------
// draw:plugin
//------------------------------------------------------------------------------------------------------------
const wchar_t * draw_plugin::ns = L"draw";
const wchar_t * draw_plugin::name = L"plugin";

void draw_plugin::add_attributes( const xml::attributes_wc_ptr & Attributes )
{
	CP_APPLY_ATTR(L"draw:mime-type", draw_mime_type_);

    xlink_attlist_.add_attributes(Attributes);
}

void draw_plugin::add_child_element( xml::sax * Reader, const std::wstring & Ns, const std::wstring & Name)
{
    CP_CREATE_ELEMENT(content_); 
}

}
}
