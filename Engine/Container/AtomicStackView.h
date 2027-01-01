// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <atomic>

#include "OSAL/Intrinsic.h"

namespace hbe
{
template <typename T>
concept CNext = requires(T t) { t.next; };

/// API reference: docs/Container/AtomicStackView/index.html
template <CNext T>
class AtomicStackView final
{
public:
	using Iterator = T*;
	using ConstIterator = const T*;

private:
	static_assert(std::atomic<T*>::is_always_lock_free,
				  "The speicified type is not always lock free on this platfrom.");
	std::atomic<T*> top;

public:
	AtomicStackView() noexcept
		: top(nullptr)
	{
	}

	~AtomicStackView() = default;

	void Push(T& newItem) noexcept
	{
		T* expected = top.load(std::memory_order_relaxed);
		newItem.next.store(expected, std::memory_order_relaxed);

		while (!top.compare_exchange_weak(expected, &newItem, std::memory_order_release, std::memory_order_relaxed))
		{
			newItem.next.store(expected, std::memory_order_relaxed);
		}
	}

	T* Pop() noexcept
	{
		T* node = top.load(std::memory_order_acquire);
		if (unlikely(node == nullptr))
		{
			return nullptr;
		}

		while (!top.compare_exchange_weak(node, node->next.load(std::memory_order_acquire),
										  std::memory_order_acq_rel, std::memory_order_acquire))
		{
			if (node == nullptr)
			{
				return nullptr;
			}
		}

		return node;
	}

	[[nodiscard]] bool IsEmpty() const noexcept
	{
		return top.load(std::memory_order_relaxed) == nullptr;
	}
};
} // namespace hbe

#ifdef TEST_ENABLED
#include "Test/TestCollection.h"

namespace hbe
{
class AtomicStackViewTest : public TestCollection
{
public:
	AtomicStackViewTest()
		: TestCollection("AtomicStackViewTest")
	{
	}

protected:
	void Prepare() override;
};
} // namespace hbe

#endif // TEST_ENABLED
