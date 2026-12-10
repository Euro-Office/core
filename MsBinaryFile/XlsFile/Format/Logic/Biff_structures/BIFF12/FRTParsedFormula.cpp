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

#include "FRTParsedFormula.h"

using namespace XLS;

namespace XLSB
{

FRTParsedFormula::FRTParsedFormula() :	ParsedFormula(CellRef())
{
}

FRTParsedFormula& FRTParsedFormula::operator=(const std::wstring& value)
{
	ParsedFormula::operator = (value);
	return *this;
}

BiffStructurePtr FRTParsedFormula::clone()
{
    return BiffStructurePtr(new FRTParsedFormula(*this));
}

void FRTParsedFormula::load(XLS::CFRecord& record)
{   
    _UINT32 cce = 0;
	_UINT32 cb = 0;

    record >> cce;
    record >> cb;

    rgce.load(record, cce);

    // Not a revision record: a defined name or sheet reference has no extra data here.
    const size_t start = record.getRdPtr();
    if (cb > 0)
    {
        rgcb.load(record, rgce.getPtgs(), false);
    }

    // The fields after the formula start cb bytes on, whatever the tokens above read.
    const size_t read = record.getRdPtr() - start;
    if (read < cb)
    {
        record.skipNunBytes(cb - read);
    }
    else if (read > cb)
    {
        record.RollRdPtrBack(read - cb);
    }
}

void FRTParsedFormula::save(XLS::CFRecord& record)
{
	_UINT32 cce = 0;
	_UINT32 cb = 0;

	record << cce;
	record << cb;

	auto rdPtr = record.getRdPtr();

	rgce.save(record);

	cce = record.getRdPtr() - rdPtr;

	// Array constants of the tokens above.
	rdPtr = record.getRdPtr();
	rgcb.save(record);
	cb = record.getRdPtr() - rdPtr;

	record.RollRdPtrBack(cce + cb + 8);
	record << cce;
	record << cb;
	record.skipNunBytes(cce + cb);
    this->cce = cce;

}

} // namespace XLS

