cmake_minimum_required (VERSION 3.12)
project (OSProcessPosixExamples)

set (CMAKE_CONFIGURATION_TYPES "Debug;Dev;Release" CACHE STRING "" FORCE)
if (NOT CMAKE_BUILD_TYPE)
    set (CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif ()

set (CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -O0 -DDEBUG_BUILD=1 -DTEST_ENABLED")
set (CMAKE_CXX_FLAGS_DEV "${CMAKE_CXX_FLAGS_DEV} -g -O1 -DDEV_BUILD=1 -DTEST_ENABLED")
set (CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3 -DRELEASE_BUILD=1")

set (CMAKE_CXX_STANDARD 23)
set (CMAKE_C_STANDARD 11)

if (MSVC)
	add_compile_options (/W3 /WX)
else (MSVC)
	add_compile_options (-Wall -Werror)
endif (MSVC)

include_directories ( ${CMAKE_SOURCE_DIR}
 ${CMAKE_SOURCE_DIR}/include
 ${CMAKE_SOURCE_DIR}/External
 ${CMAKE_SOURCE_DIR}/Engine
 ${CMAKE_SOURCE_DIR}/Engine/Renderer
 )

if (UNIX) # the series is POSIX-only — a Windows configure stays empty instead of failing
	add_executable (01_fork_exec_wait 01_fork_exec_wait.c)
	add_executable (02_process_group_signals 02_process_group_signals.c)
	add_executable (03_sigchld_async_reap 03_sigchld_async_reap.c)
	add_executable (04_shm_semaphore_ipc 04_shm_semaphore_ipc.c)
	add_executable (05_pipe_redirection 05_pipe_redirection.c)
endif ()
