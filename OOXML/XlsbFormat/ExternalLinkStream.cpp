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
#include "ExternalLinkStream.h"

#include "Biff12_unions/EXTERNALLINK.h"
#include "Biff12_records/BeginSupBook.h"
#include "Biff12_records/SupNameStart.h"
#include "Biff12_unions/EXTERNALBOOK.h"
#include "Biff12_unions/EXTERNNAME.h"


using namespace XLS;

namespace XLSB
{;

ExternalLinkStream::ExternalLinkStream()
{
}

ExternalLinkStream::~ExternalLinkStream()
{
}


BaseObjectPtr ExternalLinkStream::clone()
{
        return BaseObjectPtr(new ExternalLinkStream(*this));
}

const bool ExternalLinkStream::loadContent(BinProcessor& proc)
{
	while (true)
	{
		CFRecordType::TypeId type = proc.getNextRecordType();
		
		if (type == rt_NONE) break;

		switch(type)
        {
            case rt_BeginSupBook:
            {
                if (proc.optional<EXTERNALLINK>())
                {
                    m_EXTERNALLINK = elements_.back();
                    elements_.pop_back();
                }
            }break;

			default://skip					
			{
				proc.SkipRecord();	
			}break;
		}
	}

	return true;
}

const bool ExternalLinkStream::saveContent(XLS::BinProcessor & proc)
{
	if (m_EXTERNALLINK != nullptr)
		proc.mandatory(*m_EXTERNALLINK);

	return true;
}

void ExternalLinkStream::UpdateXti(XLS::GlobalWorkbookInfo* global_info_, const std::wstring & rId)
{
    // The defined names of this link, in file order: the name index of a PtgNameX counts from the first.
    std::vector<std::wstring> names;
    auto link = dynamic_cast<EXTERNALLINK*>(m_EXTERNALLINK.get());
    auto book = link ? dynamic_cast<EXTERNALBOOK*>(link->m_EXTERNALBOOK.get()) : nullptr;
    if (book)
    {
        for (auto& externName : book->m_arEXTERNNAME)
        {
            auto name = dynamic_cast<EXTERNNAME*>(externName.get());
            auto start = name ? dynamic_cast<SupNameStart*>(name->m_BrtSupNameStart.get()) : nullptr;
            names.push_back(start ? start->name.value() : L"");
        }
    }

    // Every XTI of this link points at the list of the first one: the names are kept once per link, not once per XTI.
    std::vector<std::wstring>* linkNames = nullptr;
    for (size_t i = 0; i < global_info_->arXti_External.size(); i++)
    {
       if(global_info_->arXti_External[i].link == rId)
       {
           auto & xti = global_info_->arXti_External[i];
           if (xti.pNames)
           {
               if (!linkNames)
               {
                   *xti.pNames = std::move(names);
                   linkNames = xti.pNames;
               }
               else
                   xti.pNames = linkNames;
           }
           if (-2 == xti.itabFirst)
           {
               // The book itself, for a workbook-level name: [1]!Rate.
               xti.link = std::wstring(L"[") + std::to_wstring(xti.iSup) + std::wstring(L"]");
           }
           else if (-1 == xti.itabFirst)
           {
               // A sheet the external book does not have.
               xti.link = L"#REF";
           }
           else if (xti.itabFirst >= 0)
           {
               // The book number goes inside the quotes of a sheet name that needs them: '[1]My Data'!A1.
               const std::wstring book = std::wstring(L"[") + std::to_wstring(xti.iSup) + std::wstring(L"]");
               std::wstring strRange = book;
               if (xti.itabFirst < global_info_->external_sheets_info.size())
               {
                   strRange = XMLSTUFF::name2sheet_name(global_info_->external_sheets_info[xti.itabFirst], book);
                   if (xti.itabFirst != xti.itabLast)
                   {
                       strRange += std::wstring(L":") + XMLSTUFF::name2sheet_name(global_info_->external_sheets_info[xti.itabLast], L"");
                   }
               }
               xti.link = strRange;
           }
       }
    }
}

} // namespace XLSB
