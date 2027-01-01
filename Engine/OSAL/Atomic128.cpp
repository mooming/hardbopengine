// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "Atomic128.h"

#include "Intrinsic.h"

#if defined(__clang__) || defined(__GNUC__)

#if defined(__x86_64__)
#define HBE_ATOMIC128_TARGET __attribute__((target("cx16")))
#else
#define HBE_ATOMIC128_TARGET
#endif

namespace hbe
{
namespace
{
typedef __uint128_t Word __attribute__((may_alias));

Word Pack(const Atomic128& value) noexcept
{
	return (static_cast<Word>(value.high) << 64) | value.low;
}

Atomic128 Unpack(Word word) noexcept
{
	return Atomic128{static_cast<std::uint64_t>(word), static_cast<std::uint64_t>(word >> 64)};
}
} // namespace

Atomic128 AtomicLoad128(volatile Atomic128& source) noexcept
{
	const Word loaded = __atomic_load_n(reinterpret_cast<volatile Word*>(&source), __ATOMIC_ACQUIRE);

	return Unpack(loaded);
}

HBE_ATOMIC128_TARGET
bool AtomicCompareExchange128(volatile Atomic128& destination, Atomic128& expected, Atomic128 desired) noexcept
{
	Word expectedWord = Pack(expected);
	const bool exchanged = __atomic_compare_exchange_n(reinterpret_cast<volatile Word*>(&destination), &expectedWord,
													   Pack(desired), false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
	expected = Unpack(expectedWord);

	return exchanged;
}
} // namespace hbe

#elif defined(_MSC_VER) && defined(_M_X64)

namespace hbe
{
Atomic128 AtomicLoad128(volatile Atomic128& source) noexcept
{
	__int64 comparand[2] = {0, 0};
	_InterlockedCompareExchange128(reinterpret_cast<volatile __int64*>(&source), 0, 0, comparand);

	return Atomic128{static_cast<std::uint64_t>(comparand[0]), static_cast<std::uint64_t>(comparand[1])};
}

bool AtomicCompareExchange128(volatile Atomic128& destination, Atomic128& expected, Atomic128 desired) noexcept
{
	__int64 comparand[2] = {static_cast<__int64>(expected.low), static_cast<__int64>(expected.high)};
	const bool exchanged = _InterlockedCompareExchange128(reinterpret_cast<volatile __int64*>(&destination),
														  static_cast<__int64>(desired.high),
														  static_cast<__int64>(desired.low), comparand);
	expected.low = static_cast<std::uint64_t>(comparand[0]);
	expected.high = static_cast<std::uint64_t>(comparand[1]);

	return exchanged;
}
} // namespace hbe

#else
#error "Atomic128 needs a 128-bit compare-exchange for this compiler."
#endif // defined(__clang__) || defined(__GNUC__)

#ifdef TEST_ENABLED
#include <thread>

#include "Log/Logger.h"

namespace hbe
{
void Atomic128Test::Prepare()
{
	AddTest("Exchange updates the expected value", [this](auto& ls)
	{
		Atomic128 value{1, 2};
		Atomic128 expected = AtomicLoad128(value);

		if (expected.low != 1 || expected.high != 2)
		{
			ls << "Load returned {" << expected.low << ", " << expected.high << "}, expected {1, 2}." << lferr;

			return;
		}

		if (!AtomicCompareExchange128(value, expected, Atomic128{3, 4}))
		{
			ls << "Compare-exchange refused a value it had just loaded." << lferr;

			return;
		}

		if (expected.low != 1 || expected.high != 2)
		{
			ls << "A successful exchange overwrote expected with {" << expected.low << ", " << expected.high
			   << "}, expected the pre-image {1, 2}." << lferr;

			return;
		}

		if (AtomicCompareExchange128(value, expected, Atomic128{5, 6}))
		{
			ls << "Compare-exchange accepted a stale expectation." << lferr;

			return;
		}

		if (expected.low != 3 || expected.high != 4)
		{
			ls << "A failed exchange left expected {" << expected.low << ", " << expected.high
			   << "}, expected the current {3, 4}." << lferr;
		}
	});

	AddTest("Contended exchanges lose nothing", [this](auto& ls)
	{
		constexpr int NumThreads = 4;
		constexpr int NumSteps = 100000;

		alignas(16) Atomic128 counter{0, 0};

		auto Worker = [&]()
		{
			for (int i = 0; i < NumSteps; ++i)
			{
				Atomic128 expected = AtomicLoad128(counter);
				Atomic128 desired = expected;

				if (++desired.low == 0)
				{
					++desired.high;
				}
				while (!AtomicCompareExchange128(counter, expected, desired))
				{
					desired = expected;
					if (++desired.low == 0)
					{
						++desired.high;
					}
				}
			}
		};

		std::thread threads[NumThreads];
		for (auto& thread : threads)
		{
			thread = std::thread(Worker);
		}

		for (auto& thread : threads)
		{
			thread.join();
		}

		const Atomic128 total = AtomicLoad128(counter);
		const std::uint64_t counted = static_cast<std::uint64_t>(NumThreads) * NumSteps;

		if (total.low != counted || total.high != 0)
		{
			ls << "The counter holds {" << total.low << ", " << total.high << "}, expected {" << counted
			   << ", 0}: contended 128-bit exchanges lost an update." << lferr;
		}
	});
}
} // namespace hbe
#endif // TEST_ENABLED
