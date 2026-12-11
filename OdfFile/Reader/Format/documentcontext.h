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

#include <set>
#include <string>
#include <vector>

namespace cpdoccore { 
namespace odf_reader {

class office_element;

class document_context
{
public:
    document_context();
    virtual ~document_context();
				
	office_element* get_last_paragraph();
	office_element* get_last_element();

	std::wstring office_class_; //openoffice xml 1.0
	bool is_old_version;  //openoffice xml 1.0

	std::vector<office_element*> levels;
	office_element* last_paragraph;

	// every text:section of the document in reading order (section::add_attributes): the index of the
	// section around it (-1 at the top, always lower than its own index) and its style name. Indexes,
	// not pointers: a duplicate child element replaces and frees the subtree that was read before it.
	struct section_entry
	{
		int parent;
		std::wstring style_name;
	};
	std::vector<section_entry> sections;
	// the innermost text:section around each endnote of the document as an index into sections, -1 for
	// an endnote outside every section: one entry per section, not per endnote (office_text::docx_convert)
	std::set<int> endnote_sections;
};

}
}
