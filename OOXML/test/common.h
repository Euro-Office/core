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
#include "../../../OOXML/Base/Base.h"
#include <functional>
#include <string>
#include <vector>

int ConvertFile(const std::wstring &fileName);
// formatFrom/formatTo are AVS_OFFICESTUDIO_FILE_* values; 0 lets x2t detect the format
// csvEncoding is the code page index CSVReader expects (46 is UTF-8, 48 UTF-16LE)
std::wstring CreateParamsFile(const std::wstring &pathFrom, const std::wstring &pathTo, const std::wstring &TempDir, int formatFrom = 0, int formatTo = 0, int csvEncoding = 46);

// Converts `from` into `to` with x2t (formats by extension). On failure,
// returns false and describes it in `error`.
bool ConvertTo(const std::wstring &from, const std::wstring &to, const std::wstring &tempDir, std::string &error, int csvEncoding = 46);
// The same with explicit AVS_OFFICESTUDIO_FILE_* formats (0 = by extension), e.g. for Editor.bin, which has none.
bool ConvertTo(const std::wstring &from, const std::wstring &to, int formatFrom, int formatTo,
               const std::wstring &tempDir, std::string &error, int csvEncoding = 46);

// Extracts a package into `dir`.
bool Unpack(const std::wstring &file, const std::wstring &dir, std::string &error);

// A new, empty directory next to the test binary; RemoveWorkDirs() deletes
// all of them.
std::wstring GetWorkDir();
void RemoveWorkDirs();


// Unpacks `source`, replaces the part `part` (relative to the package root) with edit(<its bytes>) and zips the
// result to a new .xlsx in `result`. Adds a test failure and returns false if the part is missing or the edit leaves
// it unchanged, so a fixture edit cannot silently become the unmodified file.
bool TransformXlsxPart(const std::wstring &source, const std::wstring &part,
                       const std::function<std::string(const std::string &)> &edit, std::wstring &result);

// The value of the first attribute named exactly `attr` (e.g. "r:id") in `xml` at or after `from`, or "" if there
// is none. A string scan for small fixture parts, not an XML parser.
std::string XmlAttribute(const std::string &xml, const std::string &attr, size_t from = 0);

// The Target of the relationship with Id `id` in a .rels part, or "" if there is none.
std::string RelTarget(const std::string &rels, const std::string &id);

// TransformXlsxPart with std::regex_replace(pattern -> replacement) as the edit; fails if the pattern matches nothing.
bool EditXlsxPart(const std::wstring &source, const std::wstring &part, const std::string &pattern,
                  const std::string &replacement, std::wstring &result);

// The bytes of the file at `path`, or "" if it cannot be read.
std::string ReadFileBytes(const std::wstring &path);

// How often `what` occurs in `text` (occurrences do not overlap).
size_t Count(const std::string &text, const std::string &what);

// `xml` with `what` inserted before the last `anchor`, or `xml` unchanged when the anchor is missing.
std::string InsertBefore(const std::string &xml, const std::string &anchor, const std::string &what);
