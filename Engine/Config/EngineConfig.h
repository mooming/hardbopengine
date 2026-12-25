// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>

#include "BuildConfig.h"


namespace hbe
{
namespace Config
{
/// API reference: docs/Config/EngineConfig/index.html
inline constexpr uint8_t EngineLogLevel = MEMORY_LOGGING_ENABLED ? 0 : 1;

inline constexpr uint8_t EngineLogLevelPrint = MEMORY_LOGGING_ENABLED ? 1 : 2;

inline constexpr size_t MemCapacity = (5ULL * 1024 * 1024 * 1024);
inline constexpr const char* MultiPoolAllocLogPath = ".multiPoolConfig.dat";
inline constexpr uint8_t MemLogLevel = 1;
inline constexpr size_t DefaultAlign = __STDCPP_DEFAULT_NEW_ALIGNMENT__;

inline constexpr size_t MaxPathLength = 512;
inline constexpr size_t StaticStringNumHashBuckets = 256;

inline constexpr size_t LogLineLength = 1024;
inline constexpr size_t LogOutputBuffer = LogLineLength * 128;
inline constexpr size_t LogForceFlushThreshold = 1024 * 8;
inline constexpr size_t LogInlineFunctionCapacity = 128;

#ifndef HBE_ENGINE_MIN_HARDWARE_THREADS
#define HBE_ENGINE_MIN_HARDWARE_THREADS 4
#endif // HBE_ENGINE_MIN_HARDWARE_THREADS

inline constexpr int EngineMinHardwareThreads = HBE_ENGINE_MIN_HARDWARE_THREADS;

inline constexpr float DebugTimeOutMultiplier = 2.0f;

[[nodiscard]] size_t GetMaxSystemMemoryTarget() noexcept;
} // namespace Config
} // namespace hbe
