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
#pragma once

#include <iosfwd>
#include <string>

#include "../../Common/CPScopedPtr.h"

namespace cpdoccore {
namespace oox {

    // Hidden sheet-local defined name that marks a sheet LibreOffice does not print
    // (table:print="false" without table:print-ranges). XLSX has no such flag; the spreadsheet
    // editor skips these sheets when it prints, unless every sheet has the mark (LibreOffice then
    // prints all sheets), and XLSX -> ODS turns the name back into table:print="false".
    static const wchar_t* const xlsx_no_print_name = L"_EuroOffice_NoPrint";

    class xlsx_defined_names
    {
    public:
        xlsx_defined_names();
        ~xlsx_defined_names();

        void add(std::wstring const & name, std::wstring const & ref, bool formula, int tableId);
        void add(std::wstring const& name, std::wstring const& oox_ref, int tableId, bool hidden = false);
        // true when a name of that name was added for that sheet (tableId) already
        bool contains(std::wstring const& name, int tableId) const;

        void xlsx_serialize(std::wostream & _Wostream);

    private:
        class Impl;
        _CP_SCOPED_PTR(Impl) impl_;


    };


}
}
