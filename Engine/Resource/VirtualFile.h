// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>

#include "HSTL/HVector.h"
#include "OSAL/OSFileHandle.h"
#include "String/String.h"


namespace hbe
{
/// API reference: docs/Resource/ERefreshPolicy/index.html
enum class ERefreshPolicy : unsigned char
{
	VerifyChunks,
	AssumeAppend,
};

/// API reference: docs/Resource/VirtualFile/index.html
class VirtualFile final
{
public:
	using ChunkIndex = size_t;
	using OffsetType = size_t;

	struct ChunkInfo final
	{
		OffsetType offset = 0;
		OffsetType size = 0;
		bool isLoaded = false;
		bool isDirty = false;
		uint64_t lastUsedNanoSecs = 0;
		ChunkIndex lruPrev = InvalidChunkIndex;
		ChunkIndex lruNext = InvalidChunkIndex;
	};

	static constexpr size_t MinChunkBytes = 4096;
	static constexpr size_t MaxChunkBytes = 4 * 1024 * 1024;
	static constexpr size_t DefaultCacheBytes = 16 * 1024 * 1024;
	static constexpr size_t LadderDivisor = 1024;
	static constexpr ChunkIndex InvalidChunkIndex = static_cast<ChunkIndex>(-1);

private:
	OS::FileHandle handle;
	size_t baseChunkBytes;
	size_t cacheBytes;
	size_t chunkSize;
	OffsetType fileSize;
	uint64_t modificationTime;
	size_t loadedBytes;
	bool rebuilt;
	ChunkIndex lruFront;
	ChunkIndex lruBack;
	HVector<ChunkInfo> chunks;
	HVector<HVector<char>> chunkDatas;

public:
	VirtualFile() noexcept;
	VirtualFile(VirtualFile&& rhs) noexcept;
	VirtualFile& operator=(VirtualFile&& rhs) noexcept;
	VirtualFile(const VirtualFile&) = delete;
	VirtualFile& operator=(const VirtualFile&) = delete;
	~VirtualFile();

	bool Open(StaticString filePath, size_t chunkBytes = MinChunkBytes, size_t cacheBytes = DefaultCacheBytes);
	void Close();

	[[nodiscard]] bool IsOpen() const noexcept;
	[[nodiscard]] size_t GetSize() const noexcept;
	[[nodiscard]] size_t GetLoadedBytes() const noexcept;
	[[nodiscard]] size_t GetChunkSize() const noexcept;
	[[nodiscard]] size_t GetChunkCount() const noexcept;
	[[nodiscard]] bool WasRebuilt() const noexcept;

	size_t Read(OffsetType offset, void* outBuffer, size_t bytes);
	size_t Write(OffsetType offset, const void* data, size_t bytes);
	bool Flush();
	size_t Refresh(ERefreshPolicy policy);
	std::size_t SunsetIdleChunks(uint64_t idleNanoSecs);

private:
	void BuildTable();
	[[nodiscard]] ChunkIndex FindChunk(OffsetType offset) const noexcept;
	[[nodiscard]] HVector<char>& GetChunkData(ChunkIndex index);
	void LoadChunk(ChunkIndex index);
	void UnloadChunk(ChunkIndex index) noexcept;
	[[nodiscard]] bool EvictLruBack() noexcept;
	[[nodiscard]] uint64_t NowNanoSecs() const noexcept;
	void TouchLru(ChunkIndex index) noexcept;
	void UnlinkLru(ChunkIndex index) noexcept;
	void ExtendToFit(OffsetType requiredSize);
	void SplitChunk(ChunkIndex index);
	[[nodiscard]] bool FlushChunk(ChunkIndex index);
	void AppendGrowth(OffsetType growth);
};
} // namespace hbe

#ifdef TEST_ENABLED
#include "Test/TestCollection.h"

namespace hbe
{
class VirtualFileTest final : public TestCollection
{
public:
	VirtualFileTest() noexcept;

protected:
	void Prepare() override;
};
} // namespace hbe
#endif // TEST_ENABLED
