// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <algorithm>
#include <cstddef>
#include <utility>

#include "Core/CommonMacros.h"
#include "Core/Debug.h"
#include "Memory/DefaultAllocator.h"
#include "Memory/Memory.h"


namespace hbe
{
/// API reference: docs/Container/Deque/index.html
template <typename TElement, class TAllocator = DefaultAllocator<TElement>>
class Deque final
{
public:
	using TIndex = int;

	class Iterator final
	{
		TElement* data;
		TIndex mask;
		TIndex index;

	public:
		Iterator(TElement* inData, TIndex inMask, TIndex inIndex) noexcept
			: data(inData)
			, mask(inMask)
			, index(inIndex)
		{
		}

		TElement& operator*() const noexcept
		{
			return data[index & mask];
		}

		TElement* operator->() const noexcept
		{
			return &data[index & mask];
		}

		Iterator& operator++() noexcept
		{
			++index;

			return *this;
		}

		bool operator==(const Iterator& rhs) const noexcept
		{
			return index == rhs.index;
		}

		bool operator!=(const Iterator& rhs) const noexcept
		{
			return index != rhs.index;
		}
	};

	class ConstIterator final
	{
		const TElement* data;
		TIndex mask;
		TIndex index;

	public:
		ConstIterator(const TElement* inData, TIndex inMask, TIndex inIndex) noexcept
			: data(inData)
			, mask(inMask)
			, index(inIndex)
		{
		}

		const TElement& operator*() const noexcept
		{
			return data[index & mask];
		}

		const TElement* operator->() const noexcept
		{
			return &data[index & mask];
		}

		ConstIterator& operator++() noexcept
		{
			++index;

			return *this;
		}

		bool operator==(const ConstIterator& rhs) const noexcept
		{
			return index == rhs.index;
		}

		bool operator!=(const ConstIterator& rhs) const noexcept
		{
			return index != rhs.index;
		}
	};

	static constexpr int DefaultCapacity = 4;

private:
	TAllocator allocator;
	TIndex head;
	TIndex tail;
	TIndex count;
	TIndex mask;
	TElement* data;

public:
	Deque() noexcept
		: head(0)
		, tail(0)
		, count(0)
		, mask(DefaultCapacity - 1)
		, data(allocator.allocate(DefaultCapacity))
	{
	}

	Deque(const Deque&) = delete;

	explicit Deque(TIndex initialCapacity)
		: head(0)
		, tail(0)
		, count(0)
		, mask(DefaultCapacity - 1)
		, data(nullptr)
	{
		Reserve(initialCapacity > DefaultCapacity ? initialCapacity : DefaultCapacity);
	}

	Deque(Deque&& rhs) noexcept
		: Deque()
	{
		Swap(rhs);
	}

	~Deque()
	{
		ReturnIf(data == nullptr);

		DestroyAll();
		allocator.deallocate(data, Capacity());
	}

	Deque& operator=(const Deque&) = delete;

	Deque& operator=(Deque&& rhs) noexcept
	{
		Swap(rhs);

		return *this;
	}

	Iterator begin() noexcept
	{
		return Iterator(data, mask, head);
	}

	Iterator end() noexcept
	{
		return Iterator(data, mask, head + count);
	}

	ConstIterator begin() const noexcept
	{
		return ConstIterator(data, mask, head);
	}

	ConstIterator end() const noexcept
	{
		return ConstIterator(data, mask, head + count);
	}

	TElement& operator[](TIndex index)
	{
		FatalAssert(IsValidIndex(index));

		return data[WrapIndex(head + index)];
	}

	const TElement& operator[](TIndex index) const
	{
		FatalAssert(IsValidIndex(index));

		return data[WrapIndex(head + index)];
	}

	void PushFront(const TElement& value) noexcept
	{
		if (count == Capacity())
		{
			Grow();
		}

		head = WrapIndex(head - 1);
		new (&data[head]) TElement(value);
		++count;
	}

	void PushFront(TElement&& value) noexcept
	{
		static_assert(std::is_nothrow_move_constructible_v<TElement>, "Element move construction must not throw");

		if (count == Capacity())
		{
			Grow();
		}

		head = WrapIndex(head - 1);
		new (&data[head]) TElement(std::move(value));
		++count;
	}

