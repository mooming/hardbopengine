// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "VirtualFile.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <thread>
#include <cstring>

#include "Core/CommonMacros.h"
#include "Log/Logger.h"
#include "OSAL/OSFileOpenMode.h"
#include "OSAL/OSInputOutput.h"
#include "String/StringUtil.h"


namespace
{
size_t RoundUpToPowerOfTwo(size_t value) noexcept
{
	size_t result = 1;
	while (result < value)
	{
		result <<= 1;
	}

	return result;
}

size_t LadderStepFor(size_t fileSize, size_t baseChunkBytes) noexcept
{
	using namespace hbe;

	const size_t floor = std::clamp(baseChunkBytes, VirtualFile::MinChunkBytes, VirtualFile::MaxChunkBytes);
	const size_t ideal = std::max(fileSize / VirtualFile::LadderDivisor, static_cast<size_t>(1));

	return std::clamp(RoundUpToPowerOfTwo(ideal), floor, VirtualFile::MaxChunkBytes);
}
} // namespace

namespace hbe
{
VirtualFile::VirtualFile() noexcept
	: handle()
	, baseChunkBytes(MinChunkBytes)
	, cacheBytes(DefaultCacheBytes)
	, chunkSize(MinChunkBytes)
	, fileSize(0)
	, modificationTime(0)
	, loadedBytes(0)
	, rebuilt(false)
	, lruFront(InvalidChunkIndex)
	, lruBack(InvalidChunkIndex)
	, chunks()
	, chunkDatas()
{
}

VirtualFile::VirtualFile(VirtualFile&& rhs) noexcept
	: handle(std::move(rhs.handle))
	, baseChunkBytes(rhs.baseChunkBytes)
	, cacheBytes(rhs.cacheBytes)
	, chunkSize(rhs.chunkSize)
	, fileSize(rhs.fileSize)
	, modificationTime(rhs.modificationTime)
	, loadedBytes(rhs.loadedBytes)
	, lruFront(rhs.lruFront)
	, lruBack(rhs.lruBack)
	, chunks(std::move(rhs.chunks))
	, chunkDatas(std::move(rhs.chunkDatas))
{
	rhs.baseChunkBytes = MinChunkBytes;
	rhs.cacheBytes = DefaultCacheBytes;
	rhs.chunkSize = MinChunkBytes;
	rhs.fileSize = 0;
	rhs.modificationTime = 0;
	rhs.loadedBytes = 0;
	rhs.rebuilt = false;
	rhs.lruFront = InvalidChunkIndex;
	rhs.lruBack = InvalidChunkIndex;
}

VirtualFile& VirtualFile::operator=(VirtualFile&& rhs) noexcept
{
	if (this == &rhs)
	{
		return *this;
	}

	Close();

	handle = std::move(rhs.handle);
	baseChunkBytes = rhs.baseChunkBytes;
	cacheBytes = rhs.cacheBytes;
	chunkSize = rhs.chunkSize;
	fileSize = rhs.fileSize;
	modificationTime = rhs.modificationTime;
	loadedBytes = rhs.loadedBytes;
	rebuilt = rhs.rebuilt;
	lruFront = rhs.lruFront;
	lruBack = rhs.lruBack;
	chunks = std::move(rhs.chunks);
	chunkDatas = std::move(rhs.chunkDatas);

	rhs.baseChunkBytes = MinChunkBytes;
	rhs.cacheBytes = DefaultCacheBytes;
	rhs.chunkSize = MinChunkBytes;
	rhs.fileSize = 0;
	rhs.modificationTime = 0;
	rhs.loadedBytes = 0;
	rhs.rebuilt = false;
	rhs.lruFront = InvalidChunkIndex;
	rhs.lruBack = InvalidChunkIndex;

	return *this;
}

VirtualFile::~VirtualFile()
{
	Close();
}

bool VirtualFile::Open(StaticString filePath, size_t chunkBytes, size_t cacheBytes)
{
	if (handle.IsValid())
	{
		Close();
	}

	OS::FileOpenMode openMode;
	openMode.SetReadWrite();
	openMode.SetCreate();

	if (!OS::Open(handle, filePath, openMode))
	{
		return false;
	}

	baseChunkBytes = std::clamp(chunkBytes, MinChunkBytes, MaxChunkBytes);
	this->cacheBytes = std::max(cacheBytes, baseChunkBytes);
	fileSize = handle.GetFileSize();
	chunkSize = LadderStepFor(fileSize, baseChunkBytes);
	modificationTime = 0;
	OS::GetModificationTime(handle, modificationTime);

	BuildTable();

	return true;
}

void VirtualFile::Close()
{
	if (!handle.IsValid())
	{
		return;
	}

	Flush();
	OS::Close(std::move(handle));

	fileSize = 0;
	modificationTime = 0;
	loadedBytes = 0;
	lruFront = InvalidChunkIndex;
	lruBack = InvalidChunkIndex;
	chunks.clear();
	chunkDatas.clear();
}

bool VirtualFile::IsOpen() const noexcept
{
	return handle.IsValid();
}

size_t VirtualFile::GetSize() const noexcept
{
	return fileSize;
}

size_t VirtualFile::GetLoadedBytes() const noexcept
{
	return loadedBytes;
}

size_t VirtualFile::GetChunkSize() const noexcept
{
	return chunkSize;
}

size_t VirtualFile::GetChunkCount() const noexcept
{
	return chunks.size();
}

bool VirtualFile::WasRebuilt() const noexcept
{
	return rebuilt;
}

size_t VirtualFile::Read(OffsetType offset, void* outBuffer, size_t bytes)
{
	using namespace StringUtil;
	static auto log = Logger::Get(ToFunctionName(__PRETTY_FUNCTION__));

	if (unlikely(!IsOpen()))
	{
		log.OutWarning([](auto& ls) { ls << "The file is not open."; });
		return 0;
	}

	if (unlikely(outBuffer == nullptr || bytes == 0))
	{
		return 0;
	}

	if (unlikely(offset >= fileSize))
	{
		return 0;
	}

	const size_t wanted = std::min(bytes, fileSize - offset);
	size_t copied = 0;

	while (copied < wanted)
	{
		const ChunkIndex index = FindChunk(offset + copied);
		const ChunkInfo& chunk = chunks[index];
		const HVector<char>& chunkData = GetChunkData(index);

		const OffsetType local = offset + copied - chunk.offset;
		const size_t take = std::min(wanted - copied, chunk.size - local);
		std::memcpy(static_cast<char*>(outBuffer) + copied, chunkData.data() + local, take);
		copied += take;
	}

	return copied;
}

size_t VirtualFile::Write(OffsetType offset, const void* data, size_t bytes)
{
	using namespace StringUtil;
	static auto log = Logger::Get(ToFunctionName(__PRETTY_FUNCTION__));

	if (unlikely(!IsOpen()))
	{
		log.OutWarning([](auto& ls) { ls << "The file is not open."; });
		return 0;
	}

	if (unlikely(data == nullptr || bytes == 0))
	{
		return 0;
	}

	const OffsetType requiredSize = offset + bytes;
	if (requiredSize > fileSize)
	{
		const size_t newStep = LadderStepFor(requiredSize, baseChunkBytes);
		if (newStep != chunkSize)
		{
			Flush();
			chunkSize = newStep;
			BuildTable();
		}

		ExtendToFit(requiredSize);
	}

	size_t written = 0;

	while (written < bytes)
	{
		const ChunkIndex index = FindChunk(offset + written);
		ChunkInfo& chunk = chunks[index];
		HVector<char>& chunkData = GetChunkData(index);

		const OffsetType local = offset + written - chunk.offset;
		const size_t take = std::min(bytes - written, chunk.size - local);
		std::memcpy(chunkData.data() + local, static_cast<const char*>(data) + written, take);
		chunk.isDirty = true;
		written += take;
	}

	while (chunks.back().size > 2 * chunkSize)
	{
		SplitChunk(chunks.size() - 1);
	}

	return written;
}

bool VirtualFile::Flush()
{
	if (!IsOpen())
	{
		return false;
	}

	bool success = true;

	for (ChunkIndex index = 0; index < chunks.size(); ++index)
	{
		if (chunks[index].isDirty)
		{
			success = FlushChunk(index) && success;
		}
	}

	return success;
}

size_t VirtualFile::SunsetIdleChunks(uint64_t idleNanoSecs)
{
	const uint64_t now = NowNanoSecs();
	std::size_t released = 0;
	ChunkIndex index = lruBack;

	while (index != InvalidChunkIndex)
	{
		const ChunkInfo& chunk = chunks[index];

		if (now - chunk.lastUsedNanoSecs < idleNanoSecs)
		{
			break;
		}

		const ChunkIndex previous = chunk.lruPrev;

		if (chunk.isLoaded && !chunk.isDirty && chunk.offset + chunk.size <= fileSize)
		{
			UnloadChunk(index);
			++released;
		}

		index = previous;
	}

	return released;
}

size_t VirtualFile::Refresh(ERefreshPolicy policy)
{
	if (!IsOpen())
	{
		return 0;
	}

	Flush();

	const size_t diskSize = handle.GetFileSize();
	uint64_t diskTime = 0;
	OS::GetModificationTime(handle, diskTime);

	if (diskSize == fileSize && diskTime == modificationTime)
	{
		rebuilt = false;

		return fileSize;
	}

	if (policy == ERefreshPolicy::AssumeAppend && diskSize > fileSize)
	{
		AppendGrowth(diskSize - fileSize);
		fileSize = diskSize;
		modificationTime = diskTime;
		rebuilt = false;

		return fileSize;
	}

	rebuilt = true;
	fileSize = diskSize;
	modificationTime = diskTime;
	chunkSize = LadderStepFor(fileSize, baseChunkBytes);
	BuildTable();

	return fileSize;
}

void VirtualFile::BuildTable()
{
	chunks.clear();
	chunkDatas.clear();
	loadedBytes = 0;
	lruFront = InvalidChunkIndex;
	lruBack = InvalidChunkIndex;

	OffsetType offset = 0;
	size_t remaining = fileSize;

	while (remaining > 0)
	{
		const OffsetType size = std::min(chunkSize, remaining);
		chunks.push_back(ChunkInfo {offset, size, false, false, InvalidChunkIndex, InvalidChunkIndex});
		chunkDatas.emplace_back();
		offset += size;
		remaining -= size;
	}
}

VirtualFile::ChunkIndex VirtualFile::FindChunk(OffsetType offset) const noexcept
{
	ChunkIndex low = 0;
	ChunkIndex high = chunks.size();

	while (low + 1 < high)
	{
		const ChunkIndex mid = low + (high - low) / 2;

		if (chunks[mid].offset <= offset)
		{
			low = mid;
		}
		else
		{
			high = mid;
		}
	}

	return low;
}

HVector<char>& VirtualFile::GetChunkData(ChunkIndex index)
{
	ChunkInfo& chunk = chunks[index];

	if (!chunk.isLoaded)
	{
		LoadChunk(index);
	}

	TouchLru(index);

	return chunkDatas[index];
}

void VirtualFile::LoadChunk(ChunkIndex index)
{
	using namespace StringUtil;
	static auto log = Logger::Get(ToFunctionName(__PRETTY_FUNCTION__));

	ChunkInfo& chunk = chunks[index];
	HVector<char>& chunkData = chunkDatas[index];

	chunkData.resize(chunk.size);
	const size_t readBytes = OS::ReadAt(handle, chunkData.data(), chunk.size, chunk.offset);

	if (unlikely(readBytes < chunk.size))
	{
		log.OutWarning([index, expected = chunk.size, readBytes](auto& ls)
		{ ls << "Chunk " << index << " short read. " << expected << " expected, " << readBytes << " read."; });

		std::memset(chunkData.data() + readBytes, 0, chunk.size - readBytes);
	}

	chunk.isLoaded = true;
	loadedBytes += chunk.size;
	TouchLru(index);

	while (loadedBytes > cacheBytes && EvictLruBack())
		;
}

void VirtualFile::UnloadChunk(ChunkIndex index) noexcept
{
	ChunkInfo& chunk = chunks[index];

	if (!chunk.isLoaded)
	{
		return;
	}

	UnlinkLru(index);
	loadedBytes -= chunk.size;
	chunk.isLoaded = false;
	chunkDatas[index].clear();
}

bool VirtualFile::EvictLruBack() noexcept
{
	if (lruFront == lruBack)
	{
		return false;
	}

	ChunkIndex index = lruBack;

	while (index != InvalidChunkIndex)
	{
		if (!chunks[index].isDirty)
		{
			UnloadChunk(index);
			return true;
		}

		index = chunks[index].lruPrev;
	}

	return false;
}

uint64_t VirtualFile::NowNanoSecs() const noexcept
{
	return static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
}

void VirtualFile::TouchLru(ChunkIndex index) noexcept
{
	chunks[index].lastUsedNanoSecs = NowNanoSecs();

	if (lruFront == index)
	{
		return;
	}

	ChunkInfo& chunk = chunks[index];

	if (lruBack == index || chunk.lruPrev != InvalidChunkIndex || chunk.lruNext != InvalidChunkIndex)
	{
		UnlinkLru(index);
	}

	chunk.lruPrev = InvalidChunkIndex;
	chunk.lruNext = lruFront;

	if (lruFront != InvalidChunkIndex)
	{
		chunks[lruFront].lruPrev = index;
	}

	lruFront = index;

	if (lruBack == InvalidChunkIndex)
	{
		lruBack = index;
	}
}

void VirtualFile::UnlinkLru(ChunkIndex index) noexcept
{
	ChunkInfo& chunk = chunks[index];

	if (chunk.lruPrev != InvalidChunkIndex)
	{
		chunks[chunk.lruPrev].lruNext = chunk.lruNext;
	}
	else
	{
		lruFront = chunk.lruNext;
	}

	if (chunk.lruNext != InvalidChunkIndex)
	{
		chunks[chunk.lruNext].lruPrev = chunk.lruPrev;
	}
	else
	{
		lruBack = chunk.lruPrev;
	}

	chunk.lruPrev = InvalidChunkIndex;
	chunk.lruNext = InvalidChunkIndex;
}

void VirtualFile::ExtendToFit(OffsetType requiredSize)
{
	if (requiredSize <= fileSize)
	{
		return;
	}

	const size_t additional = requiredSize - fileSize;

	if (chunks.empty())
	{
		OffsetType offset = 0;
		size_t remaining = additional;

		while (remaining > 0)
		{
			const OffsetType size = std::min(chunkSize, remaining);
			chunks.push_back(ChunkInfo {offset, size, false, false, InvalidChunkIndex, InvalidChunkIndex});
			chunkDatas.emplace_back();
			offset += size;
			remaining -= size;
		}
	}
	else
	{
		ChunkInfo& last = chunks.back();
		const OffsetType oldSize = last.size;
		last.size += additional;
		last.isDirty = true;

		if (last.isLoaded)
		{
			HVector<char>& chunkData = chunkDatas.back();
			chunkData.resize(last.size);
			std::memset(chunkData.data() + oldSize, 0, additional);
			loadedBytes += additional;
		}
	}

	fileSize = requiredSize;

	while (chunks.back().size > 2 * chunkSize)
	{
		SplitChunk(chunks.size() - 1);
	}

	while (loadedBytes > cacheBytes && EvictLruBack())
		;
}

void VirtualFile::SplitChunk(ChunkIndex index)
{
	ChunkInfo& chunk = chunks[index];
	HVector<char>& chunkData = chunkDatas[index];

	const OffsetType splitPoint = chunk.size / 2;
	const bool wasLoaded = chunk.isLoaded;

	ChunkInfo tail;
	tail.offset = chunk.offset + splitPoint;
	tail.size = chunk.size - splitPoint;
	tail.isLoaded = wasLoaded;
	tail.isDirty = chunk.isDirty;

	chunk.size = splitPoint;

	if (wasLoaded)
	{
		HVector<char> tailData(chunkData.begin() + splitPoint, chunkData.end());
		chunkData.resize(splitPoint);

		chunks.insert(chunks.begin() + index + 1, tail);
		chunkDatas.insert(chunkDatas.begin() + index + 1, std::move(tailData));

		chunks[index + 1].lruPrev = chunks[index].lruPrev;
		chunks[index + 1].lruNext = index;

		if (chunks[index].lruPrev != InvalidChunkIndex)
		{
			chunks[chunks[index].lruPrev].lruNext = index + 1;
		}
		else
		{
			lruFront = index + 1;
		}

		chunks[index].lruPrev = index + 1;
	}
	else
	{
		chunks.insert(chunks.begin() + index + 1, tail);
		chunkDatas.insert(chunkDatas.begin() + index + 1, HVector<char>());
	}
}

bool VirtualFile::FlushChunk(ChunkIndex index)
{
	using namespace StringUtil;
	static auto log = Logger::Get(ToFunctionName(__PRETTY_FUNCTION__));

	const ChunkInfo& chunk = chunks[index];
	const HVector<char>& chunkData = chunkDatas[index];

	const size_t written = OS::WriteAt(handle, chunkData.data(), chunk.size, chunk.offset);

	if (unlikely(written != chunk.size))
	{
		log.OutWarning([index, expected = chunk.size, written](auto& ls)
		{ ls << "Chunk " << index << " flush short write. " << expected << " expected, " << written << " written."; });

		return false;
	}

	chunks[index].isDirty = false;

	return true;
}

void VirtualFile::AppendGrowth(OffsetType growth)
{
	OffsetType offset = fileSize;
	size_t remaining = growth;

	while (remaining > 0)
	{
		const OffsetType size = std::min(chunkSize, remaining);
		chunks.push_back(ChunkInfo {offset, size, false, false, InvalidChunkIndex, InvalidChunkIndex});
		chunkDatas.emplace_back();
		offset += size;
		remaining -= size;
	}
}
} // namespace hbe

