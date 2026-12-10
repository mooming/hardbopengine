// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "OSThread.h"

#if PLATFORM_OSX

#define _GNU_SOURCE

#include <ctime>
#include <pthread.h>

#include "Log/Logger.h"
#include "String/StringUtil.h"

int OS::GetCPUIndex() noexcept
{
	size_t cpuNumber = 0;
	auto result = pthread_cpu_number_np(&cpuNumber);
	if (unlikely(result != 0))
	{
		using namespace hbe;
		using namespace StringUtil;
		auto funcName = ToFunctionName(__PRETTY_FUNCTION__);
		auto log = Logger::Get(funcName);

		log.OutError([](auto& ls) { ls << "failed to get cpu number"; });

		return -1;
	}

	return static_cast<int>(cpuNumber);
}

int OS::GetThreadPriority(std::thread& thread) noexcept
{
	auto nativeHandle = thread.native_handle();

	int policy = 0;
	struct sched_param sp;

	auto result = pthread_getschedparam(nativeHandle, &policy, &sp);
	if (unlikely(result != 0))
	{
		using namespace hbe;
		using namespace StringUtil;
		auto funcName = ToFunctionName(__PRETTY_FUNCTION__);
		auto log = Logger::Get(funcName);

		switch (result)
		{
			case ESRCH:
				log.OutError([](auto& ls) { ls << "Non-existent thread."; });
				break;

			default:
				log.OutError([result](auto& ls) { ls << "Unexpected error code = " << result; });
				break;
		}

		return -1;
	}

	return sp.sched_priority;
}

void OS::SetThreadAffinity(std::thread& thread, uint64_t mask) noexcept
{
}

void OS::SetThreadPriority(std::thread& thread, int priority) noexcept
{
	auto nativeHandle = thread.native_handle();

	struct sched_param sp;
	memset(&sp, 0, sizeof(decltype(sp)));
	sp.sched_priority = priority;

	constexpr int policy = SCHED_FIFO;
	auto result = pthread_setschedparam(nativeHandle, policy, &sp);
	if (unlikely(result != 0))
	{
		using namespace hbe;
		auto log = Logger::Get("OS::Thread");

		switch (result)
		{
			case EINVAL:
				log.OutError([policy](auto& ls) { ls << "Invalid value for policy. Input policy = " << policy; });
				break;

			case ENOTSUP:
				log.OutError([](auto& ls) { ls << "Invalid value for scheduling parameters."; });
				break;

			case ESRCH:
				log.OutError([](auto& ls) { ls << "Non-existent thread."; });
				break;

			default:
				log.OutError([result](auto& ls) { ls << "Unexpected error code = " << result; });
				break;
		}
	}
}

uint64_t OS::GetThreadCPUCycles() noexcept
{
	struct timespec timeValue{};
	if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &timeValue) != 0)
	{
		return 0;
	}

	const auto nanos = std::chrono::seconds(timeValue.tv_sec) + std::chrono::nanoseconds(timeValue.tv_nsec);

	return static_cast<uint64_t>(nanos.count());
}

std::chrono::nanoseconds OS::GetThreadCPUTimeHint(uint64_t cycles) noexcept
{
	return std::chrono::nanoseconds{cycles};
}

#endif // PLATFORM_OSX
