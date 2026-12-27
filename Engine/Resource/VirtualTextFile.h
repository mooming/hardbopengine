// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>

#include "Resource/VirtualFile.h"
#include "String/StaticString.h"


namespace hbe
{
/// API reference: docs/Resource/VirtualTextFile/index.html
class VirtualTextFile final
{
public:
	static constexpr size_t InvalidOffset = static_cast<size_t>(-1);

private:
	VirtualFile file;
	size_t lineCount;
	HVector<size_t> lineOffsets;

public:
	VirtualTextFile() noexcept;
	VirtualTextFile(VirtualTextFile&& rhs) noexcept;
	VirtualTextFile& operator=(VirtualTextFile&& rhs) noexcept;
	VirtualTextFile(const VirtualTextFile&) = delete;
	VirtualTextFile& operator=(const VirtualTextFile&) = delete;
	~VirtualTextFile();

	bool Open(StaticString filePath, size_t chunkBytes = VirtualFile::MinChunkBytes,
		size_t cacheBytes = VirtualFile::DefaultCacheBytes);
	void Close();

	[[nodiscard]] bool IsOpen() const noexcept;
	[[nodiscard]] size_t GetSize() const noexcept;
	[[nodiscard]] size_t GetLineCount() const noexcept;
	[[nodiscard]] size_t GetLineOffset(size_t line) const;
	[[nodiscard]] size_t GetPendingTailOffset() const noexcept;

	size_t ReadLine(size_t line, void* outBuffer, size_t bytes);
	size_t Refresh(ERefreshPolicy policy);
	std::size_t SunsetIdleChunks(uint64_t idleNanoSecs);

private:
	void ScanFrom(size_t start);
	void RebuildIndex();
};
} // namespace hbe

#ifdef TEST_ENABLED
#include "Test/TestCollection.h"

namespace hbe
{
class VirtualTextFileTest final : public TestCollection
{
public:
	VirtualTextFileTest() noexcept;

protected:
	void Prepare() override;
};
} // namespace hbe
#endif // TEST_ENABLED
