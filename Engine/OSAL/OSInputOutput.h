// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include "String/StaticString.h"


namespace OS
{
class FileHandle;
class FileOpenMode;
class ProtectionMode;
class MapSyncMode;

/// API reference: docs/OSAL/OSInputOutput/index.html
bool Open(FileHandle& outHandle, hbe::StaticString filePath, FileOpenMode openMode) noexcept;
bool CreatePipe(FileHandle& readEnd, FileHandle& writeEnd) noexcept;
bool Close(FileHandle&& handle) noexcept;
bool Exist(hbe::StaticString filePath) noexcept;
bool Delete(hbe::StaticString filePath) noexcept;

size_t ReadAt(const FileHandle& handle, void* buffer, size_t size, size_t offset) noexcept;
size_t WriteAt(const FileHandle& handle, const void* buffer, size_t size, size_t offset) noexcept;
bool GetModificationTime(const FileHandle& handle, uint64_t& outNanoSecs) noexcept;

size_t Read(const FileHandle& handle, void* buffer, size_t size) noexcept;
size_t Write(const FileHandle& handle, void* buffer, size_t size) noexcept;
bool Truncate(const FileHandle& handle, size_t size) noexcept;

void* MapMemory(FileHandle& fileHandle, size_t size, ProtectionMode protection, size_t offset) noexcept;
bool MapSync(void* ptr, size_t size, MapSyncMode syncMode) noexcept;
bool UnmapMemory(void* ptr, size_t size) noexcept;
} // namespace OS

#ifdef TEST_ENABLED
#include "Test/TestCollection.h"

namespace hbe
{
class OSInputOutputTest final : public TestCollection
{
public:
	OSInputOutputTest() noexcept;

protected:
	void Prepare() override;
};
} // namespace hbe
#endif // TEST_ENABLED
