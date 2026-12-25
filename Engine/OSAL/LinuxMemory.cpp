// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "OSMemory.h"

#if PLATFORM_LINUX
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <malloc.h>
#include <sys/mman.h>
#include <unistd.h>

#include "Core/Debug.h"
#include "Intrinsic.h"

size_t OS::GetAllocSize(void* ptr) noexcept
{
	return malloc_usable_size(ptr);
}

size_t OS::GetPageSize() noexcept
{
	return sysconf(_SC_PAGESIZE);
}

size_t OS::GetPhysicalMemorySize() noexcept
{
	const long pageCount = sysconf(_SC_PHYS_PAGES);
	const long pageSize = sysconf(_SC_PAGESIZE);

	if (unlikely(pageCount < 0 || pageSize < 0))
	{
		return 0;
	}

	return static_cast<size_t>(pageCount) * static_cast<size_t>(pageSize);
}

void* OS::VirtualAlloc(size_t size)
{
	auto ptr = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

	return ptr;
}

void OS::VirtualFree(void* address, std::size_t size) noexcept
{
	munmap(address, size);
}

bool OS::IsValidAllocation(void* ptr) noexcept
{
	return ptr != nullptr && ptr != reinterpret_cast<void*>(-1);
}

void OS::ProtectMemory(void* address, size_t n) noexcept
{
	auto result = mprotect(address, n, PROT_NONE);

	if (unlikely(result != 0))
	{
		using namespace std;
		cerr << "[OS::ProtectMemory] address = " << address << ", n = " << n << " : " << strerror(errno) << endl;

		hbe::Assert(false);
	}
}

#endif // PLATFORM_LINUX
