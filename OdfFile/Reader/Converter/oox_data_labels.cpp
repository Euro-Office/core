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
#include <sstream>

#include <xml/simple_xml_writer.h>

#include "oox_data_labels.h"
#include "oox_chart_shape.h"

namespace cpdoccore {
namespace oox {

namespace
{
// ODF chart:label-position -> c:dLblPos. The ODF value is mapped one to one where DrawingML has the same
// position (outside -> outEnd, inside -> inEnd, top -> t, right -> r, ...). DrawingML accepts only some
// positions per chart type, and editors place no label at a position the chart type does not accept, so such a
// value is replaced by the default position of the chart type: outside for clustered bars, center for
// stacked bars, best fit for pies and right for line, scatter, bubble and stock charts.
std::wstring label_position(int odf_position, oox_data_labels::label_position_group group)
{
	std::wstring pos;
	switch (odf_position)
	{
	case 0:		pos = L"bestFit";	break;	// avoid-overlap
	case 1:								// bottom
	case 2:								// bottom-left
	case 3:		pos = L"b";			break;	// bottom-right
	case 4:		pos = L"ctr";		break;	// center
	case 5:		pos = L"inEnd";		break;	// inside
	case 6:		pos = L"l";			break;	// left
	case 7:		pos = L"inBase";	break;	// near-origin
	case 8:		pos = L"outEnd";	break;	// outside
	case 9:		pos = L"r";			break;	// right
	case 10:							// top
	case 11:							// top-left
	case 12:	pos = L"t";			break;	// top-right
	}
	switch (group)
	{
	case oox_data_labels::labelPosBar:
		if (pos == L"ctr" || pos == L"inEnd" || pos == L"outEnd" || pos == L"inBase") return pos;
		return L"outEnd";
	case oox_data_labels::labelPosStackedBar:
		if (pos == L"ctr" || pos == L"inEnd" || pos == L"inBase") return pos;
		return L"ctr";
	case oox_data_labels::labelPosPie:
		if (pos == L"bestFit" || pos == L"ctr" || pos == L"inEnd" || pos == L"outEnd") return pos;
		return L"bestFit";
	case oox_data_labels::labelPosLine:
	default:
		if (pos == L"b" || pos == L"ctr" || pos == L"l" || pos == L"r" || pos == L"t") return pos;
		return L"r";
	}
}
} // namespace

oox_data_labels::oox_data_labels()//labels on values
{
	showBubbleSize_		= false;
	showCatName_		= false;
	showLeaderLines_	= false;
	showLegendKey_		= false;
	showPercent_		= false;
	showSerName_		= false;
	showVal_			= false;
	linkData_			= true;

	position_			= -1; //not set
	positionGroup_		= labelPosLine;
}

void oox_data_labels::set_common_dLbl ( odf_reader::text_format_properties_ptr text_properties)
{
	textPr_ = text_properties;
}

void oox_data_labels::set_general_dLbls_status( bool flag )
{
	set_genereal_dLbls = flag;
}

bool oox_data_labels::get_general_dLbls_status() const
{
	return set_genereal_dLbls;
}

bool oox_data_labels::shows_labels() const
{
	return showVal_ || showPercent_ || showCatName_ || showSerName_ || showBubbleSize_;
}

void oox_data_labels::add_dLbl(int ind, const point_label & label)
{
	dLbls_.insert(std::make_pair(ind, label));
}

// The series labels take the percentage format when they show the percentage without the value, else the value
// format; without a percentage format they keep the value format.
const std::wstring & oox_data_labels::format_code(bool showVal, bool showPercent) const
{
	if (!showVal && showPercent && !percentFormatCode_.empty())
		return percentFormatCode_;
	return valueFormatCode_;
}

// A point label that shows the same kind as the series labels repeats their format. One that shows the other kind
// takes the format of what it shows itself: the percentage format when it shows the percentage without the value,
// else the value format. Without a percentage format such a percentage label writes none, so Excel shows a
// percentage, not the value format applied to the fraction; LibreOffice's XLSX export writes no format either.
const std::wstring & oox_data_labels::point_format_code(const point_label & label) const
{
	const bool bSeriesPercent	= !showVal_ && showPercent_;
	const bool bPointPercent	= !label.showVal.get_value_or(showVal_) && label.showPercent.get_value_or(showPercent_);
	if (bPointPercent == bSeriesPercent)
		return format_code(showVal_, showPercent_);
	return bPointPercent ? percentFormatCode_ : valueFormatCode_;
}

void oox_data_labels::serialize_num_fmt(std::wostream & _Wostream, const std::wstring & formatCode) const
{
	if (formatCode.empty()) return;

	CP_XML_WRITER(_Wostream)
	{
		CP_XML_NODE(L"c:numFmt")
		{
			CP_XML_ATTR(L"formatCode", formatCode);
			CP_XML_ATTR(L"sourceLinked", linkData_);
		}
	}
}

void oox_data_labels::serialize_position(std::wostream & _Wostream) const
{
	if (position_ < 0 || position_ >= 13) return;

	CP_XML_WRITER(_Wostream)
	{
		CP_XML_NODE(L"c:dLblPos")
		{
			CP_XML_ATTR(L"val", label_position(position_, positionGroup_));
		}
	}
}

size_t oox_data_labels::point_label_settings_size(const point_label & label) const
{
	std::wstringstream settings;
	serialize_num_fmt(settings, point_format_code(label));
	serialize_position(settings);
	return settings.str().size();
}

void oox_data_labels::oox_serialize(std::wostream & _Wostream)
{
    CP_XML_WRITER(_Wostream)
    {
		CP_XML_NODE(L"c:dLbls")
        {
			if( set_genereal_dLbls == false )
			{
				set_genereal_dLbls = true;
			}
			serialize_position(CP_XML_STREAM());
			serialize_num_fmt(CP_XML_STREAM(), format_code(showVal_, showPercent_));
			oox_serialize_default_text(CP_XML_STREAM(), textPr_);
	
			for (std::map<int, point_label>::iterator it = dLbls_.begin(); it != dLbls_.end(); ++it)
			{
				CP_XML_NODE(L"c:dLbl")
				{
					CP_XML_NODE(L"c:idx")
					{
						CP_XML_ATTR(L"val", it->first);
					}
					// Excel does not take the number format and position of a point label from the series
					// labels, so every point label writes them, in the order of CT_DLbl: the position of the
					// series and the number format of what the point label shows.
					serialize_num_fmt(CP_XML_STREAM(), point_format_code(it->second));
					oox_serialize_default_text(CP_XML_STREAM(), it->second.text_properties);
					serialize_position(CP_XML_STREAM());

					CP_XML_NODE(L"c:showLegendKey")
					{
						CP_XML_ATTR(L"val", showLegendKey_);
					}
					CP_XML_NODE(L"c:showVal")
					{
						CP_XML_ATTR(L"val", it->second.showVal.get_value_or(showVal_));
					}
					CP_XML_NODE(L"c:showCatName")
					{
						CP_XML_ATTR(L"val", it->second.showCatName.get_value_or(showCatName_));
					}
					CP_XML_NODE(L"c:showSerName")
					{
						CP_XML_ATTR(L"val", showSerName_);
					}
					CP_XML_NODE(L"c:showPercent")
					{
						CP_XML_ATTR(L"val", it->second.showPercent.get_value_or(showPercent_));
					}
					CP_XML_NODE(L"c:showBubbleSize")
					{
						CP_XML_ATTR(L"val", showBubbleSize_);
					}
				}
			}
			CP_XML_NODE(L"c:showLegendKey")
			{
				CP_XML_ATTR(L"val", showLegendKey_);
			}
			CP_XML_NODE(L"c:showVal")
			{
				CP_XML_ATTR(L"val", showVal_);
			}
			CP_XML_NODE(L"c:showCatName")
			{
				CP_XML_ATTR(L"val", showCatName_);
			}
			CP_XML_NODE(L"c:showSerName")
			{
				CP_XML_ATTR(L"val", showSerName_);
			}
			CP_XML_NODE(L"c:showPercent")
			{
				CP_XML_ATTR(L"val", showPercent_);
			}
			CP_XML_NODE(L"c:showBubbleSize")
			{
				CP_XML_ATTR(L"val", showBubbleSize_);
			}
		}

    }
}
}
}
