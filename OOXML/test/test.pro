# Copyright (C) Ascensio System SIA, 2009-2026
#
# This program is a free software product. You can redistribute it and/or
# modify it under the terms of the GNU Affero General Public License (AGPL)
# version 3 as published by the Free Software Foundation, together with the
# additional terms provided in the LICENSE file.
#
# This program is distributed WITHOUT ANY WARRANTY; without even the implied
# warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. For
# details, see the GNU AGPL at: https://www.gnu.org/licenses/agpl-3.0.html
#
# You can contact Ascensio System SIA by email at info@onlyoffice.com
# or by postal mail at 20A-6 Ernesta Birznieka-Upisha Street, Riga,
# LV-1050, Latvia, European Union.
#
# The interactive user interfaces in modified versions of the Program
# are required to display Appropriate Legal Notices in accordance with
# Section 5 of the GNU AGPL version 3.
#
# No trademark rights are granted under this License.
#
# All non-code elements of the Product, including illustrations,
# icon sets, and technical writing content, are licensed under the
# Creative Commons Attribution-ShareAlike 4.0 International License:
# https://creativecommons.org/licenses/by-sa/4.0/legalcode
#
# This license applies only to such non-code elements and does not
# modify or replace the licensing terms applicable to the Program's
# source code, which remains licensed under the GNU Affero General
# Public License v3.
#
# SPDX-License-Identifier: AGPL-3.0-only

# SPDX-FileCopyrightText: Euro-Office contributors
# Modified by Euro-Office contributors, see MODIFICATIONS.txt

TEMPLATE = app
CONFIG   += console
CONFIG   -= app_bundle

DEFINES += BUILD_X2T_AS_LIBRARY_DYLIB

X2T_DIR = $$PWD/../../X2tConverter

include($$X2T_DIR/build/Qt/X2tConverter.pri)
include($$X2T_DIR/../Common/3dParty/googletest/googletest.pri)

HEADERS += $$X2T_DIR/src/dylib/x2t.h
SOURCES += $$X2T_DIR/src/dylib/x2t.cpp

SOURCES += main.cpp\
           activex_groupname.cpp\
           xlsb_x14_second_formula.cpp\
           common.cpp\
           filled_heap.cpp\
           xlsb_data_bar_priority.cpp\
           checkbox.cpp\
           xlsb_pivot_field_without_items.cpp\
           xlsb_typed_number_cells.cpp\
           richvalue.cpp\
           xlsb_cfvo_formula.cpp\
           conversion.cpp\
           xlsb_password_data_length.cpp\
           docx_vml_textbox_tracked_changes.cpp\
           editorbin_pivots.cpp\
           xlsb_pivot_member_property_index.cpp\
           parameter_type.cpp\
           xlsb_array_constant_read.cpp\
           editorbin_source_file_type.cpp\
           editorbin_main_table_gap.cpp\
           vsdx_without_windows_part.cpp\
           pivot_show_data_as.cpp\
           xlsb_range_list_count.cpp\
           xlsb_sort_conditions.cpp\
           xlsb_default_row_height.cpp\
           vml_shape_size.cpp\
           vml_fill_relationship_id.cpp\
           xlsb_workbook_flags.cpp\
           xlsb_array_constant.cpp\
           xlsb_x14_array_constants.cpp\
           xlsb_external_names.cpp\
           xlsb_external_formulas.cpp\
           xlsx_hex_colour_alpha.cpp\
           xlsb_style_init.cpp\
           docx_flat_missing_elements.cpp\
           docx_picture_no_nvpr.cpp\
           workbook_facts.cpp\
           xlsb_workbook_protection.cpp\
           xlsb_protected_ranges.cpp\
           xlsb_protected_ranges_xlsx.cpp\
           xlsb_mixed_protected_ranges.cpp\
           xlsx_protected_range_title.cpp\
           xlsb_data_validation_read.cpp\
           xml_escaping.cpp\
           xml_reader_input.cpp\
           xml_reader_encoding.cpp\
           sheetdata_scanner.cpp\
           xlsx_date_cells.cpp\

HEADERS += common.h filled_heap.h workbook_facts.h

DESTDIR = $$CORE_BUILDS_BINARY_PATH


SOURCES -= $$CORE_GTEST_PATH/src/gtest_main.cc
SOURCES -= ../../../Common/OfficeFileFormatChecker2.cpp
SOURCES -= ../../src/cextracttools.cpp
SOURCES -= ../../src/ASCConverters.cpp
SOURCES += ../../Common/OfficeFileFormatChecker2.cpp
SOURCES += $$X2T_DIR/src/cextracttools.cpp
SOURCES += $$X2T_DIR/src/ASCConverters.cpp
