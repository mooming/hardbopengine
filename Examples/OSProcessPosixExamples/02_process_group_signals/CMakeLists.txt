cmake_minimum_required (VERSION 3.12)
project (02_process_group_signals)

set (CMAKE_CONFIGURATION_TYPES "Debug;Dev;Release" CACHE STRING "" FORCE)
if (NOT CMAKE_BUILD_TYPE)
    set (CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif ()

set (CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -O0 -DDEBUG_BUILD=1 -DTEST_ENABLED")
set (CMAKE_CXX_FLAGS_DEV "${CMAKE_CXX_FLAGS_DEV} -g -O1 -DDEV_BUILD=1 -DTEST_ENABLED")
set (CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3 -DRELEASE_BUILD=1")

set (CMAKE_CXX_STANDARD 23)
set (CMAKE_C_STANDARD 11)

if (APPLE)
    set(PLATFORM_SOURCES
    )
else()
    set(PLATFORM_SOURCES "")
endif()

if (MSVC)
	add_compile_options (/W3 /WX /EHsc /DWIN32 /DNOMINMAX /utf-8)
else (MSVC)
	add_compile_options (-Wall -Werror)
endif (MSVC)

include_directories ( ${CMAKE_SOURCE_DIR}
 ${CMAKE_SOURCE_DIR}/include
 ${CMAKE_SOURCE_DIR}/External
 ${CMAKE_SOURCE_DIR}/Engine
 ${CMAKE_SOURCE_DIR}/Engine/Renderer
 )
link_directories (${CMAKE_SOURCE_DIR}/lib
)


if (UNIX)
add_executable (02_process_group_signals
 02_process_group_signals.c
${PLATFORM_SOURCES}
)

if (APPLE)
	include_directories ( /System/Library/Frameworks )
	set(MACOSX_BUNDLE_TRUE TRUE)
	set(MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/Info.plist)
endif (APPLE)

install (TARGETS 02_process_group_signals DESTINATION ${CMAKE_SOURCE_DIR}/bin)
endif ()



