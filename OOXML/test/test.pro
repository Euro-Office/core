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
           checkbox.cpp\
           xlsb_pivot_field_without_items.cpp\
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
           pivot_show_data_as.cpp\
           xlsb_sort_conditions.cpp\
           vml_shape_size.cpp\
           vml_fill_relationship_id.cpp\
           xlsb_workbook_flags.cpp\
           xlsb_array_constant.cpp\
           docx_flat_missing_elements.cpp\
           workbook_facts.cpp\
           xlsb_default_column_width.cpp\

HEADERS += common.h workbook_facts.h

DESTDIR = $$CORE_BUILDS_BINARY_PATH


SOURCES -= $$CORE_GTEST_PATH/src/gtest_main.cc
SOURCES -= ../../../Common/OfficeFileFormatChecker2.cpp
SOURCES -= ../../src/cextracttools.cpp
SOURCES -= ../../src/ASCConverters.cpp
SOURCES += ../../Common/OfficeFileFormatChecker2.cpp
SOURCES += $$X2T_DIR/src/cextracttools.cpp
SOURCES += $$X2T_DIR/src/ASCConverters.cpp
