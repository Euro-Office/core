/*
 * (c) Copyright Ascensio System SIA 2010-2023
 *
 * This program is a free software product. You can redistribute it and/or
 * modify it under the terms of the GNU Affero General Public License (AGPL)
 * version 3 as published by the Free Software Foundation. In accordance with
 * Section 7(a) of the GNU AGPL its Section 15 shall be amended to the effect
 * that Ascensio System SIA expressly excludes the warranty of non-infringement
 * of any third-party rights.
 *
 * This program is distributed WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR  PURPOSE. For
 * details, see the GNU AGPL at: http://www.gnu.org/licenses/agpl-3.0.html
 *
 * The  interactive user interfaces in modified source and object code versions
 * of the Program must display Appropriate Legal Notices, as required under
 * Section 5 of the GNU AGPL version 3.
 *
 * All the Product's GUI elements, including illustrations and icon sets, as
 * well as technical writing content are licensed under the terms of the
 * Creative Commons Attribution-ShareAlike 4.0 International. See the License
 * terms at http://creativecommons.org/licenses/by-sa/4.0/legalcode
 *
 */

#include "ExtProp.h"

namespace XLS
{
BiffStructurePtr ExtProp::clone()
{
	return BiffStructurePtr(new ExtProp(*this));
}

void ExtProp::load(CFRecord& record)
{
	const size_t start = record.getRdPtr();

	unsigned short t = 0;
	record >> t >> cb;

	extType = (_type)t;

	// cb is the size of the whole structure, including extType and cb
	if (cb < 4 || cb - 4u > record.getDataSize() - record.getRdPtr())
	{
		extType = None; // corrupt size: the data can't be trusted
		return;
	}
	switch(extType)
	{
		case ForeColor:
		case BackColor:
		case TopBorderColor:
		case BottomBorderColor:
		case LeftBorderColor:
		case RightBorderColor:
		case DiagonalBorderColor:
		case TextColor:
		{
			record >> extPropData.color;
		}break;
		case GradientColor:
		{
			record >> extPropData.gradient_fill;
		}break;
		case FontScheme:
		{
			record >> extPropData.font_scheme;
		}break;
		case Indent:
		{
			record >> extPropData.indent_level;
		}break;
		default:
		{
			extType = None;
		}break;
	}

	// Continue right after this structure, whatever was (or wasn't) read above
	const size_t end = start + cb;
	const size_t pos = record.getRdPtr();
	if (pos < end)
	{
		record.skipNunBytes(end - pos);
	}
	else if (pos > end)
	{
		record.RollRdPtrBack(pos - end);
	}
}

void ExtProp::save(CFRecord& record)
{
    unsigned short t = extType;
    record << t << cb;
    auto dataPos = record.getRdPtr();
    switch(extType)
    {
        case ForeColor:
        case BackColor:
        case TopBorderColor:
        case BottomBorderColor:
        case LeftBorderColor:
        case RightBorderColor:
        case DiagonalBorderColor:
        case TextColor:
        {
            record << extPropData.color;
        }break;
        case GradientColor:
        {
            record << extPropData.gradient_fill;
        }break;
        case FontScheme:
        {
            record << extPropData.font_scheme;
        }break;
        case Indent:
        {
            record << extPropData.indent_level;
        }break;
        default:
            break;
    }
    cb = record.getRdPtr() - dataPos;
    record.RollRdPtrBack(cb + 2);
    cb += 4;
    record << cb;
    record.skipNunBytes(cb - 4);
}

} // namespace XLS