	template <typename... Types>
	TElement& EmplaceFront(Types&&... args) noexcept
	{
		if (count == Capacity())
		{
			Grow();
		}

		head = WrapIndex(head - 1);
		auto* ptr = new (&data[head]) TElement(std::forward<Types>(args)...);
		++count;

		return *ptr;
	}

	void PushBack(const TElement& value) noexcept
	{
		if (count == Capacity())
		{
			Grow();
		}

		new (&data[tail]) TElement(value);
		tail = WrapIndex(tail + 1);
		++count;
	}

	void PushBack(TElement&& value) noexcept
	{
		static_assert(std::is_nothrow_move_constructible_v<TElement>, "Element move construction must not throw");

		if (count == Capacity())
		{
			Grow();
		}

		new (&data[tail]) TElement(std::move(value));
		tail = WrapIndex(tail + 1);
		++count;
	}

	template <typename... Types>
	TElement& EmplaceBack(Types&&... args) noexcept
	{
		if (count == Capacity())
		{
			Grow();
		}

		auto* ptr = new (&data[tail]) TElement(std::forward<Types>(args)...);
		tail = WrapIndex(tail + 1);
		++count;

		return *ptr;
	}

	void PopFront() noexcept
	{
		static_assert(std::is_nothrow_destructible_v<TElement>, "Element destruction must not throw");

		FatalAssert(!IsEmpty());
		data[head].~TElement();
		head = WrapIndex(head + 1);
		--count;
	}

	void PopBack() noexcept
	{
		FatalAssert(!IsEmpty());
		tail = WrapIndex(tail - 1);
		data[tail].~TElement();
		--count;
	}

	TElement& Front() noexcept
	{
		FatalAssert(!IsEmpty());

		return data[head];
	}

	const TElement& Front() const noexcept
	{
		FatalAssert(!IsEmpty());

		return data[head];
	}

	TElement& Back() noexcept
	{
		FatalAssert(!IsEmpty());

		return data[WrapIndex(tail - 1)];
	}

	const TElement& Back() const noexcept
	{
		FatalAssert(!IsEmpty());

		return data[WrapIndex(tail - 1)];
	}

	[[nodiscard]] TIndex Size() const noexcept
	{
		return count;
	}

	[[nodiscard]] TIndex Capacity() const noexcept
	{
		return mask + 1;
	}

	[[nodiscard]] bool IsEmpty() const noexcept
	{
		return count == 0;
	}

	[[nodiscard]] bool IsValidIndex(TIndex index) const noexcept
	{
		return index >= 0 && index < count;
	}

	void Clear() noexcept
	{
		DestroyAll();
		head = 0;
		tail = 0;
		count = 0;
	}

	void Reserve(TIndex newCapacity) noexcept
	{
		if (newCapacity <= Capacity())
			return;

		auto newMask = Capacity() - 1;
		while (newMask + 1 < newCapacity)
		{
			newMask = (newMask + 1) * 2 - 1;
		}

		auto newSize = newMask + 1;
		auto* newData = allocator.allocate(newSize);

		for (TIndex i = 0; i < count; ++i)
		{
			auto srcIdx = WrapIndex(head + i);
			new (&newData[i]) TElement(std::move(data[srcIdx]));
			data[srcIdx].~TElement();
		}

		if (data != nullptr)
		{
			allocator.deallocate(data, Capacity());
		}

		data = newData;
		head = 0;
		tail = count;
		mask = static_cast<TIndex>(newMask);
	}

	void Swap(Deque& rhs) noexcept
	{
		std::swap(head, rhs.head);
		std::swap(tail, rhs.tail);
		std::swap(count, rhs.count);
		std::swap(mask, rhs.mask);
		std::swap(data, rhs.data);
	}

	TIndex WrapIndex(TIndex index) const noexcept
	{
		return index & mask;
	}

	void Grow() noexcept
	{
		auto newCapacity = std::max(DefaultCapacity, Capacity() * 2);
		Reserve(newCapacity);
	}

	void DestroyAll() noexcept
	{
		for (TIndex i = 0; i < count; ++i)
		{
			auto idx = WrapIndex(head + i);
			data[idx].~TElement();
		}
	}
};
} // namespace hbe

#ifdef TEST_ENABLED
#include "Test/TestCollection.h"

namespace hbe
{
class DequeTest : public TestCollection
{
public:
	DequeTest()
		: TestCollection("DequeTest")
	{
	}

protected:
	void Prepare() override;
};
} // namespace hbe
#endif // TEST_ENABLED
