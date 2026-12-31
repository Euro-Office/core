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

#include <string>

namespace NSFonts
{
	class IApplicationFonts;
}

namespace _graphics_utils_
{
    bool GetResolution(const wchar_t* fileName, double & Width, double &Height);
	std::pair<double, double> calculate_size_symbol_win(std::wstring name, double size, bool italic, bool bold, std::wstring test_str = L"");
	std::pair<double, double> calculate_size_symbol_asc(std::wstring name, double size, bool italic, bool bold , NSFonts::IApplicationFonts *appFonts);
};

// Values of document properties, shared by the ODF reader (docProps/core.xml and custom.xml) and the ODF
// writer (meta.xml).
namespace _doc_props_utils_
{
	// An xsd:date or xsd:dateTime value as W3CDTF: YYYY-MM-DDThh:mm:ss, without the fraction, and with the
	// value's own time zone or "Z" when it has none (the wall-clock time, as LibreOffice writes it). Empty
	// when the value is no valid date (a day the month does not have, a time out of range, text after it) or
	// its year is outside 1601..9999 (Office reports such a core.xml as corrupt).
	std::wstring w3cdtf_date(const std::wstring & value);

	// The shortest text that reads back as the same number, with '.' as the decimal point. As in
	// LibreOffice, whole numbers below 2^53 and numbers with a decimal exponent from -14 to 14 are written
	// without an exponent (2000, not 2e+03). Empty for a number that is not finite.
	std::wstring shortest_number(double value);
}
