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

#include "ExtPtgArea3D.h"
#include "CellRangeRef.h"

namespace XLS
{


ExtPtgArea3D::ExtPtgArea3D(const CellRef& cell_base_ref_init)
:	cell_base_ref(cell_base_ref_init)
{
}


BiffStructurePtr ExtPtgArea3D::clone()
{
	return BiffStructurePtr(new ExtPtgArea3D(*this));
}

void ExtPtgArea3D::load(CFRecord& record)
{
	global_info = record.getGlobalWorkbookInfo();

	record >> iTabs >> area;
	// The rows of an RgceAreaSmall are RwShort, unsigned 16 bit. RgceAreaRel reads them signed (it is shared with the
	// XLS ptgs), which would turn row 32769 and above into negative rows.
	area.rowFirst = static_cast<unsigned short>(area.rowFirst);
	area.rowLast = static_cast<unsigned short>(area.rowLast);
}

void ExtPtgArea3D::save(CFRecord& record)
{
	// extPtg, iTabs (ExtSheetPair), area (RgceAreaSmall: two 2-byte rows, two ColRelShort), as load reads them.
	unsigned char extPtg = 0x3B;
	unsigned short rwFirst = static_cast<unsigned short>(area.rowFirst);
	unsigned short rwLast = static_cast<unsigned short>(area.rowLast);
	unsigned short colFirst = 0;
	unsigned short colLast = 0;
	SETBITS(colFirst, 0, 13, area.columnFirst);
	SETBIT(colFirst, 14, area.columnFirstRelative);
	SETBIT(colFirst, 15, area.rowFirstRelative);
	SETBITS(colLast, 0, 13, area.columnLast);
	SETBIT(colLast, 14, area.columnLastRelative);
	SETBIT(colLast, 15, area.rowLastRelative);

	record << extPtg << iTabs.itabFirst << iTabs.itabLast << rwFirst << rwLast << colFirst << colLast;
}


void ExtPtgArea3D::assemble(AssemblerStack& ptg_stack, PtgQueue& extra_data, bool full_ref)
{
	std::wstring strRange;

	std::wstring range_ref;
	if (global_info->Version < 0x0800)
		range_ref = area.toString();
	else
		range_ref = area.toString(true, true);
	
	if(-1 == iTabs.itabFirst)
	{
		strRange = L"#REF";
	}
	else if (static_cast<size_t>(iTabs.itabFirst) < global_info->external_sheets_info.size())
	{
		strRange = XMLSTUFF::name2sheet_name(global_info->external_sheets_info[iTabs.itabFirst], L"");
		if (iTabs.itabFirst != iTabs.itabLast && static_cast<size_t>(iTabs.itabLast) < global_info->external_sheets_info.size() )
		{
			strRange += XMLSTUFF::name2sheet_name(global_info->external_sheets_info[iTabs.itabLast], L"");
		}
	}
	if (!strRange.empty()) strRange += L"!";

	ptg_stack.push(strRange + range_ref);		

}




} // namespace XLS

