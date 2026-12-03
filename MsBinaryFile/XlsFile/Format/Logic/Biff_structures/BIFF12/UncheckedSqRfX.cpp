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

#include "UncheckedSqRfX.h"
#include <boost/algorithm/string.hpp>

using namespace XLS;

namespace XLSB
{

    UncheckedSqRfX::UncheckedSqRfX()
    {
    }

    UncheckedSqRfX::UncheckedSqRfX(XLS::CFRecord& record)
    {
        load(record);
    }

    UncheckedSqRfX::~UncheckedSqRfX()
    {
    }

    BiffStructurePtr UncheckedSqRfX::clone()
    {
        return BiffStructurePtr(new UncheckedSqRfX(*this));
    }

    void UncheckedSqRfX::load(XLS::CFRecord& record)
    {
        record >> crfx;

        // The count comes from the file: read at most the ranges that fit in the rest of the record
        // (16 bytes each).
        const size_t size = record.getDataSize();
        const size_t pos = record.getRdPtr();
        const size_t fit = pos < size ? (size - pos) / 16 : 0;
        if (crfx < 0 || static_cast<size_t>(crfx) > fit)
            crfx = static_cast<_INT32>(fit);

        UncheckedRfX rfx;
        bool isXlsb = (record.getGlobalWorkbookInfo()->Version) >= 0x0800;
        for(size_t i = 0; i < static_cast<size_t>(crfx); i++)
        {
            record >> rfx;
            rgrfx.push_back(rfx);
            strValue += std::wstring (rfx.toString(false, isXlsb).c_str()) + ((i == static_cast<size_t>(crfx - 1)) ? L"" : L" ");
            rfx.to_string_cache.clear();
        }
    }

	void UncheckedSqRfX::save(XLS::CFRecord& record)
	{
		std::vector<std::wstring> results;

		boost::algorithm::split(results, strValue, boost::is_any_of(L" "));
		crfx = results.size();

		record << crfx;

		for (auto& item : results)
		{
			UncheckedRfX rfx(item);
			record << rfx;
		}
	}

    const CellRef UncheckedSqRfX::getLocationFirstCell() const
    {
        std::vector<CellRangeRef> refs;

        AUX::str2refs(strValue, refs);

        if(!refs.size())
        {
            return CellRef();
        }
        else
        {
            return refs[0].getTopLeftCell();
        }
    }

} // namespace XLSB

