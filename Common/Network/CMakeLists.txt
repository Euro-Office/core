# SPDX-License-Identifier: AGPL-3.0-only
# SPDX-FileCopyrightText: Euro-Office contributors

cmake_minimum_required(VERSION 3.10)

project(kernel_network)

set(CORE_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../..")

include(${CORE_ROOT_DIR}/common.cmake)

if(NOT TARGET kernel)
    add_subdirectory(${CORE_ROOT_DIR}/Common kernel)
endif()

# The socket.io client is not available for WebAssembly; x2t only needs the
# FileTransporter, which already has an external-transport build (USE_EXTERNAL_TRANSPORT).
if(EMSCRIPTEN)
    set(KERNEL_NETWORK_SOCKETIO_SOURCES)
else()
    set(OPENSSL_ROOT_DIR "${OPENSSL_INSTALL_DIR_ABS}")
    find_package(sioxx REQUIRED)

    set(KERNEL_NETWORK_SOCKETIO_SOURCES
        WebSocket/src/managerWebSocket.cpp
        WebSocket/src/socketio/socketio_internal.cpp
        WebSocket/src/socketio/socketio_internal_private.cpp

        WebSocket/include/websocket.h
        WebSocket/src/websocketbase.h
        WebSocket/src/socketio/socketio_internal.h
        WebSocket/src/socketio/socketio_internal_private.h
        WebSocket/src/socketio/socketio_internal_private_no_tls.h
    )
endif()

add_library(kernel_network SHARED
    ${KERNEL_NETWORK_SOCKETIO_SOURCES}

    # filetransporter.pri
    ${CMAKE_CURRENT_SOURCE_DIR}/FileTransporter/src/FileTransporter.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/FileTransporter/src/Session.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/FileTransporter/src/manager.cpp

    ${CMAKE_CURRENT_SOURCE_DIR}/FileTransporter/include/FileTransporter.h
	${CMAKE_CURRENT_SOURCE_DIR}/FileTransporter/include/manager.h
    ${CMAKE_CURRENT_SOURCE_DIR}/FileTransporter/src/FileTransporter_private.h
	${CMAKE_CURRENT_SOURCE_DIR}/FileTransporter/src/transport_external.h
	${CMAKE_CURRENT_SOURCE_DIR}/FileTransporter/src/Session.h
)

# filetransporter.pri
if( MSVC )
    target_sources( kernel_network PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/FileTransporter/src/FileTransporter_win.cpp
    )
elseif( APPLE )
    target_sources( kernel_network PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/FileTransporter/src/FileTransporter_mac.mm
    )
else() # LINUX
    target_sources( kernel_network PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/FileTransporter/src/FileTransporter_curl.cpp
    )
endif()

set_default_options(kernel_network)

if( MSVC )
    set_source_files_properties(
        ${CMAKE_CURRENT_SOURCE_DIR}/FileTransporter/src/FileTransporter_win.cpp
        PROPERTIES
            COMPILE_DEFINITIONS "UNICODE;_UNICODE"
    )
endif()

target_compile_definitions(kernel_network PRIVATE
    KERNEL_USE_DYNAMIC_LIBRARY_BUILDING
    USE_IOWEBSOCKET
)

if(UNIX)
    target_compile_definitions(kernel_network PRIVATE
        USE_EXTERNAL_TRANSPORT
    )
endif()

target_include_directories(kernel_network PRIVATE
    ${OPENSSL_INSTALL_DIR_ABS}/include
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/FileTransporter
    ${CORE_ROOT_DIR}
)

if( NOT MSVC )
    target_compile_options(kernel_network PRIVATE
        -include csignal
    )
endif()

if(NOT EMSCRIPTEN)
    target_link_libraries(kernel_network PRIVATE sioxx::sioxx)
endif()

target_link_libraries(kernel_network PRIVATE
    ${OPENSSL_LIBSSL}
    ${OPENSSL_LIBCRYPTO}
)

target_link_libraries(kernel_network PUBLIC
    kernel
)

# Android's libc includes pthreads; Emscripten builds single-threaded here
if( UNIX AND NOT ANDROID AND NOT EMSCRIPTEN )
    target_link_libraries(kernel_network PUBLIC
        pthread
    )
endif()

if( MSVC )
    target_link_libraries(kernel_network PUBLIC
        Crypt32
        Advapi32
        urlmon
        Shell32
    )
endif()

if( APPLE )
    find_library( APPKIT_LIBRARY AppKit REQUIRED )
    target_link_libraries( kernel_network PRIVATE ${APPKIT_LIBRARY} )
endif()

copy_artifacts_to_folder("kernel_network" "${EO_CORE_OUTPUT_DIR}")

declare_victory( kernel_network )
