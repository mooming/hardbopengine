// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <atomic>
#include <cstdint>

#include "OSAL/Atomic128.h"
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
	static_assert(sizeof(T*) == 8, "The tagged head needs a 64-bit node pointer.");

	struct TaggedHead
	{
		T* node;
		std::uint64_t tag;
	};

	mutable Atomic128 head;

public:
	AtomicStackView() noexcept
		: head{0, 0}
	{
	}

	~AtomicStackView() = default;

	AtomicStackView(const AtomicStackView&) = delete;
	AtomicStackView& operator=(const AtomicStackView&) = delete;

	void Push(T& newItem) noexcept
	{
		Atomic128 expected = AtomicLoad128(head);
		TaggedHead current = Unpack(expected);
		newItem.next.store(current.node, std::memory_order_relaxed);

		Atomic128 desired = Pack(TaggedHead{&newItem, current.tag + 1});
		while (!AtomicCompareExchange128(head, expected, desired))
		{
			current = Unpack(expected);
			newItem.next.store(current.node, std::memory_order_relaxed);
			desired = Pack(TaggedHead{&newItem, current.tag + 1});
		}
	}

	T* Pop() noexcept
	{
		Atomic128 expected = AtomicLoad128(head);
		TaggedHead current = Unpack(expected);
		if (current.node == nullptr)
		{
			return nullptr;
		}

		Atomic128 desired = Pack(TaggedHead{current.node->next.load(std::memory_order_acquire), current.tag + 1});
		while (!AtomicCompareExchange128(head, expected, desired))
		{
			current = Unpack(expected);
			if (current.node == nullptr)
			{
				return nullptr;
			}

			desired = Pack(TaggedHead{current.node->next.load(std::memory_order_acquire), current.tag + 1});
		}

		return current.node;
	}

	[[nodiscard]] bool IsEmpty() const noexcept
	{
		return Unpack(AtomicLoad128(head)).node == nullptr;
	}

private:
	static Atomic128 Pack(const TaggedHead& tagged) noexcept
	{
		return Atomic128{reinterpret_cast<std::uint64_t>(tagged.node), tagged.tag};
	}

	static TaggedHead Unpack(const Atomic128& word) noexcept
	{
		return TaggedHead{reinterpret_cast<T*>(word.low), word.high};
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
