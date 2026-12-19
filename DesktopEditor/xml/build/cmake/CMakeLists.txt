# SPDX-License-Identifier: AGPL-3.0-only
# SPDX-FileCopyrightText: Euro-Office contributors

cmake_minimum_required(VERSION 3.10)

project(libxml)

function(add_libxml TARGET XML_ROOT_DIR ONLY_LIBXML)

    if(NOT ONLY_LIBXML)
        message("Including XML writer!")
        target_sources( ${TARGET} PRIVATE
            ${XML_ROOT_DIR}/src/xmlwriter.cpp
            ${XML_ROOT_DIR}/src/xmllight.cpp
            ${XML_ROOT_DIR}/src/xmldom.cpp

            ${XML_ROOT_DIR}/src/xmllight_private.h
            ${XML_ROOT_DIR}/include/xmlutils.h
            ${XML_ROOT_DIR}/include/xmlwriter.h
        )
    endif()

    target_link_libraries( ${TARGET} PUBLIC LibXml2 )

    # Keep our static libxml2 private to the library. Its symbols aren't
    # versioned, so exporting them could make system libraries loaded in the
    # same process (GTK's librsvg) use our copy instead of the system's.
    if( LINUX )
        target_link_options( ${TARGET} PRIVATE "LINKER:--exclude-libs,libxml2.a" )
    endif()

endfunction()
