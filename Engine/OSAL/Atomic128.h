// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <cstdint>


namespace hbe
{
/// API reference: docs/OSAL/Atomic128/index.html
struct alignas(16) Atomic128 final
{
	std::uint64_t low;
	std::uint64_t high;
};

/// API reference: docs/OSAL/Atomic128/atomic-load-128.html
Atomic128 AtomicLoad128(volatile Atomic128& source) noexcept;

/// API reference: docs/OSAL/Atomic128/atomic-compare-exchange-128.html
bool AtomicCompareExchange128(volatile Atomic128& destination, Atomic128& expected, Atomic128 desired) noexcept;
} // namespace hbe

#ifdef TEST_ENABLED
#include "Test/TestCollection.h"

namespace hbe
{
class Atomic128Test final : public TestCollection
{
public:
	Atomic128Test()
		: TestCollection("Atomic128Test")
	{
	}

protected:
	void Prepare() override;
};
} // namespace hbe

#endif // TEST_ENABLED