#ifdef TEST_ENABLED
namespace hbe
{
namespace
{
constexpr size_t TestChunkBytes = 4096;

void ClearTestFile(const char* path)
{
	if (OS::Exist(StaticString(path)))
	{
		OS::Delete(StaticString(path));
	}
}
} // namespace

VirtualFileTest::VirtualFileTest() noexcept
	: TestCollection(StringUtil::ToCompactClassName(__PRETTY_FUNCTION__))
{
}

void VirtualFileTest::Prepare()
{
	using namespace OS;

	AddTest("Write, flush and read back", [&, this](auto& ls)
	{
		const StaticString path((String("Test.virtual.") + String(static_cast<int>(lf.testIndex))).c_str());
		ClearTestFile(path.c_str());
		constexpr size_t StraddleBytes = 10;
		char straddle[StraddleBytes];
		for (size_t i = 0; i < StraddleBytes; ++i)
		{
			straddle[i] = static_cast<char>('A' + i);
		}
		{
			VirtualFile file;
			if (!file.Open(path, TestChunkBytes, 3 * TestChunkBytes))
			{
				ls << "Open failed." << lferr;
				return;
			}

			file.Write(0, "Hello, virtual file!", 20);
			file.Write(TestChunkBytes - 2, straddle, StraddleBytes);
			file.Flush();
		}
		{
			VirtualFile file;
			if (!file.Open(path, TestChunkBytes, 3 * TestChunkBytes))
			{
				ls << "Reopen failed." << lferr;
				return;
			}

			const size_t size = TestChunkBytes - 2 + StraddleBytes;
			if (file.GetSize() != size)
			{
				ls << "Size is " << file.GetSize() << ", but " << size << " is expected." << lferr;
				return;
			}

			char buffer[StraddleBytes] = {};
			if (file.Read(TestChunkBytes - 2, buffer, StraddleBytes) != StraddleBytes)
			{
				ls << "The straddle read came back short." << lferr;
				return;
			}

			for (size_t i = 0; i < StraddleBytes; ++i)
			{
				if (buffer[i] != static_cast<char>('A' + i))
				{
					ls << "The straddle read is broken at " << i << ": " << buffer[i] << lferr;
					return;
				}
			}
		}
		{
			FileHandle raw;
			FileOpenMode openMode;
			openMode.SetReadOnly();

			if (!Open(raw, path, openMode))
			{
				ls << "The raw open failed." << lferr;
				return;
			}

			char head[20] = {};
			ReadAt(raw, head, 20, 0);
			Close(std::move(raw));

			if (std::memcmp(head, "Hello, virtual file!", 20) != 0)
			{
				ls << "The flushed head does not match on disk." << lferr;
				return;
			}
		}

		OS::Delete(path);
	});

	AddTest("Lazy load and LRU eviction", [&, this](auto& ls)
	{
		const StaticString path((String("Test.virtual.") + String(static_cast<int>(lf.testIndex))).c_str());
		ClearTestFile(path.c_str());
		{
			VirtualFile file;
			if (!file.Open(path, TestChunkBytes, 2 * TestChunkBytes))
			{
				ls << "Open failed." << lferr;
				return;
			}

			char block[TestChunkBytes];
			for (size_t chunk = 0; chunk < 5; ++chunk)
			{
				std::memset(block, static_cast<int>(chunk) + 1, sizeof(block));
				file.Write(chunk * TestChunkBytes, block, sizeof(block));
			}

			file.Flush();
			file.Close();
		}
		{
			VirtualFile file;
			if (!file.Open(path, TestChunkBytes, 2 * TestChunkBytes))
			{
				ls << "Reopen failed." << lferr;
				return;
			}

			if (file.GetLoadedBytes() != 0)
			{
				ls << "A fresh file has " << file.GetLoadedBytes() << " loaded bytes." << lferr;
				return;
			}

			char buffer[TestChunkBytes];
			for (size_t chunk = 0; chunk < 5; ++chunk)
			{
				file.Read(chunk * TestChunkBytes, buffer, sizeof(buffer));

				for (size_t i = 0; i < sizeof(buffer); i += 512)
				{
					if (buffer[i] != static_cast<char>(chunk) + 1)
					{
						ls << "Chunk " << chunk << " lost its pattern at " << i << "." << lferr;
						return;
					}
				}

				const size_t expectedLoaded = std::min((chunk + 1) * TestChunkBytes, 2 * TestChunkBytes);
				if (file.GetLoadedBytes() != expectedLoaded)
				{
					ls << "Loaded bytes are " << file.GetLoadedBytes() << ", but " << expectedLoaded
					   << " are expected after chunk " << chunk << "." << lferr;
					return;
				}
			}

			if (file.GetLoadedBytes() != 2 * TestChunkBytes)
			{
				ls << "The ceiling did not hold after the sweep." << lferr;
				return;
			}
		}

		OS::Delete(path);
	});

	AddTest("Split the overflowing tail chunk", [&, this](auto& ls)
	{
		const StaticString path((String("Test.virtual.") + String(static_cast<int>(lf.testIndex))).c_str());
		ClearTestFile(path.c_str());
		VirtualFile file;
		if (!file.Open(path, TestChunkBytes, 16 * TestChunkBytes))
		{
			ls << "Open failed." << lferr;
			return;
		}

		constexpr size_t RoundBytes = 1024;
		char block[RoundBytes];
		for (size_t round = 0; round < 10; ++round)
		{
			std::memset(block, static_cast<int>(round) + 1, sizeof(block));
			file.Write(round * RoundBytes, block, RoundBytes);
		}

		if (file.GetChunkCount() != 2)
		{
			ls << "The tail did not split into two chunks: " << file.GetChunkCount() << " chunks." << lferr;
			return;
		}

		file.Flush();

		char buffer[RoundBytes];
		for (size_t round = 0; round < 10; ++round)
		{
			file.Read(round * RoundBytes, buffer, RoundBytes);

			for (size_t i = 0; i < RoundBytes; i += 128)
			{
				if (buffer[i] != static_cast<char>(round) + 1)
				{
					ls << "After the split, round " << round << " lost its pattern." << lferr;
					return;
				}
			}
		}

		OS::Delete(path);
	});

	AddTest("The chunk size ladder grows with the file", [&, this](auto& ls)
	{
		const StaticString path((String("Test.virtual.") + String(static_cast<int>(lf.testIndex))).c_str());
		ClearTestFile(path.c_str());
		VirtualFile file;
		if (!file.Open(path, TestChunkBytes, VirtualFile::DefaultCacheBytes))
		{
			ls << "Open failed." << lferr;
			return;
		}

		constexpr size_t BlockBytes = 64 * 1024;
		char block[BlockBytes];
		std::memset(block, 7, sizeof(block));

		for (size_t round = 0; round < 80; ++round)
		{
			file.Write(round * BlockBytes, block, BlockBytes);
		}

		if (file.GetSize() != 80 * BlockBytes)
		{
			ls << "Size is " << file.GetSize() << "." << lferr;
			return;
		}

		if (file.GetChunkSize() != 8192)
		{
			ls << "The ladder step is " << file.GetChunkSize() << ", but 8192 is expected." << lferr;
			return;
		}

		file.Flush();
		file.Close();
		{
			FileHandle raw;
			FileOpenMode openMode;
			openMode.SetReadOnly();

			if (!Open(raw, path, openMode))
			{
				ls << "The raw open failed." << lferr;
				return;
			}

			const size_t diskSize = raw.GetFileSize();
			Close(std::move(raw));

			if (diskSize != 80 * BlockBytes)
			{
				ls << "The disk file is " << diskSize << " bytes." << lferr;
				return;
			}
		}

		OS::Delete(path);
	});

	AddTest("Refresh catches an external edit", [&, this](auto& ls)
	{
		const StaticString path((String("Test.virtual.") + String(static_cast<int>(lf.testIndex))).c_str());
		ClearTestFile(path.c_str());
		constexpr size_t MarkBytes = 6;
		{
			VirtualFile file;
			if (!file.Open(path, TestChunkBytes, 2 * TestChunkBytes))
			{
				ls << "Open failed." << lferr;
				return;
			}

			char block[TestChunkBytes];
			std::memset(block, 3, sizeof(block));
			file.Write(0, block, sizeof(block));
			file.Flush();
		}
		{
			VirtualFile file;
			if (!file.Open(path, TestChunkBytes, 2 * TestChunkBytes))
			{
				ls << "Reopen failed." << lferr;
				return;
			}

			char probe[TestChunkBytes];
			file.Read(0, probe, sizeof(probe));

			if (file.GetLoadedBytes() != TestChunkBytes)
			{
				ls << "The probe did not load a chunk." << lferr;
				return;
			}

			if (file.Refresh(ERefreshPolicy::VerifyChunks) != TestChunkBytes)
			{
				ls << "An unchanged file changed size." << lferr;
				return;
			}

			if (file.GetLoadedBytes() != TestChunkBytes)
			{
				ls << "An unchanged file dropped its cache." << lferr;
				return;
			}
			{
				FileHandle raw;
				FileOpenMode openMode;
				openMode.SetReadWrite();

				if (!Open(raw, path, openMode))
				{
					ls << "The raw open failed." << lferr;
					return;
				}

				WriteAt(raw, "edited", MarkBytes, 100);
				Close(std::move(raw));
			}

			if (file.Refresh(ERefreshPolicy::VerifyChunks) != TestChunkBytes)
			{
				ls << "The size moved without an append." << lferr;
				return;
			}

			if (file.GetLoadedBytes() != 0)
			{
				ls << "A rebuild kept stale cache." << lferr;
				return;
			}

			file.Read(100, probe, MarkBytes);
			if (std::memcmp(probe, "edited", MarkBytes) != 0)
			{
				ls << "The external edit is invisible after the rebuild." << lferr;
				return;
			}
		}

		OS::Delete(path);
	});

	AddTest("Refresh AssumeAppend extends without a rebuild", [&, this](auto& ls)
	{
		const StaticString path((String("Test.virtual.") + String(static_cast<int>(lf.testIndex))).c_str());
		ClearTestFile(path.c_str());
		const char tail[] = "appended-by-another-process";
		constexpr size_t TailBytes = 27;
		{
			VirtualFile file;
			if (!file.Open(path, TestChunkBytes, 2 * TestChunkBytes))
			{
				ls << "Open failed." << lferr;
				return;
			}

			file.Write(0, "head", 4);
			file.Flush();
		}
		{
			VirtualFile file;
			if (!file.Open(path, TestChunkBytes, 2 * TestChunkBytes))
			{
				ls << "Reopen failed." << lferr;
				return;
			}

			char probe[32];
			file.Read(0, probe, sizeof(probe));

			const size_t loadedBefore = file.GetLoadedBytes();
			const size_t chunksBefore = file.GetChunkCount();
			{
				FileHandle raw;
				FileOpenMode openMode;
				openMode.SetReadWrite();

				if (!Open(raw, path, openMode))
				{
					ls << "The raw open failed." << lferr;
					return;
				}

				WriteAt(raw, tail, TailBytes, file.GetSize());
				Close(std::move(raw));
			}

			const size_t newSize = file.Refresh(ERefreshPolicy::AssumeAppend);

			if (newSize != 4 + TailBytes)
			{
				ls << "The refreshed size is " << newSize << ", but " << 4 + TailBytes << " is expected." << lferr;
				return;
			}

			if (file.GetLoadedBytes() != loadedBefore)
			{
				ls << "AssumeAppend rebuilt the table." << lferr;
				return;
			}

			if (file.GetChunkCount() != chunksBefore + 1)
			{
				ls << "The growth did not become one chunk." << lferr;
				return;
			}

			file.Read(4, probe, TailBytes);
			if (std::memcmp(probe, tail, TailBytes) != 0)
			{
				ls << "The appended bytes do not read back." << lferr;
				return;
			}
		}

		OS::Delete(path);
	});

	AddTest("Refresh catches a shrink", [&, this](auto& ls)
	{
		const StaticString path((String("Test.virtual.") + String(static_cast<int>(lf.testIndex))).c_str());
		ClearTestFile(path.c_str());
		{
			VirtualFile file;
			if (!file.Open(path, TestChunkBytes, 2 * TestChunkBytes))
			{
				ls << "Open failed." << lferr;
				return;
			}

			char block[TestChunkBytes];
			std::memset(block, 5, sizeof(block));
			file.Write(0, block, sizeof(block));
			file.Flush();
		}
		{
			FileHandle raw;
			FileOpenMode openMode;
			openMode.SetReadWrite();

			if (!Open(raw, path, openMode))
			{
				ls << "The raw open failed." << lferr;
				return;
			}

			Truncate(raw, 100);
			Close(std::move(raw));
		}
		{
			VirtualFile file;
			if (!file.Open(path, TestChunkBytes, 2 * TestChunkBytes))
			{
				ls << "Reopen failed." << lferr;
				return;
			}

			if (file.Refresh(ERefreshPolicy::VerifyChunks) != 100)
			{
				ls << "The shrink was not observed." << lferr;
				return;
			}

			char probe[8] = {};
			if (file.Read(96, probe, sizeof(probe)) != 4)
			{
				ls << "The short read at the end failed." << lferr;
				return;
			}

			if (file.Read(100, probe, sizeof(probe)) != 0)
			{
				ls << "A read past the end returned bytes." << lferr;
				return;
			}
		}

		OS::Delete(path);
	});

	AddTest("An empty file stays consistent", [&, this](auto& ls)
	{
		const StaticString path((String("Test.virtual.") + String(static_cast<int>(lf.testIndex))).c_str());
		ClearTestFile(path.c_str());
		{
			VirtualFile file;
			if (!file.Open(path, TestChunkBytes, 2 * TestChunkBytes))
			{
				ls << "Open failed." << lferr;
				return;
			}

			if (file.GetSize() != 0 || file.GetChunkCount() != 0)
			{
				ls << "A fresh file is not empty." << lferr;
				return;
			}

			char probe[8] = {};
			if (file.Read(0, probe, sizeof(probe)) != 0)
			{
				ls << "An empty file returned bytes." << lferr;
				return;
			}

			file.Write(0, "tiny", 4);

			if (file.GetSize() != 4)
			{
				ls << "The tiny write did not grow the file." << lferr;
				return;
			}

			file.Flush();
		}
		{
			VirtualFile file;
			if (!file.Open(path, TestChunkBytes, 2 * TestChunkBytes))
			{
				ls << "Reopen failed." << lferr;
				return;
			}

			char probe[8] = {};
			if (file.Read(0, probe, sizeof(probe)) != 4)
			{
				ls << "The tiny content did not survive." << lferr;
				return;
			}

			if (std::memcmp(probe, "tiny", 4) != 0)
			{
				ls << "The tiny content is broken." << lferr;
				return;
			}
		}


		OS::Delete(path);
	});

	AddTest("Measure the ladder's behaviour", [&, this](auto& ls)
	{
		const StaticString path((String("Test.virtual.") + String(static_cast<int>(lf.testIndex))).c_str());
		ClearTestFile(path.c_str());
		constexpr size_t FileBytes = 16 * 1024 * 1024;
		{
			VirtualFile file;
			if (!file.Open(path, TestChunkBytes, VirtualFile::DefaultCacheBytes))
			{
				ls << "Open failed." << lferr;
				return;
			}

			char block[64 * 1024];
			std::memset(block, 7, sizeof(block));

			for (size_t offset = 0; offset < FileBytes; offset += sizeof(block))
			{
				file.Write(offset, block, sizeof(block));
			}

			file.Flush();
			file.Close();
		}
		{
			VirtualFile file;
			if (!file.Open(path, TestChunkBytes, VirtualFile::DefaultCacheBytes))
			{
				ls << "Reopen failed." << lferr;
				return;
			}
			{
				const auto start = std::chrono::steady_clock::now();
				char block[64 * 1024];

				for (size_t offset = 0; offset < FileBytes; offset += sizeof(block))
				{
					file.Read(offset, block, sizeof(block));
				}

				const auto microseconds = std::chrono::duration_cast<std::chrono::microseconds>(
					std::chrono::steady_clock::now() - start).count();
				const auto mibs = microseconds > 0 ? FileBytes * 1000000uz / (1024 * 1024) / microseconds : 0;
				ls << "Sequential: " << (FileBytes / (1024 * 1024)) << " MiB in " << microseconds << " us ("
				   << mibs << " MiB/s)" << lf;
			}
			{
				const auto start = std::chrono::steady_clock::now();
				size_t checksum = 0;
				char page[4096];

				for (size_t probe = 0; probe < 2000; ++probe)
				{
					const size_t offset = (probe * 2654435761uz) % (FileBytes - sizeof(page));
					file.Read(offset, page, sizeof(page));
					checksum += page[0];
				}

				const auto microseconds = std::chrono::duration_cast<std::chrono::microseconds>(
					std::chrono::steady_clock::now() - start).count();
				ls << "Random: 2000 x 4 KiB touches in " << microseconds << " us, checksum " << checksum << lf;
			}
			{
				const size_t tableBytes = file.GetChunkCount() * sizeof(VirtualFile::ChunkInfo);
				ls << "Table: " << file.GetChunkCount() << " chunks, " << tableBytes
				   << " bytes for " << (FileBytes / (1024 * 1024)) << " MiB" << lf;

				if (file.GetChunkCount() != 1024)
				{
					ls << "A 16 MiB file should tile into 1024 chunks of 16K, not " << file.GetChunkCount()
					   << "." << lferr;
					return;
				}
			}
			{
				const auto start = std::chrono::steady_clock::now();
				char line[4096];

				for (size_t round = 0; round < 100; ++round)
				{
					std::memset(line, 9, sizeof(line));
					{
						FileHandle raw;
						FileOpenMode openMode;
						openMode.SetReadWrite();

						if (!Open(raw, path, openMode))
						{
							ls << "The raw open failed." << lferr;
							return;
						}

						WriteAt(raw, line, sizeof(line), file.GetSize());
						Close(std::move(raw));
					}

					file.Refresh(ERefreshPolicy::AssumeAppend);
				}

				const auto microseconds = std::chrono::duration_cast<std::chrono::microseconds>(
					std::chrono::steady_clock::now() - start).count();
				ls << "Append refresh: 100 rounds in " << microseconds << " us ("
				   << microseconds / 100 << " us each)" << lf;
			}
		}


		OS::Delete(path);
	});

	AddTest("Sunset the idle chunks behind the write range", [&, this](auto& ls)
	{
		const StaticString path((String("Test.virtual.") + String(static_cast<int>(lf.testIndex))).c_str());
		ClearTestFile(path.c_str());
		{
			VirtualFile file;
			if (!file.Open(path, TestChunkBytes, 16 * TestChunkBytes))
			{
				ls << "Open failed." << lferr;
				return;
			}

			char block[TestChunkBytes];
			for (size_t chunk = 0; chunk < 3; ++chunk)
			{
				std::memset(block, static_cast<int>(chunk) + 1, sizeof(block));
				file.Write(chunk * TestChunkBytes, block, sizeof(block));
			}

			file.Flush();
			file.Close();
		}
		{
			VirtualFile file;
			if (!file.Open(path, TestChunkBytes, 16 * TestChunkBytes))
			{
				ls << "Reopen failed." << lferr;
				return;
			}

			char buffer[TestChunkBytes];

			for (size_t chunk = 0; chunk < 3; ++chunk)
			{
				file.Read(chunk * TestChunkBytes, buffer, sizeof(buffer));
			}

			if (file.GetLoadedBytes() != 3 * TestChunkBytes)
			{
				ls << "The warm-up did not load three chunks." << lferr;
				return;
			}

			std::this_thread::sleep_for(std::chrono::milliseconds(150));

			if (file.SunsetIdleChunks(100'000'000ull) != 3)
			{
				ls << "The sunset released " << 3 - file.GetLoadedBytes() / TestChunkBytes
				   << " of three idle chunks." << lferr;
				return;
			}

			if (file.GetLoadedBytes() != 0)
			{
				ls << "The sunset left " << file.GetLoadedBytes() << " bytes loaded." << lferr;
				return;
			}

			file.Read(0, buffer, sizeof(buffer));
			file.Read(TestChunkBytes, buffer, sizeof(buffer));
			std::this_thread::sleep_for(std::chrono::milliseconds(150));
			file.Read(TestChunkBytes, buffer, sizeof(buffer));

			const std::size_t released = file.SunsetIdleChunks(100'000'000ull);

			if (released != 1)
			{
				ls << "The sunset released " << released << " and left " << file.GetLoadedBytes()
				   << " bytes loaded; the recently used chunk did not survive." << lferr;
				return;
			}

			if (file.GetLoadedBytes() != TestChunkBytes)
			{
				ls << "Loaded bytes are " << file.GetLoadedBytes() << ", but one chunk is expected." << lferr;
				return;
			}

			file.Read(TestChunkBytes, buffer, sizeof(buffer));

			if (buffer[0] != 2)
			{
				ls << "The surviving chunk lost its pattern." << lferr;
				return;
			}
		}

		OS::Delete(path);
	});
}
} // namespace hbe
#endif // TEST_ENABLED
