// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "Core/CommonMacros.h"
#include "Log/Logger.h"
#include "OSThread.h"

#if PLATFORM_WINDOWS
#if !defined(_M_AMD64)
#error "The cycle rate reads x86-64 CPUID; an ARM64 Windows needs the generic timer's architected frequency instead."
#endif // !_M_AMD64

#include <windows.h>
#include <atomic>
#include <intrin.h>

int OS::GetCPUIndex() noexcept
{
	auto index = GetCurrentProcessorNumber();

	return static_cast<int>(index);
}

int OS::GetThreadPriority(std::thread& thread) noexcept
{
	return ::GetThreadPriority(thread.native_handle());
}

void OS::SetThreadAffinity(std::thread& thread, uint64_t mask) noexcept
{
	::SetThreadAffinityMask(thread.native_handle(), mask);
}

void OS::SetThreadPriority(std::thread& thread, int priority) noexcept
{
	auto result = ::SetThreadPriority(thread.native_handle(), priority);
	if (result == false)
	{
		const auto log = hbe::Logger::Get("OS::Thread");
		log.OutError([](auto& ls) { ls << "SetThreadPriority failed."; });
	}
}

namespace
{
constexpr int BasicCpuidLeaf = 0x0;
constexpr int ExtendedCpuidLeaf = 0x80000000;
constexpr int InvariantTscFeatureLeaf = 0x80000007;
constexpr int InvariantTscFeatureFlag = 1 << 8;
constexpr int TscFrequencyLeaf = 0x15;
constexpr int EaxRegister = 0;
constexpr int EbxRegister = 1;
constexpr int EcxRegister = 2;
constexpr int EdxRegister = 3;

double StatedCycleRateHertz() noexcept
{
	static std::atomic<double> cachedRate{0.0};

	const double cached = cachedRate.load(std::memory_order_relaxed);
	if (cached > 0.0)
	{
		return cached;
	}

	int registers[4] = {};
	__cpuid(registers, BasicCpuidLeaf);

	double rate = 0.0;
	if (registers[EaxRegister] >= TscFrequencyLeaf)
	{
		__cpuid(registers, ExtendedCpuidLeaf);
		if (registers[EaxRegister] >= InvariantTscFeatureLeaf)
		{
			__cpuid(registers, InvariantTscFeatureLeaf);
			if ((registers[EdxRegister] & InvariantTscFeatureFlag) != 0)
			{
				__cpuid(registers, TscFrequencyLeaf);
				const int denominator = registers[EaxRegister];
				const int numerator = registers[EbxRegister];
				const int crystalHertz = registers[EcxRegister];
				if (denominator != 0 && numerator != 0 && crystalHertz != 0)
				{
					rate = static_cast<double>(crystalHertz) * numerator / denominator;
				}
			}
		}
	}

	if (rate <= 0.0)
	{
		static std::atomic<bool> loggedMissingRate{false};
		if (!loggedMissingRate.exchange(true, std::memory_order_relaxed))
		{
			const auto log = hbe::Logger::Get("OS::Thread");
			log.OutError([](auto& ls)
			{ ls << "the processor states no invariant-TSC cycle rate, so cycles cannot be converted to time"; });
		}

		return 0.0;
	}

	cachedRate.store(rate, std::memory_order_relaxed);

	return rate;
}
} // namespace

uint64_t OS::GetThreadCPUCycles() noexcept
{
	ULONGLONG cycles = 0;
	if (QueryThreadCycleTime(GetCurrentThread(), &cycles) == 0)
	{
		return 0;
	}

	return static_cast<uint64_t>(cycles);
}

std::chrono::nanoseconds OS::GetThreadCPUTimeHint(uint64_t cycles) noexcept
{
	ReturnValueIf(std::chrono::nanoseconds::zero(), cycles == 0);

	const double rate = StatedCycleRateHertz();
	ReturnValueIf(std::chrono::nanoseconds::zero(), rate <= 0.0);

	const std::chrono::duration<double> seconds{static_cast<double>(cycles) / rate};

	return std::chrono::duration_cast<std::chrono::nanoseconds>(seconds);
}
}

#endif // PLATFORM_WINDOWS
