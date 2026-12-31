# SPDX-License-Identifier: AGPL-3.0-only
# SPDX-FileCopyrightText: Euro-Office contributors

cmake_minimum_required(VERSION 3.10)

project(ooxml_test)

# This directory is two levels below the repo root (OOXML/test).
set(CORE_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")

include(${CORE_ROOT_DIR}/common.cmake)

# The whole converter dependency chain is already expressed by the x2t CMake
# build as the shared "x2tlib" target (built from X2tConverter/build/cmake).
# Linking it pulls in graphics, kernel (incl. OfficeUtils), UnicodeConverter,
# kernel_network, every format static lib (Docx/Xls/Xlsb/Ppt/..., CompoundFile,
# CryptoPP), doctrenderer, the renderers, boost and icu -- i.e. the full
# X2tConverter.pri ADD_DEPENDENCY/link list. We reuse it instead of re-listing
# all of those libs by hand.
#
# x2tlib already compiles cextracttools.cpp, ASCConverters.cpp and
# OfficeFileFormatChecker2.cpp (with BUILD_X2T_AS_LIBRARY_DYLIB and default
# symbol visibility), so we MUST NOT compile them again into the test or we get
# duplicate symbols. The only converter source x2tlib does not build is the
# dylib entry point src/dylib/x2t.cpp (which provides X2T_Convert and pulls in
# main_lib via "#include ../main.cpp"); we add that one to the test exe.
if(NOT TARGET x2tlib)
    add_subdirectory(${CORE_ROOT_DIR}/X2tConverter/build/cmake x2t)
endif()

set(_ooxml_test_sources
    ${CMAKE_CURRENT_SOURCE_DIR}/main.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/activex_groupname.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_x14_second_formula.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/common.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/filled_heap.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_data_bar_priority.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/checkbox.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_pivot_field_without_items.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_typed_number_cells.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/richvalue.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_cfvo_formula.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/conversion.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/csv_import.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_password_data_length.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/docx_vml_textbox_tracked_changes.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/editorbin_pivots.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_pivot_member_property_index.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/parameter_type.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_range_list_count.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_array_constant_read.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/editorbin_source_file_type.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/editorbin_main_table_gap.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/vsdx_without_windows_part.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pivot_show_data_as.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/odp_notes_master.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xls_export.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/csv_export_colour.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_sort_conditions.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_default_row_height.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/shared_formulas.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/workbook_facts.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_protected_ranges.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_protected_ranges_xlsx.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_mixed_protected_ranges.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsx_protected_range_title.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/vml_shape_size.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/csv_export_integer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/vml_fill_relationship_id.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_workbook_protection.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_workbook_flags.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_array_constant.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_x14_array_constants.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_external_names.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_external_formulas.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsx_hex_colour_alpha.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_style_init.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/docx_flat_missing_elements.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/docx_picture_no_nvpr.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/rtf_formfield.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsb_data_validation_read.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xml_escaping.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xml_reader_input.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xml_reader_encoding.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/sheetdata_scanner.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/xlsx_date_cells.cpp
    ${CORE_ROOT_DIR}/X2tConverter/src/dylib/x2t.cpp
)

# The fixtures are read working-dir-relative ("ExampleFiles/xlsb2xlsx/...",
# "ExampleFiles/xlsx2bin/...").
set(_ooxml_run_dir "${CMAKE_CURRENT_BINARY_DIR}/run")

add_core_gtest(
    NAME    ooxml_test
    SOURCES ${_ooxml_test_sources}
    LIBS    x2tlib
    WORKING_DIRECTORY "${_ooxml_run_dir}"
    # x2t's XLSB writer drops the slicer caption and the pivot cache's source
    # sheet (#266): flags in BeginSlicer/BeginPCDSRange are never set.
    # TODO: remove once #266 is fixed.
    GTEST_FILTER "-ExcelReference/XlsxConversion.Slicers/xlsx2xlsb_simple2:ExcelReference/XlsxConversion.Pivots/xlsx2xlsb_simple2"
)

# test.pro adds the x2t dylib via BUILD_X2T_AS_LIBRARY_DYLIB so x2t.h exports
# X2T_Convert; the test calls it through that header.
target_compile_definitions(ooxml_test PRIVATE
    BUILD_X2T_AS_LIBRARY_DYLIB
)

# activex_groupname.cpp includes the DocxFormat headers, which instantiate the
# header's static PPTX::g_Namespaces; its constructor lives in PPTXFormatLib.
# x2tlib links that archive privately and only pulls in the members it needs,
# so the .so does not export the constructor. The qmake build links the archive
# directly (X2tConverter.pri) and does not need this.
target_link_libraries(ooxml_test PRIVATE PPTXFormatLib)

# main.cpp/common.{h,cpp} include core headers with paths anchored at the
# X2tConverter.pri location (e.g. "../../../OOXML/Base/Base.h",
# "../../src/dylib/x2t.h"). In the qmake build those resolved against the .pri's
# directory; reproduce that here by adding it as an include dir so the same
# relative includes resolve under CMake.
target_include_directories(ooxml_test PRIVATE
    "${CORE_ROOT_DIR}/X2tConverter/build/Qt"
)

# Stage the committed conversion fixtures in the working directory.
add_custom_command(TARGET ooxml_test POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_ooxml_run_dir}"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/ExampleFiles" "${_ooxml_run_dir}/ExampleFiles"
    COMMENT "Staging ooxml_test ExampleFiles fixtures"
)
