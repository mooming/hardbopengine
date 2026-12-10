// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "Core/CommonMacros.h"
#include "Log/Logger.h"
#include "OSThread.h"

#if PLATFORM_LINUX
#include <ctime>
#include <sched.h>
#include <sys/resource.h>

int OS::GetCPUIndex() noexcept
{
	return sched_getcpu();
}

void OS::SetThreadAffinity(std::thread& thread, uint64_t mask) noexcept
{
	cpu_set_t set;
	CPU_ZERO(&set);
	for (size_t i = 0; i < sizeof(uint64_t); ++i)
	{
		if (((mask >> i) & 1) == 0)
			continue;

		CPU_SET(i, &set);
	}

	if (sched_setaffinity(thread.native_handle(), sizeof(set), &set) != 0)
	{
		const auto log = hbe::Logger::Get("OS::Thread");
		log.OutError([](auto& ls) { ls << "failed to set cpu affinity"; });
	}
}

int OS::GetThreadPriority(std::thread& thread) noexcept
{
	return getpriority(PRIO_PROCESS, thread.native_handle());
}

void OS::SetThreadPriority(std::thread& thread, int priority) noexcept
{
	if (setpriority(PRIO_PROCESS, thread.native_handle(), priority) != 0)
	{
		const auto log = hbe::Logger::Get("OS::Thread");
		log.OutError([](auto& ls) { ls << "failed to set thread affinity"; });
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

#endif // PLATFORM_LINUX
