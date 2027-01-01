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

#include <algorithm>
#include <sstream>

#include <boost/algorithm/string.hpp>
#include <boost/ref.hpp>

#include <xml/simple_xml_writer.h>

#include "xlsx_utils.h"

#include "oox_chart_series.h"
#include "oox_chart_shape.h"

#include "../Format/style_text_properties.h"
#include "../Format/style_graphic_properties.h"
#include "../Format/style_chart_properties.h"

#include "../../Formulas/formulasconvert.h"


namespace cpdoccore {
namespace oox {

namespace
{
// A series has no more points than a sheet column has rows.
const size_t c_nMaxSeriesPoints = 1048576;

// Number of cells of one area such as "Sheet1!$B$2:$B$40", 0 when it is not an area of whole
// cells (a whole column or row, a name).
size_t area_cell_count(const std::wstring& area_ref)
{
	const size_t sheet_end = area_ref.rfind(L'!');
	const std::wstring area = (std::wstring::npos == sheet_end) ? area_ref : area_ref.substr(sheet_end + 1);

	if (area.empty() || std::wstring::npos != area.find_first_of(L"'\"()"))
		return 0;

	const size_t colon = area.find(L':');
	const std::wstring ref_1 = area.substr(0, colon);
	const std::wstring ref_2 = (std::wstring::npos == colon) ? ref_1 : area.substr(colon + 1);

	if (std::wstring::npos == ref_1.find_first_of(L"0123456789") || std::wstring::npos == ref_2.find_first_of(L"0123456789"))
		return 0;

	size_t col_1 = 0, row_1 = 0, col_2 = 0, row_2 = 0;
	if (false == getCellAddressInv(ref_1, col_1, row_1) || false == getCellAddressInv(ref_2, col_2, row_2))
		return 0;

	const size_t cols = (col_1 > col_2 ? col_1 - col_2 : col_2 - col_1) + 1;
	const size_t rows = (row_1 > row_2 ? row_1 - row_2 : row_2 - row_1) + 1;
	return cols * rows;
}

// Number of cells of a reference: the sum over its areas ("Sheet1!$B$2:$B$3,Sheet1!$D$2:$D$5";
// a comma inside a quoted sheet name does not separate areas). 0 when an area cannot be counted.
size_t reference_cell_count(const std::wstring& formula)
{
	size_t nCells = 0;
	size_t area_begin = 0;
	bool bQuoted = false;
	for (size_t i = 0; i <= formula.size(); i++)
	{
		if (i < formula.size())
		{
			if (L'\'' == formula[i]) bQuoted = !bQuoted;
			if (bQuoted || (L',' != formula[i] && L';' != formula[i])) continue;
		}
		else if (bQuoted)
		{
			// A quote that is never closed: the areas cannot be told apart.
			return 0;
		}
		const size_t nArea = area_cell_count(formula.substr(area_begin, i - area_begin));
		if (0 == nArea) return 0;

		nCells = (std::min)(nCells + (std::min)(nArea, c_nMaxSeriesPoints), c_nMaxSeriesPoints);
		area_begin = i + 1;
	}
	return nCells;
}

// How many points the series can have: the longest value cache or referenced range (all its areas) of its values
// (categories, values, x, y, bubble sizes). The cache can be shorter than the series, so it does not end it.
// A reference that cannot be counted, or a series without values and references, allows the sheet maximum.
size_t series_point_limit(const _oox_chart_values (&values)[5])
{
	size_t nLimit = 0;
	for (int i = 0; i < 5; i++)
	{
		if (!values[i].present) continue;

		nLimit = (std::max)(nLimit, (size_t)(std::max)(values[i].numRef_.num_cache_count, values[i].strRef_.str_cache_count));

		for (const std::wstring* formula : {&values[i].numRef_.formula, &values[i].strRef_.formula})
		{
			if (formula->empty()) continue;

			const size_t nCells = reference_cell_count(*formula);
			if (0 == nCells) return c_nMaxSeriesPoints;

			nLimit = (std::max)(nLimit, nCells);
		}
	}
	return (0 == nLimit) ? c_nMaxSeriesPoints : (std::min)(nLimit, c_nMaxSeriesPoints);
}

// The label flags a data point style sets itself (chart:data-label-number, chart:data-label-text);
// false when it sets none.
bool point_label_flags(odf_reader::chart_format_properties_ptr & properties, oox_data_labels::point_label & label)
{
	_CP_OPT(int) nNumber;
	_CP_OPT(bool) bText;
	odf_reader::GetProperty(properties, L"data-label-number", nNumber);
	odf_reader::GetProperty(properties, L"data-label-text", bText);

	if (nNumber)
	{
		// 0 none, 1 value, 2 percentage, 3 value-and-percentage
		label.showVal		= (*nNumber == 1 || *nNumber == 3);
		label.showPercent	= (*nNumber == 2 || *nNumber == 3);
	}
	if (bText)
		label.showCatName = *bText;

	return nNumber || bText;
}

// The text properties of a data point when they set something: an empty <style:text-properties/> (the ODS export
// writes one for every data point) writes the same c:txPr as no properties at all, so a label with it would only
// repeat the series labels.
odf_reader::text_format_properties_ptr point_text_properties(const odf_reader::text_format_properties_ptr & properties)
{
	if (!properties) return properties;

	std::wstringstream point, empty;
	oox_serialize_default_text(point, properties);
	oox_serialize_default_text(empty, boost::make_shared<odf_reader::text_format_properties>());
	return point.str() == empty.str() ? odf_reader::text_format_properties_ptr() : properties;
}

// One styled data point as c:dPt: its index, its fill and its marker. Its label is written with the series labels.
void serialize_styled_point(std::wostream & _Wostream, odf_reader::chart::series::point & point, size_t index)
{
	CP_XML_WRITER(_Wostream)
	{
		CP_XML_NODE(L"c:dPt")
		{
			CP_XML_NODE(L"c:idx")
			{
				CP_XML_ATTR(L"val", index);
			}
			if (point.graphic_properties_ && point.fill_.type >= 0)
			{
				odf_reader::graphic_format_properties_ptr empty;
				oox_chart_shape shape;
				shape.set(empty, point.fill_);
				shape.oox_serialize(CP_XML_STREAM());
			}
			_CP_OPT(int) intVal;
			odf_reader::GetProperty(point.properties_, L"symbol-type", intVal);   //    noneSymbol,    autoSymbol,     namedSymbol

			if (intVal)
			{
				int symbol = intVal.get();
				if (symbol == 2)
				{
					odf_reader::GetProperty(point.properties_, L"symbol-name", intVal);   //    squares, stars...

					if (intVal)	symbol = intVal.get();
					else		symbol = 0;//turn it off
				}
				CP_XML_NODE(L"c:marker")
				{
					CP_XML_NODE(L"c:symbol")
					{
						switch (symbol)
						{
						case 11:	CP_XML_ATTR(L"val", L"star"); break;
						case 10:	CP_XML_ATTR(L"val", L"circle"); break;
						case 15:	CP_XML_ATTR(L"val", L"dash"); break;
						case 3:		CP_XML_ATTR(L"val", L"diamond"); break;
						case 14:	CP_XML_ATTR(L"val", L"dot"); break;
						case 8:		CP_XML_ATTR(L"val", L"picture"); break;
						case 13:	CP_XML_ATTR(L"val", L"plus"); break;
						case 2:		CP_XML_ATTR(L"val", L"square"); break;
						case 9:		CP_XML_ATTR(L"val", L"triangle"); break;
						case 12:	CP_XML_ATTR(L"val", L"x"); break;
						case 0:	//none
						case 1:	//auto
						default:
							CP_XML_ATTR(L"val", L"none");
						}
					}
					if (symbol > 0)
					{
						oox_chart_shape shape;

						shape.set(point.graphic_properties_, point.fill_);
						shape.oox_serialize(CP_XML_STREAM());
					}
				}
			}
		}
	}
}
} // namespace

oox_chart_series::oox_chart_series()
{
	values_[0].type	= L"c:cat";//labels
	values_[1].type	= L"c:val";
	values_[2].type	= L"c:xVal";
	values_[3].type	= L"c:yVal";
	values_[4].type	= L"c:bubbleSize";//instead of the x axis!!!!

	iSymbolMarkerType_		= 0;
	bCacheOnly_				= false;
	labelPosEnabled_		= true;
	labelPosGroup_			= oox_data_labels::labelPosLine;
	is3D_					= false;
	styledPointBudget_		= nullptr;
	labelLinkData_			= false;
}
void oox_chart_series::setName(const std::wstring &value)
{
	name_ = value;
}
void oox_chart_series::setLabels(const std::wstring &formula, std::vector<std::wstring> & cash)
{
	formulasconvert::odf2oox_converter converter;

	label_.present	= true;
	label_.formula = converter.convert_chart_distance(formula);
	label_.str_cache = cash;
}
void oox_chart_series::setFormula(int ind, const std::wstring &value, const std::wstring & formatCode, bool link_to_source)
{
	formulasconvert::odf2oox_converter converter;

	if (ind == 0)
	{
		values_[ind].strRef_.formula	= converter.convert_chart_distance(value);
		values_[ind].strRef_.present	= true;
		values_[ind].present			= true;
	}
	else
	{
		values_[ind].numRef_.formula		= converter.convert_chart_distance(value);
		values_[ind].numRef_.present		= true;
		values_[ind].numRef_.formatCode		= formatCode;
		values_[ind].numRef_.link_to_source	= link_to_source;
		values_[ind].present				= true;
	}
}

void oox_chart_series::set_cache_only (bool val)
{
	bCacheOnly_ = val;
}

void oox_chart_series::parse_properties()
{
	_CP_OPT(int)			intVal;
	_CP_OPT(bool)			boolVal;
	_CP_OPT(std::wstring)	strVal;
	odf_reader::GetProperty(content_.properties_, L"symbol-type", intVal);   //    noneSymbol,    autoSymbol,     namedSymbol

	if (intVal)
	{
		iSymbolMarkerType_ = intVal.get() ;
		if (iSymbolMarkerType_ == 2)
		{
			odf_reader::GetProperty(content_.properties_, L"symbol-name", intVal);   //    squares, stars...
			
			if (intVal)	iSymbolMarkerType_	= intVal.get() ;
			else		iSymbolMarkerType_	= 0;//turn it off
		}
	}
	//odf_reader::GetProperty(content_.properties_, L"data-label-symbol", boolVal);
	//if (boolVal)
	//{
	//	if (!data_labels) data_labels_ = oox_data_labels();
	//	//data_labels_->
	//}
	odf_reader::GetProperty(content_.properties_, L"data-label-text", boolVal);
	if (boolVal)
	{
		if (!data_labels_) data_labels_ = oox_data_labels();
		
		data_labels_->set_showCatName(*boolVal); 
	}
	_CP_OPT(std::wstring) strNumFormat, strPercentFormat;
	_CP_OPT(bool) bLinkData;
	_CP_OPT(int) nTypeFormat;

	odf_reader::GetProperty(content_.properties_, L"num_format", strNumFormat);
	odf_reader::GetProperty(content_.properties_, L"percentage_num_format", strPercentFormat);
	odf_reader::GetProperty(content_.properties_, L"data-label-number", nTypeFormat);
	odf_reader::GetProperty(content_.properties_, L"link-data-style-to-source", bLinkData);

	std::wstring formatCode = strNumFormat.get_value_or(L"");
	if (nTypeFormat)
	{
		if (!data_labels_)	data_labels_ = oox_data_labels();
		
		if (*nTypeFormat == 1)	data_labels_->set_showVal(true); 
		if (*nTypeFormat == 3)
		{
			data_labels_->set_showVal(true);
			data_labels_->set_showPercent(true);
		}
		if (*nTypeFormat == 2)
		{
			data_labels_->set_showPercent(true); 		
			if (strPercentFormat)
				formatCode = *strPercentFormat;
		}
	}
	odf_reader::GetProperty(content_.properties_, L"label-position", intVal);
	if (intVal && labelPosEnabled_)
	{
		if (!data_labels_)	data_labels_ = oox_data_labels();
		
		data_labels_->set_position(*intVal, labelPosGroup_);
	}
	// The series labels write the format of what they show; point labels that show the other kind take the other
	// format, so the labels keep both.
	labelValueFormatCode_	= strNumFormat.get_value_or(L"");
	labelPercentFormatCode_	= strPercentFormat.get_value_or(L"");
	labelLinkData_			= bLinkData.get_value_or(false);
	if (false == formatCode.empty() && !data_labels_)
		data_labels_ = oox_data_labels();
	if (data_labels_)
		data_labels_->set_formatCodes(labelValueFormatCode_, labelPercentFormatCode_, labelLinkData_);
}

oox_data_labels oox_chart_series::new_data_labels() const
{
	oox_data_labels labels;
	labels.set_formatCodes(labelValueFormatCode_, labelPercentFormatCode_, labelLinkData_);
	return labels;
}

void oox_chart_series::setValues(int ind, std::vector<std::wstring> & values)
{
	values_[ind].present = true;

	if (ind == 0)
	{
		values_[ind].strRef_.present = true;
	}
	else
	{
		values_[ind].numRef_.present = true;
	}

	for (size_t i = 0; i < values.size(); i++)
	{
		boost::algorithm::trim(values[i]);
		if (ind == 0)
		{
			values_[ind].strRef_.str_cache.push_back(values[i]);
			values_[ind].strRef_.str_cache_count++;
		}
		else
		{
			values_[ind].numRef_.num_cache.push_back(values[i]);
			values_[ind].numRef_.num_cache_count++;
		}
	}
}
void oox_chart_series::oox_serialize_marker(std::wostream & _Wostream)
{
	CP_XML_WRITER(_Wostream)
	{
		CP_XML_NODE(L"c:marker")
		{
			CP_XML_NODE(L"c:symbol")
			{
				switch (iSymbolMarkerType_)
				{
				case 11:	CP_XML_ATTR(L"val", L"star"); break;
				case 10:	CP_XML_ATTR(L"val", L"circle"); break;
				case 15:	CP_XML_ATTR(L"val", L"dash"); break;
				case 3:		CP_XML_ATTR(L"val", L"diamond"); break;
				case 14:	CP_XML_ATTR(L"val", L"dot"); break;
				case 8:		CP_XML_ATTR(L"val", L"picture"); break;
				case 13:	CP_XML_ATTR(L"val", L"plus"); break;
				case 2:		CP_XML_ATTR(L"val", L"square"); break;
				case 9:		CP_XML_ATTR(L"val", L"triangle"); break;
				case 12:	CP_XML_ATTR(L"val", L"x"); break;
				case 0:	//none
				case 1:	//auto
				default:
					CP_XML_ATTR(L"val", L"none");			
				}
			}
			if (iSymbolMarkerType_ > 0)
			{
				oox_chart_shape shape;
				
				shape.set(content_.graphic_properties_, content_.fill_);
				shape.oox_serialize(_Wostream);
			}
		}
	}
}
void oox_chart_series::oox_serialize_common(std::wostream & _Wostream)
{
	parse_properties();

	oox_chart_shape shape;
	
	CP_XML_WRITER(_Wostream)
    {
		CP_XML_NODE(L"c:idx")
		{
			CP_XML_ATTR(L"val", id_);
		}
		CP_XML_NODE(L"c:order")
		{
			CP_XML_ATTR(L"val", id_);

		}

		if (label_.present)
		{
			CP_XML_NODE(L"c:tx")
			{
				if (false == label_.formula.empty())
				{
					CP_XML_NODE(L"c:strRef")
					{
						CP_XML_NODE(L"c:f")
						{
							CP_XML_STREAM() << XmlUtils::EncodeXmlString(label_.formula);
						}
						if (false == label_.str_cache.empty())
						{
							CP_XML_NODE(L"c:strCache")
							{
								CP_XML_NODE(L"c:ptCount")
								{
									CP_XML_ATTR(L"val", label_.str_cache.size());
								}
								for (size_t i = 0; i < label_.str_cache.size(); i++)
								{
									CP_XML_NODE(L"c:pt")
									{
										CP_XML_ATTR(L"idx", i);
										CP_XML_NODE(L"c:v")
										{
											CP_XML_STREAM() << XmlUtils::EncodeXmlString(label_.str_cache[i]);
										}
									}
								}
							}
						}
					}
				}
				else if (false == label_.str_cache.empty())
				{
					CP_XML_NODE(L"c:v")
					{
						CP_XML_STREAM() << XmlUtils::EncodeXmlString(label_.str_cache[0]);
					}
				}

			}
		}
		shape.set(content_.graphic_properties_, content_.fill_);
		shape.oox_serialize(_Wostream);

		for (int i = 0; i < 5; i++)
		{
			if (values_[i].present)
			{
				if (bCacheOnly_)
				{
					if (values_[i].numRef_.present && values_[i].numRef_.num_cache_count == 0)
					{
						continue;
					}
					if (values_[i].strRef_.present && values_[i].strRef_.str_cache_count == 0 )
					{
						continue;
					}
				}			
				CP_XML_NODE(values_[i].type)
				{

					if (values_[i].numRef_.present && false == values_[i].numRef_.formula.empty())
					{
						CP_XML_NODE(L"c:numRef")
						{
							CP_XML_NODE(L"c:f")
							{
								CP_XML_STREAM() << XmlUtils::EncodeXmlString(values_[i].numRef_.formula);
							}
						
							if (values_[i].numRef_.num_cache_count > 0)
							{
								CP_XML_NODE(L"c:numCache")
								{
									CP_XML_NODE(L"c:formatCode")
									{
										CP_XML_CONTENT(values_[i].numRef_.formatCode);
									}
									CP_XML_NODE(L"c:ptCount")
									{
										CP_XML_ATTR(L"val", values_[i].numRef_.num_cache_count);
									}
									for (size_t j = 0; j < values_[i].numRef_.num_cache.size(); j++)
									{				
										std::wstring & v = values_[i].numRef_.num_cache[j];

										if (v == L"NaN") continue; 
										CP_XML_NODE(L"c:pt")
										{
											CP_XML_ATTR(L"idx", j);
											double val = 0;

											if (oox::IsNumber(v))
											{
												try { val = boost::lexical_cast<double>(v);}
												catch(...){}
											}
											CP_XML_NODE(L"c:v")
											{
												CP_XML_CONTENT(val);
											}
										}
									}
								}
							}
						}
					}
					else if (values_[i].numRef_.num_cache_count > 0)
					{
						CP_XML_NODE(L"c:numLit")
						{
							CP_XML_NODE(L"c:formatCode")
							{
								CP_XML_CONTENT(values_[i].numRef_.formatCode);
							}
							CP_XML_NODE(L"c:ptCount")
							{
								CP_XML_ATTR(L"val", values_[i].numRef_.num_cache_count);
							}

							for (size_t j = 0; j < values_[i].numRef_.num_cache.size(); j++)
							{				
								std::wstring & v = values_[i].numRef_.num_cache[j];
								
								if (v == L"NaN") continue; 
								CP_XML_NODE(L"c:pt")
								{
									CP_XML_ATTR(L"idx", j);
									double val = 0;

									if (oox::IsNumber(v))
									{			
										try { val = boost::lexical_cast<double>(v);}
										catch(...){}
									}
									CP_XML_NODE(L"c:v")
									{
										CP_XML_CONTENT(val);
									}
								}
							}
						}
					}
					else if (values_[i].strRef_.present && false == values_[i].strRef_.formula.empty())
					{
						CP_XML_NODE(L"c:strRef")
						{
							CP_XML_NODE(L"c:f")
							{
								CP_XML_STREAM() << XmlUtils::EncodeXmlString(values_[i].strRef_.formula);
							}
							if (false == values_[i].strRef_.str_cache.empty())
							{
								CP_XML_NODE(L"c:strCache")
								{
									CP_XML_NODE(L"c:ptCount")
									{
										CP_XML_ATTR(L"val", values_[i].strRef_.str_cache_count);
									}
									for (size_t j = 0; j < values_[i].strRef_.str_cache.size(); j++)
									{
										std::wstring & v = values_[i].strRef_.str_cache[j];

										CP_XML_NODE(L"c:pt")
										{
											CP_XML_ATTR(L"idx", j);
											CP_XML_NODE(L"c:v")
											{
												CP_XML_STREAM() << XmlUtils::EncodeXmlString(v);
											}
										}
									}
								}
							}
						}
					}
					else if (values_[i].strRef_.str_cache_count > 0)
					{
						CP_XML_NODE(L"c:strLit")
						{
							CP_XML_NODE(L"c:ptCount")
							{
								CP_XML_ATTR(L"val", values_[i].strRef_.str_cache_count);
							}
							for (size_t j = 0; j < values_[i].strRef_.str_cache.size(); j++)
							{								
								std::wstring & v = values_[i].strRef_.str_cache[j];
								CP_XML_NODE(L"c:pt")
								{
									CP_XML_ATTR(L"idx", j);
									CP_XML_NODE(L"c:v")
									{
										CP_XML_STREAM() << XmlUtils::EncodeXmlString(v);
									}
								}
							}
						}
					}
				}
			}
		}		
		if (content_.regression_curve_.properties_)
		{
			std::wstring typeTrendline= L"log"; //"exp" | "linear" | "log" | "movingAvg" | "poly" | "power"
            
			_oox_fill oox_fill;
            shape.set(content_.regression_curve_.graphic_properties_, oox_fill);
			
			_CP_OPT(int) iType;
			odf_reader::GetProperty(content_.regression_curve_.properties_, L"regression-type", iType);   //     none, linear, logarithmic, exponential, power
			
			if (iType)
			{
				switch(iType.get())
				{
					case 1: typeTrendline= L"linear";break;
					case 3: typeTrendline= L"exp";break;
					case 4: typeTrendline= L"power";break;
				}
			}

			CP_XML_NODE(L"c:trendline")
			{
				CP_XML_NODE(L"c:trendlineType")
				{
					CP_XML_ATTR(L"val", typeTrendline);
				}
				CP_XML_NODE(L"c:dispEq")
				{
					CP_XML_ATTR(L"val",content_.regression_curve_.bEquation);
				}

				CP_XML_NODE(L"c:dispRSqr")
				{
					CP_XML_ATTR(L"val",content_.regression_curve_.bREquation);
				}
				if (content_.regression_curve_.equation_properties_.graphic_properties_)
				{
					CP_XML_NODE(L"c:trendlineLbl")
					{
						shape.set(content_.regression_curve_.equation_properties_.graphic_properties_, content_.regression_curve_.equation_properties_.fill_);
						shape.oox_serialize(CP_XML_STREAM());
					}
				}		

                _oox_fill oox_fill;
                shape.set( content_.regression_curve_.graphic_properties_, oox_fill);
				shape.oox_serialize(CP_XML_STREAM());
			}
		}
		if (!content_.text_properties_)
		{
			if (!data_labels_) data_labels_ = new_data_labels();

			data_labels_->set_common_dLbl(content_.text_properties_);
		}

		bool bEmpty_dPt = true;
		for (size_t i = 0 ; i < content_.points_.size(); i++)
		{
			if (content_.points_[i].bEnabled)
			{
				bEmpty_dPt = false;
				break;
			}
		}

		// chart:repeated may count past the end of the series; points beyond its last value are not written.
		const size_t nPointLimit = bEmpty_dPt ? 0 : series_point_limit(values_);

		// The whole chart writes at most c_nMaxChartStyledPoints styled points and c_nMaxChartStyledPointText
		// characters for them; once either is spent, the points after that look like the rest of their series.
		oox_styled_point_budget ownBudget;
		oox_styled_point_budget & budget = styledPointBudget_ ? *styledPointBudget_ : ownBudget;

		size_t indPoint = 0;
		for (size_t i = 0 ; !bEmpty_dPt && i < content_.points_.size() && indPoint < nPointLimit && budget.points > 0; i++)
		{
			if (false == content_.points_[i].bEnabled)
			{
				// Points without a style of their own look like the rest of the series: there is nothing to
				// write for them, only their indices are skipped.
				indPoint += content_.points_[i].repeated_;
				continue;
			}
			const size_t nWanted = (std::min)((size_t)content_.points_[i].repeated_, nPointLimit - indPoint);
			if (0 == nWanted)
				continue;
			// Every point of the run writes as much as its first one (only the index grows): its c:dPt, and the
			// c:txPr of its label if it gets one.
			oox_data_labels::point_label runLabel;
			runLabel.text_properties = point_text_properties(content_.points_[i].text_properties_);
			bool bLabel = point_label_flags(content_.points_[i].properties_, runLabel);
			// A point whose style sets no label flags but has text properties keeps its label font when the series
			// shows labels: it gets a label of its own that takes every flag from the series.
			if (!bLabel && runLabel.text_properties && data_labels_ && data_labels_->shows_labels())
				bLabel = true;
			size_t nPointText = 0;
			{
				std::wstringstream pointText;
				serialize_styled_point(pointText, content_.points_[i], indPoint);
				if (bLabel)
				{
					oox_serialize_default_text(pointText, runLabel.text_properties);
					// Labels created for this point (below) get the formats too.
					if (data_labels_)
						nPointText += data_labels_->point_label_settings_size(runLabel);
					else
						nPointText += new_data_labels().point_label_settings_size(runLabel);
				}
				nPointText += pointText.str().size();
			}
			size_t nRun = (std::min)(nWanted, budget.points);
			if (nPointText > 0)
				nRun = (std::min)(nRun, budget.text / nPointText);
			budget.points -= nRun;
			budget.text -= nRun * nPointText;
			if (nRun < nWanted)
				budget.points = 0;	// a budget is spent: no more styled points in this chart
			for (size_t j = 0 ; j < nRun; j++, indPoint++)
			{
				serialize_styled_point(_Wostream, content_.points_[i], indPoint);

				// A point that sets its own label flags gets a label of its own, also when its style has text
				// properties; the flags it does not set are taken from the series. So does a point with text
				// properties on a series that shows labels. A point that only has its own colour gets none: its
				// label would repeat the series flags.
				if (bLabel)
				{
					if (!data_labels_) data_labels_ = new_data_labels();

					data_labels_->add_dLbl((int)indPoint, runLabel);
				}
			}
		}
		
		if (data_labels_)
		{
			data_labels_->oox_serialize(_Wostream);
		}

	}
}
	//backward (Backward) §21.2.2.12
	//dispEq (Display Equation) §21.2.2.43
	//dispRSqr (Display R Squared Value) §21.2.2.44
	//extLst (Chart Extensibility) §21.2.2.64
	//forward (Forward) §21.2.2.73
	//intercept (Intercept) §21.2.2.85
	//name (Trendline Name) §21.2.2.116
	//order (Polynomial Trendline Order) §21.2.2.129
	//period (Period) §21.2.2.135
	//trendlineLbl (Trendline Label) §21.2.2.212
	//trendlineType (Trendline Type)

///////////////////////////////////////////////////////////////////////////////////////////////////////////////

_CP_PTR(oox_chart_series) oox_bar_series::create()
{
    return boost::make_shared<oox_bar_series>();
}
void oox_bar_series::oox_serialize(std::wostream & _Wostream)
{
    CP_XML_WRITER(_Wostream)
    {
		CP_XML_NODE(L"c:ser")
		{
			oox_serialize_common(CP_XML_STREAM());
			
			if (is3D_)
			{
				CP_XML_NODE(L"c:shape")
				{
					switch (iSolidType.get_value_or(0))
					{
					case 1: CP_XML_ATTR(L"val", L"cylinder"); break;
					case 2: CP_XML_ATTR(L"val", L"cone"); break;
					case 3: CP_XML_ATTR(L"val", L"pyramid"); break;
					case 0:
					default: CP_XML_ATTR(L"val", L"box"); break;
					}
				}
			}
		}
	}
}
void oox_bar_series::set_properties(odf_reader::chart_format_properties_ptr & prop)
{
	oox_chart_series::set_properties(prop);

	odf_reader::GetProperty(prop, L"solid-type", iSolidType);
}
///////////////////////////////////////////////////////////////////////////////////////////////////////////////

_CP_PTR(oox_chart_series) oox_line_series::create()
{
    return boost::make_shared<oox_line_series>();
}

void oox_line_series::oox_serialize(std::wostream & _Wostream)
{
    CP_XML_WRITER(_Wostream)
    {
		CP_XML_NODE(L"c:ser")
		{
			oox_serialize_common(CP_XML_STREAM());

			oox_serialize_marker(CP_XML_STREAM());
		}
	}
}
///////////////////////////////////////////////////////////////////////////////////////////////////////////////

_CP_PTR(oox_chart_series) oox_pie_series::create()
{
    return boost::make_shared<oox_pie_series>();
}
void oox_pie_series::oox_serialize(std::wostream & _Wostream)
{
	content_.fill_.clear();		//auto color selection

	CP_XML_WRITER(_Wostream)
    {
		CP_XML_NODE(L"c:ser")
		{
			oox_serialize_common(CP_XML_STREAM());

			_CP_OPT(int) iVal;
			odf_reader::GetProperty(content_.properties_, L"pie-offset", iVal); 
			
			if (iVal)
			{
				CP_XML_NODE(L"c:explosion")
				{
					CP_XML_ATTR(L"val", *iVal);			
				}
			}
			
		}
	}
}
///////////////////////////////////////////////////////////////////////////////////////////////////////////////

_CP_PTR(oox_chart_series) oox_scatter_series::create()
{
    return boost::make_shared<oox_scatter_series>();
}
void oox_scatter_series::oox_serialize(std::wostream & _Wostream)
{
    CP_XML_WRITER(_Wostream)
    {
		CP_XML_NODE(L"c:ser")
		{
			oox_serialize_common(CP_XML_STREAM());
			
			oox_serialize_marker(CP_XML_STREAM());
		}
	}
}
///////////////////////////////////////////////////////////////////////////////////////////////////////////////

_CP_PTR(oox_chart_series) oox_bubble_series::create()
{
    return boost::make_shared<oox_bubble_series>();
}
void oox_bubble_series::oox_serialize(std::wostream & _Wostream)
{
    CP_XML_WRITER(_Wostream)
    {
		CP_XML_NODE(L"c:ser")
		{
			//CP_XML_NODE(L"c:invertIfNegative")
			//{
			//	CP_XML_ATTR(L"val", 0);//from 0 to 300
			//}
			oox_serialize_common(CP_XML_STREAM());
			
			//CP_XML_NODE(L"c:bubbleSize")
			//{
			//	for (int i=0;i<3;i++)
			//	{
			//		if (values_[i].present && values_[i].numRef_.present)
			//		{
			//			CP_XML_NODE(L"c:numRef")
			//			{
			//				CP_XML_NODE(L"c:f")
			//				{
			//					CP_XML_CONTENT(values_[i].numRef_.formula);
			//				}
			//			}
			//		}
			//	}
			//}
			//CP_XML_NODE(L"c:bubble3D")
			//{
			//	CP_XML_ATTR(L"val", 0);
			//}
		}
	}
}
///////////////////////////////////////////////////////////////////////////////////////////////////////////////

_CP_PTR(oox_chart_series) oox_area_series::create()
{
    return boost::make_shared<oox_area_series>();
}

void oox_area_series::oox_serialize(std::wostream & _Wostream)
{
    CP_XML_WRITER(_Wostream)
    {
		CP_XML_NODE(L"c:ser")
		{
			oox_serialize_common(CP_XML_STREAM());

		}
	}
}
///////////////////////////////////////////////////////////////////////////////////////////////////////////////

_CP_PTR(oox_chart_series) oox_radar_series::create()
{
    return boost::make_shared<oox_radar_series>();
}
void oox_radar_series::oox_serialize(std::wostream & _Wostream)
{
    CP_XML_WRITER(_Wostream)
    {
		CP_XML_NODE(L"c:ser")
		{
			oox_serialize_common(CP_XML_STREAM());

			oox_serialize_marker(CP_XML_STREAM());
		}
	}
}
////////////////////////////////////////////////////////////////////////////////////////////////////////
}
}
