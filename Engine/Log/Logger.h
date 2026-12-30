// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <atomic>
#include <chrono>
#include <fstream>
#include <thread>

#include "Config/EngineConfig.h"
#include "Container/HInlineFunction.h"
#include "Core/TaskID.h"
#include "HSTL/HString.h"
#include "HSTL/HUnorderedMap.h"
#include "HSTL/HVector.h"
#include "LogLevel.h"
#include "LogLine.h"
#include "Memory/MultiPoolAllocator.h"
#include "Memory/ThreadSafeMultiPoolAllocator.h"
#include "String/InlineStringBuilder.h"
#include "String/StaticString.h"


namespace hbe
{
class TaskStream;

class Engine;
class TaskSystem;

/// API reference: docs/Log/Logger/index.html
class Logger final
{
public:
	using TString = hbe::HString;
	using TLogBuffer = hbe::HVector<LogLine>;
	using TTextBuffer = hbe::HVector<TString>;
	using TTimePoint = std::chrono::time_point<std::chrono::steady_clock>;
	using TLogStream = InlineStringBuilder<Config::LogOutputBuffer>;
	using TLogFunction = HInlineFunction<void(TLogStream&), Config::LogInlineFunctionCapacity>;
	using TOutputFunc = HInlineFunction<void(const TTextBuffer&), Config::LogInlineFunctionCapacity>;
	using TOutputFuncs = hbe::HVector<TOutputFunc>;
	using TLogFilter = HInlineFunction<bool(ELogLevel), Config::LogInlineFunctionCapacity>;
	using TFilters = hbe::HUnorderedMap<StaticString, TLogFilter>;

public:
	class SimpleLogger final
	{
	public:
		const StaticString category;
		const ELogLevel level;

		explicit SimpleLogger(StaticString category, ELogLevel level = ELogLevel::Info) noexcept;
		void Out(const TLogFunction& logFunc) const noexcept;
		void Out(ELogLevel level, const TLogFunction& logFunc) const noexcept;

		void OutWarning(const TLogFunction& logFunc) const noexcept
		{
			Out(ELogLevel::Warning, logFunc);
		}

		void OutError(const TLogFunction& logFunc) const noexcept
		{
			Out(ELogLevel::Error, logFunc);
		}

		void OutFatalError(const TLogFunction& logFunc) const noexcept
		{
			Out(ELogLevel::FatalError, logFunc);
		}

		void Out(const char* text) const noexcept
		{
			Out([text](auto& ls) { ls << text; });
		}

		void Out(ELogLevel level, const char* text) const noexcept
		{
			Out(level, [text](auto& ls) { ls << text; });
		}

		void OutWarning(const char* text) const noexcept
		{
			OutWarning([text](auto& ls) { ls << text; });
		}

		void OutError(const char* text) const noexcept
		{
			OutError([text](auto& ls) { ls << text; });
		}

		void OutFatalError(const char* text) const noexcept
		{
			OutFatalError([text](auto& ls) { ls << text; });
		}
	};

private:
	static Logger* instance;
	MultiPoolAllocator allocator;
	ThreadSafeMultiPoolAllocator inputAlloc;

	TaskID taskID;
	std::atomic<bool> isRunning;
	std::atomic<bool> hasInput;
	std::atomic<bool> needFlush;
	std::atomic<bool> isDraining;

	TString logPath;
	TLogBuffer inputBuffer;
	TLogBuffer swapBuffer;
	TTextBuffer textBuffer;
	TOutputFuncs flushFuncs;
	TFilters filters;

	std::ofstream outFileStream;
	std::atomic<std::thread::id> threadID;

	std::thread driverThread;
	std::atomic<bool> driverRunning{false};
	std::mutex driverLock;
	TaskStream* loggerStream = nullptr;

	std::mutex filterLock;
	std::mutex inputLock;

public:
	static Logger& Get() noexcept;
	static SimpleLogger Get(StaticString category, ELogLevel level = ELogLevel::Info) noexcept;
	[[nodiscard]] static StaticString GetName() noexcept;

	Logger(const Logger&) = delete;
	Logger(Logger&&) = delete;
	Logger& operator=(const Logger&) = delete;
	Logger& operator=(Logger&&) = delete;
	Logger(Engine& engine, const char* path, const char* filename) noexcept;
	~Logger() noexcept;

	void SetLoggerTaskStream_MainThread(TaskStream* stream) noexcept;
	void StopDriverThread() noexcept;
	void StartTask(TaskSystem& taskSys);
	void StopTask(TaskSystem& taskSys);

	[[nodiscard]] bool IsDrainTaskRunning() const noexcept
	{
		return isRunning.load(std::memory_order_acquire);
	}

	void SetFilter(StaticString category, TLogFilter&& filter) noexcept;
	void AddLog(StaticString category, ELogLevel level, const TLogFunction& logFunc) noexcept;

	void Flush() noexcept;

#if PROFILE_ENABLED
	void ReportMemoryConfiguration();
#endif // PROFILE_ENABLED

private:
	static void PrintStdIO(const TTextBuffer& buffer) noexcept;

	void DriverLoop() noexcept;

	void WaitForFlush() noexcept;

	void ProcessBuffer() noexcept;
	void FlushBuffer(const TTextBuffer& buffer) const noexcept;

	void WriteLog(const TTextBuffer& buffer) noexcept;
};

using TLog = Logger::SimpleLogger;
using LogStream = Logger::TLogStream;
} // namespace hbe

class TaskStream;
