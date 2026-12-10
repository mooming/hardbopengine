// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "Log/Logger.h"
#include "OSThread.h"

#if PLATFORM_WINDOWS
#if !defined(_M_AMD64)
#error "The cycle rate reads x86-64 CPUID; an ARM64 Windows needs the generic timer's frequency or a verified calibration instead."
#endif // !_M_AMD64

#include <windows.h>
#include <atomic>
#include <cmath>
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
constexpr uint64_t CalibrationSpinIterations = 40000000ULL;
constexpr uint64_t SinkModulus = 7U;
constexpr double RateAgreementTolerance = 0.02;

double CalibrateCycleRateHertz() noexcept
{
	LARGE_INTEGER frequency{};
	if (QueryPerformanceFrequency(&frequency) == 0 || frequency.QuadPart <= 0)
	{
		return 0.0;
	}

	ULONGLONG startCycles = 0;
	ULONGLONG endCycles = 0;
	LARGE_INTEGER startCounter{};
	LARGE_INTEGER endCounter{};

	if (QueryThreadCycleTime(GetCurrentThread(), &startCycles) == 0)
	{
		return 0.0;
	}

	if (QueryPerformanceCounter(&startCounter) == 0)
	{
		return 0.0;
	}

	volatile uint64_t sink = 0;
	for (uint64_t counter = 0; counter < CalibrationSpinIterations; ++counter)
	{
		sink += counter % SinkModulus;
	}

	if (QueryThreadCycleTime(GetCurrentThread(), &endCycles) == 0)
	{
		return 0.0;
	}

	if (QueryPerformanceCounter(&endCounter) == 0)
	{
		return 0.0;
	}

	const double seconds =
			static_cast<double>(endCounter.QuadPart - startCounter.QuadPart) / static_cast<double>(frequency.QuadPart);

	return seconds > 0.0 ? static_cast<double>(endCycles - startCycles) / seconds : 0.0;
}

double ComputeCycleRateHertz() noexcept
{
	int registers[4] = {};
	__cpuid(registers, BasicCpuidLeaf);
	double statedRate = 0.0;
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
					statedRate = static_cast<double>(crystalHertz) * numerator / denominator;
				}
			}
		}
	}

	const double measuredRate = CalibrateCycleRateHertz();
	if (statedRate <= 0.0 && measuredRate <= 0.0)
	{
		static std::atomic<bool> loggedEmptyRate{false};
		if (!loggedEmptyRate.exchange(true, std::memory_order_relaxed))
		{
			const auto log = hbe::Logger::Get("OS::Thread");
			log.OutError([](auto& ls)
			{
				ls << "no cycle rate is stated by the processor and the calibration could not measure one;"
				   << " thread CPU time charges nothing";
			});
		}

		return 0.0;
	}

	if (statedRate <= 0.0)
	{
		return measuredRate;
	}

	if (measuredRate <= 0.0)
	{
		const auto log = hbe::Logger::Get("OS::Thread");
		log.OutError([](auto& ls)
		{ ls << "the calibration could not measure a rate; the processor's stated rate is used unverified"; });

		return statedRate;
	}

	if (std::abs(measuredRate - statedRate) / statedRate > RateAgreementTolerance)
	{
		const auto log = hbe::Logger::Get("OS::Thread");
		log.OutError([](auto& ls)
		{
			ls << "the processor's stated cycle rate disagrees with the measurement;"
			   << " the measurement wins because it is self-consistent for the counter it converts";
		});

		return measuredRate;
	}

	return statedRate;
}

double GetCycleRateHertz() noexcept
{
	static std::atomic<double> cachedRate{0.0};

	const double cached = cachedRate.load(std::memory_order_relaxed);
	if (cached > 0.0)
	{
		return cached;
	}

	const double rate = ComputeCycleRateHertz();
	if (rate > 0.0)
	{
		cachedRate.store(rate, std::memory_order_relaxed);
	}

	return rate;
}
} // namespace

void OS::WarmThreadCPUTime() noexcept
{
	(void) GetCycleRateHertz();
}

std::chrono::nanoseconds OS::GetThreadCPUTime() noexcept
{
	ULONGLONG cycles = 0;
	if (QueryThreadCycleTime(GetCurrentThread(), &cycles) == 0)
	{
		return std::chrono::nanoseconds::zero();
	}

	const double rate = GetCycleRateHertz();
	if (rate <= 0.0)
	{
		return std::chrono::nanoseconds::zero();
	}

	const std::chrono::duration<double> seconds{cycles / rate};

	return std::chrono::duration_cast<std::chrono::nanoseconds>(seconds);
}

#endif // PLATFORM_WINDOWS
