// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "Config/BuildConfig.h"
#include "Core/CommonMacros.h"
#include "Core/Debug.h"
#include "Intrinsic.h"
#include "Log/Logger.h"
#include "OSFileHandle.h"
#include "OSInputOutput.h"

#if PLATFORM_WINDOWS
#include <windows.h>

namespace OS
{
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
	ReturnIf(data == nullptr);

	Close(std::move(*this));
}

size_t FileHandle::GetFileSize() const noexcept
{
	if (unlikely(data == nullptr))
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

	LARGE_INTEGER fileSize{};
	if (unlikely(GetFileSizeEx(static_cast<HANDLE>(data), &fileSize) == FALSE))
		return 0;

	return static_cast<size_t>(fileSize.QuadPart);
}

bool FileHandle::IsValid() const noexcept
{
	return data != nullptr;
}

void FileHandle::Invalidate() noexcept
{
	data = nullptr;
}
} // namespace OS

#endif // PLATFORM_WINDOWS
