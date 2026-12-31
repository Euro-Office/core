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

#include "ExtNameParsedFormula.h"
#include "ExtPtgRef3D.h"
#include "ExtPtgArea3D.h"
#include "ExtPtgRefErr3D.h"
#include "ExtPtgAreaErr3D.h"
#include "ExtPtgErr.h"

#include <boost/algorithm/string/predicate.hpp>

namespace XLS
{


ExtNameParsedFormula::ExtNameParsedFormula() :	ParsedFormula(CellRef())
{
}

ExtNameParsedFormula& ExtNameParsedFormula::operator=(const std::wstring& value)
{
	ParsedFormula::operator = (value);
	return *this;
}

namespace
{
// One cell of an RgceLocSmall / RgceAreaSmall: "$C$3" or "C3", column < 256, row < 65536.
bool parseSmallCell(const std::wstring& str, int& row, bool& rowRelative, int& column, bool& colRelative)
{
	size_t pos = 0;
	colRelative = !(pos < str.size() && str[pos] == L'$');
	if (!colRelative) ++pos;
	column = 0;
	size_t letters = 0;
	while (pos < str.size() && ((str[pos] >= L'A' && str[pos] <= L'Z') || (str[pos] >= L'a' && str[pos] <= L'z')))
	{
		column = column * 26 + ((str[pos] >= L'a' ? str[pos] - L'a' : str[pos] - L'A') + 1);
		++pos;
		if (++letters > 2) return false;
	}
	rowRelative = !(pos < str.size() && str[pos] == L'$');
	if (!rowRelative) ++pos;
	row = 0;
	size_t digits = 0;
	while (pos < str.size() && str[pos] >= L'0' && str[pos] <= L'9')
	{
		row = row * 10 + (str[pos] - L'0');
		++pos;
		if (++digits > 5) return false;
	}
	if (letters == 0 || digits == 0 || pos != str.size() || row < 1 || row > 65536 || column > 256)
		return false;
	--row;
	--column;
	return true;
}
}

bool ExtNameParsedFormula::setExternalReference(const std::wstring& formula,
												 const std::vector<std::wstring>& sheetNames)
{
	static const CellRef noBase;

	size_t pos = (!formula.empty() && formula[0] == L'=') ? 1 : 0;
	std::wstring sheet;
	if (pos < formula.size() && formula[pos] == L'\'')
	{
		for (++pos; pos < formula.size(); ++pos)
		{
			if (formula[pos] == L'\'')
			{
				if (pos + 1 < formula.size() && formula[pos + 1] == L'\'')
					++pos;
				else
					break;
			}
			sheet += formula[pos];
		}
		if (pos >= formula.size())
			return false;
		++pos;
	}
	else
	{
		size_t bang = formula.find(L'!', pos);
		if (bang == std::wstring::npos)
			return false;
		sheet = formula.substr(pos, bang - pos);
		pos = bang;
	}
	if (sheet.empty() || pos >= formula.size() || formula[pos] != L'!')
		return false;

	// Sheet names compare without case, as in Excel; a name of another workbook ("[2]Data") matches none.
	size_t itab = 0;
	while (itab < sheetNames.size() && !boost::algorithm::iequals(sheetNames[itab], sheet))
		++itab;
	if (itab >= sheetNames.size() || itab > 0x7FFF)
		return false;

	const std::wstring ref = formula.substr(pos + 1);
	const size_t colon = ref.find(L':');
	PtgPtr ptg;
	if (colon == std::wstring::npos)
	{
		int row = 0, column = 0;
		bool rowRelative = false, colRelative = false;
		if (!parseSmallCell(ref, row, rowRelative, column, colRelative))
			return false;
		auto* ref3d = new ExtPtgRef3D(noBase);
		ptg = PtgPtr(ref3d);
		ref3d->iTabs.itabFirst = ref3d->iTabs.itabLast = static_cast<short>(itab);
		ref3d->loc = RgceLocRel(row, column, rowRelative, colRelative);
	}
	else
	{
		int rowFirst = 0, columnFirst = 0, rowLast = 0, columnLast = 0;
		bool rowFirstRelative = false, colFirstRelative = false, rowLastRelative = false, colLastRelative = false;
		if (!parseSmallCell(ref.substr(0, colon), rowFirst, rowFirstRelative, columnFirst, colFirstRelative)
			|| !parseSmallCell(ref.substr(colon + 1), rowLast, rowLastRelative, columnLast, colLastRelative)
			|| rowLast < rowFirst || columnLast < columnFirst)
			return false;
		auto* area3d = new ExtPtgArea3D(noBase);
		ptg = PtgPtr(area3d);
		area3d->iTabs.itabFirst = area3d->iTabs.itabLast = static_cast<short>(itab);
		area3d->area.rowFirst = rowFirst;
		area3d->area.rowLast = rowLast;
		area3d->area.columnFirst = columnFirst;
		area3d->area.columnLast = columnLast;
		area3d->area.rowFirstRelative = rowFirstRelative;
		area3d->area.rowLastRelative = rowLastRelative;
		area3d->area.columnFirstRelative = colFirstRelative;
		area3d->area.columnLastRelative = colLastRelative;
	}

	rgce.sequence.clear();
	rgce.addPtg(ptg);
	val = ptg;
	return true;
}

BiffStructurePtr ExtNameParsedFormula::clone()
{
	return BiffStructurePtr(new ExtNameParsedFormula(*this));
}

void ExtNameParsedFormula::load(CFRecord& record) // Maybe this class shouldn't be a ParsedFormulas's derived?
{
    _UINT32 cb = 0;
    if (record.getGlobalWorkbookInfo()->Version < 0x0800)
    {
        unsigned short cb_2b = 0;
        record >> cb_2b;
        cb = cb_2b;
    }
    else
    {
        record >> cb;
    }
	if(cb && record.getDataSize() > record.getRdPtr())
	{
		unsigned char extPtg = 0;
		record >> extPtg;
		switch(extPtg)
		{
			case 0x3A:
				val = PtgPtr(new ExtPtgRef3D(CellRef()));
				break;
			case 0x3B:
				val = PtgPtr(new ExtPtgArea3D(CellRef()));
				break;
			case 0x3C:
				val = PtgPtr(new ExtPtgRefErr3D);
				break;
			case 0x3D:
				val = PtgPtr(new ExtPtgAreaErr3D);
				break;
			case 0x1C:
				val = PtgPtr(new ExtPtgErr);
				break;
		}
		val->load(record);
		rgce.addPtg(val);
	}
	if (record.getDataSize() > record.getRdPtr())
	{
		int sz = record.getDataSize() - record.getRdPtr();
		if (sz < 100)
		{
			char *buf = new char[sz];
			memcpy(buf, record.getCurData<char>(), sz);

			record.skipNunBytes(sz);
			delete []buf;
		}
	}
}

void ExtNameParsedFormula::save(CFRecord& record)
{
	if (record.getGlobalWorkbookInfo()->Version < 0x0800)
	{
		_UINT16 size;

		auto saving = [&](BiffStructure& rgceORrgb)
		{
			record << size;

			auto rdPtr = record.getRdPtr();

			rgceORrgb.save(record);

			size = record.getRdPtr() - rdPtr;

			record.RollRdPtrBack(size + 4);
			record << size;
			record.skipNunBytes(size);
		};

		saving(rgce);
	}
	else
	{
		_UINT32 size = 0;

		auto saving = [&](BiffStructure& rgceORrgb)
		{
			record << size;

			auto rdPtr = record.getRdPtr();

			rgceORrgb.save(record);

			size = record.getRdPtr() - rdPtr;

			record.RollRdPtrBack(size + 4);
			record << size;
			record.skipNunBytes(size);
		};

		saving(rgce);
		//saving(rgcb);
	}
}


} // namespace XLS

