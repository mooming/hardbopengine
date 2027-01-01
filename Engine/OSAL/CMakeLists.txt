cmake_minimum_required (VERSION 3.12)
project (OSAL)

set (CMAKE_CONFIGURATION_TYPES "Debug;Dev;Release" CACHE STRING "" FORCE)
if (NOT CMAKE_BUILD_TYPE)
    set (CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif ()

set (CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -O0 -DDEBUG_BUILD=1 -DTEST_ENABLED")
set (CMAKE_CXX_FLAGS_DEV "${CMAKE_CXX_FLAGS_DEV} -g -O1 -DDEV_BUILD=1 -DTEST_ENABLED")
set (CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3 -DRELEASE_BUILD=1")

set (CMAKE_CXX_STANDARD 23)

if (APPLE)
    set(PLATFORM_SOURCES
        OSXApplication.mm
        OSXConsole.cpp
        OSXWindow.mm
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

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/lib)
add_library (OSAL STATIC 
 Application.cpp
 Atomic128.cpp
 Directory.cpp
 LinuxAbstractLayer.cpp
 LinuxApplication.cpp
 LinuxConsole.cpp
 LinuxDebug.cpp
 LinuxFileHandle.cpp
 LinuxFileOpenMode.cpp
 LinuxInputOutput.cpp
 LinuxMapSyncMode.cpp
 LinuxMemory.cpp
 LinuxNetwork.cpp
 LinuxProcess.cpp
 LinuxProtectionMode.cpp
 LinuxThread.cpp
 LinuxWindow.cpp
 OSAbstractLayer.cpp
 OSConsole.cpp
 OSConsoleWidgets.cpp
 OSDebug.cpp
 OSInputOutput.cpp
 OSNetwork.cpp
 OSMemory.cpp
 OSProcess.cpp
 OSThread.cpp
 OSXAbstractLayer.cpp
 OSXDebug.cpp
 OSXFileHandle.cpp
 OSXFileOpenMode.cpp
 OSXInputOutput.cpp
 OSXMapSyncMode.cpp
 OSXMemory.cpp
 OSXNetwork.cpp
 OSXProcess.cpp
 OSXProtectionMode.cpp
 OSXThread.cpp
 Win32Application.cpp
 Win32Window.cpp
 Window.cpp
 WindowsAbstractLayer.cpp
 WindowsConsole.cpp
 WindowsDebug.cpp
 WindowsFileHandle.cpp
 WindowsFileOpenMode.cpp
 WindowsInputOutput.cpp
 WindowsMapSyncMode.cpp
 WindowsMemory.cpp
 WindowsNetwork.cpp
 WindowsProcess.cpp
 WindowsProtectionMode.cpp
 WindowsThread.cpp
 Application.h
 Atomic128.h
 Directory.h
 OSConsole.h
 OSConsoleBuffer.h
 OSConsoleWidgets.h
 File.h
 Intrinsic.h
 LinuxIntrinsic.h
 OSAbstractLayer.h
 OSDebug.h
 OSFileHandle.h
 OSFileOpenMode.h
 OSInputOutput.h
 OSMapSyncMode.h
 OSMemory.h
 OSNetwork.h
 OSProcess.h
 OSProcessSpawnDesc.h
 OSProcessWaitResult.h
 OSProtectionMode.h
 OSThread.h
 OSXIntrinsic.h
 SourceLocation.h
 Window.h
 WindowsIntrinsic.h
${PLATFORM_SOURCES}
)

if (APPLE)
	include_directories ( /System/Library/Frameworks )
	set(MACOSX_BUNDLE_TRUE TRUE)
	set(MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/Info.plist)
endif (APPLE)

find_library(COCOA_FRAMEWORK Cocoa)
if (COCOA_FRAMEWORK)
	target_link_libraries (OSAL ${COCOA_FRAMEWORK})
endif ()

install (TARGETS OSAL DESTINATION ${CMAKE_SOURCE_DIR}/lib)



if (WIN32)
	target_link_libraries (OSAL winmm ws2_32)
endif (WIN32)
if (UNIX AND NOT APPLE)
	target_link_libraries (OSAL X11)
endif (UNIX AND NOT APPLE)

