// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "Config/BuildConfig.h"
#include "Core/CommonMacros.h"
#include "Core/Debug.h"
#include "Intrinsic.h"
#include "Log/Logger.h"
#include "OSFileHandle.h"
#include "OSInputOutput.h"

#if PLATFORM_OSX
#include <sys/stat.h>

namespace OS
{
namespace
{
int GetHandle(const FileHandle& handle)
{
	auto& fd = reinterpret_cast<const int&>(handle.data);

	return fd;
}

void SetHandle(FileHandle& outHandle, int fd)
{
	int& data = reinterpret_cast<int&>(outHandle.data);
	data = fd;
}
} // namespace

FileHandle::FileHandle()
{
	Invalidate();
}

FileHandle::FileHandle(FileHandle&& rhs) noexcept
	: data(rhs.data)
{
	rhs.Invalidate();
}

FileHandle& FileHandle::operator=(FileHandle&& rhs) noexcept
{
	if (this == &rhs)
	{
		return *this;
	}

	if (IsValid())
	{
		Close(std::move(*this));
	}

	data = rhs.data;
	rhs.Invalidate();

	return *this;
}

FileHandle::~FileHandle()
{
	ReturnIf(GetHandle(*this) < 0);

	Close(std::move(*this));
}

size_t FileHandle::GetFileSize() const noexcept
{
	auto fd = GetHandle(*this);
	if (unlikely(fd < 0))
	{
		static auto log = hbe::Logger::Get("OS::FileHandle");
		log.OutWarning([](auto& ls)
		{
#if DEV_BUILD || DEBUG_BUILD
			hbe::FatalAssert(false, "The file size was queried on an invalid handle.");
#endif // DEV_BUILD || DEBUG_BUILD
			ls << "GetFileSize called on an invalid file handle.";
		});

		return 0;
	}

	struct stat statValue;
	int result = fstat(fd, &statValue);

	if (unlikely(result != 0))
		return 0;

	static_assert(sizeof(size_t) == sizeof(statValue.st_size));

	return statValue.st_size;
}

bool FileHandle::IsValid() const noexcept
{
	auto fd = GetHandle(*this);

	return fd >= 0;
}

void FileHandle::Invalidate() noexcept
{
	SetHandle(*this, -1);
}
} // namespace OS
#endif // PLATFORM_OSX
