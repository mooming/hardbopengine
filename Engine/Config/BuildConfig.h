// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

/// API reference: docs/Config/BuildConfig/index.html
#ifdef __linux__
#define PLATFORM_LINUX 1
#else
#define PLATFORM_LINUX 0
#endif

#if defined __APPLE__
#define PLATFORM_OSX 1
#else
#define PLATFORM_OSX 0
#endif

#if defined _WIN32
#define PLATFORM_WINDOWS 1
#else
#define PLATFORM_WINDOWS 0
#endif

#if !defined(DEBUG_BUILD)
#define DEBUG_BUILD 0
#endif

#if !defined(DEV_BUILD)
#define DEV_BUILD 0
#endif

#if !defined(RELEASE_BUILD)
#define RELEASE_BUILD 0
#endif

#if !PLATFORM_LINUX && !PLATFORM_OSX && !PLATFORM_WINDOWS
#error "Unsupported platform: the compiler defines none of __linux__, __APPLE__, or _WIN32."
#endif

#if !defined(ENGINE_LOG_ENABLED)
#define ENGINE_LOG_ENABLED 1
#endif

#if !defined(ENGINE_PARAM_DESC_ENABLED)
#define ENGINE_PARAM_DESC_ENABLED 1
#endif

#if !defined(MEMORY_VERIFICATION_ENABLED)
#define MEMORY_VERIFICATION_ENABLED 0
#endif

#if !defined(MEMORY_LOGGING_ENABLED)
#define MEMORY_LOGGING_ENABLED 0
#endif

#if !defined(MEMORY_INVESTIGATION_ENABLED)
#define MEMORY_INVESTIGATION_ENABLED 0
#endif

#if !defined(MEMORY_DANGLING_POINTER_CHECK_ENABLED)
#define MEMORY_DANGLING_POINTER_CHECK_ENABLED 0
#endif

#if !defined(MEMORY_BUFFER_UNDERRUN_CHECK_ENABLED)
#define MEMORY_BUFFER_UNDERRUN_CHECK_ENABLED 0
#endif

#if !defined(FORCE_USE_SYSTEM_MALLOC)
#define FORCE_USE_SYSTEM_MALLOC 0
#endif

#if !defined(LOG_ENABLED)
#define LOG_ENABLED 1
#endif

#if !defined(LOG_BREAK_IF_WARNING)
#define LOG_BREAK_IF_WARNING 0
#endif

#if !defined(LOG_BREAK_IF_ERROR)
#define LOG_BREAK_IF_ERROR 0
#endif

#if !defined(LOG_FORCE_PRINT_IMMEDIATELY)
#define LOG_FORCE_PRINT_IMMEDIATELY 0
#endif

#if !defined(PROFILE_ENABLED)
#define PROFILE_ENABLED 0
#endif

#if !defined(RIGHT_HANDED_COORDINATE)
#define RIGHT_HANDED_COORDINATE 1
#endif

#if !defined(MEMORY_INVESTIGATOR_TEST_ENABLED)
#define MEMORY_INVESTIGATOR_TEST_ENABLED 0
#endif

#if !defined(VULKAN_SDK)
#if __has_include("vulkan/vulkan.h") ||                                                                                \
				  __has_include("/opt/homebrew/include/vulkan/vulkan.h") ||                                            \
								__has_include("/usr/local/include/vulkan/vulkan.h") ||                                 \
											  __has_include("External/VulkanSDK/include/vulkan/vulkan.h")
#define VULKAN_SDK 1
#else
#define VULKAN_SDK 0
#pragma message("Vulkan SDK not found. Install it with Scripts/install_sdk_*.* or define VULKAN_SDK.")

#endif
#endif // !defined(VULKAN_SDK)
