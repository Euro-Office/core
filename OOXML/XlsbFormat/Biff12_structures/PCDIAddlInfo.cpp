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

#include "PCDIAddlInfo.h"

using namespace XLS;

namespace XLSB
{

    PCDIAddlInfo::PCDIAddlInfo()
    {
    }

    PCDIAddlInfo::PCDIAddlInfo(XLS::CFRecord& record)
    {
        PCDIAddlInfo::load(record);
    }

    PCDIAddlInfo::~PCDIAddlInfo()
    {
    }

    BiffStructurePtr PCDIAddlInfo::clone()
    {
        return BiffStructurePtr(new PCDIAddlInfo(*this));
    }

    void PCDIAddlInfo::load(XLS::CFRecord& record)
    {
        _UINT16 flags = 0;
        _INT32  value = 0;
        record >> flags;

        fGhost         = GETBIT(flags, 0);
        fFmla          = GETBIT(flags, 1);
        fCaption       = GETBIT(flags, 2);

        if(fCaption)
            record >> stCaption;

        cIMemProps = 0;
        record >> cIMemProps;

        // The count comes from the file: read at most the indexes that fit in the rest of the record (4 bytes each).
        for(size_t i = 0; i < cIMemProps && record.getRdPtr() + 4 <= record.getDataSize(); ++i)
        {
            record >> value;
            rgIMemProps.push_back(value);
        }
        // The item's cp attribute is taken from the count: keep it equal to the indexes read.
        cIMemProps = static_cast<_UINT32>(rgIMemProps.size());

    }

	void PCDIAddlInfo::save(XLS::CFRecord& record)
	{
		_UINT16 flags = 0;

		SETBIT(flags, 0, fGhost)
		SETBIT(flags, 1, fFmla)
		SETBIT(flags, 2, fCaption)

		record << flags;

		if (fCaption)
			record << stCaption;

		cIMemProps = rgIMemProps.size();

		record << cIMemProps;

		for (auto& item : rgIMemProps)
		{
			record << item;
		}

	}

} // namespace XLSB

