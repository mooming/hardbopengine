// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "Log/Logger.h"
#include "OSThread.h"

#if PLATFORM_WINDOWS
#include <Windows.h>
#include <intrin.h>

#if !defined(_M_AMD64)
#error "The cycle rate reads x86-64 CPUID; an ARM64 Windows needs the generic timer's frequency or a verified calibration instead."
#endif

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

double GetCycleRateHertz() noexcept
{
	static const double rate = []
	{
		int registers[4] = {};
		__cpuid(registers, BasicCpuidLeaf);
		if (registers[EaxRegister] < TscFrequencyLeaf)
		{
			return CalibrateCycleRateHertz();
		}

		__cpuid(registers, ExtendedCpuidLeaf);
		if (registers[EaxRegister] < InvariantTscFeatureLeaf)
		{
			return CalibrateCycleRateHertz();
		}

		__cpuid(registers, InvariantTscFeatureLeaf);
		if ((registers[EdxRegister] & InvariantTscFeatureFlag) == 0)
		{
			return CalibrateCycleRateHertz();
		}

		__cpuid(registers, TscFrequencyLeaf);
		const int denominator = registers[EaxRegister];
		const int numerator = registers[EbxRegister];
		const int crystalHertz = registers[EcxRegister];
		if (denominator == 0 || numerator == 0 || crystalHertz == 0)
		{
			return CalibrateCycleRateHertz();
		}

		return static_cast<double>(crystalHertz) * numerator / denominator;
	}();

	return rate;
}
} // namespace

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
