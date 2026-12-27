// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "VirtualTextFile.h"

#include "Log/Logger.h"
#include "String/StringUtil.h"


namespace hbe
{
VirtualTextFile::VirtualTextFile() noexcept
	: file()
	, lineCount(0)
	, lineOffsets()
{
	lineOffsets.push_back(0);
}

VirtualTextFile::VirtualTextFile(VirtualTextFile&& rhs) noexcept
	: file(std::move(rhs.file))
	, lineCount(rhs.lineCount)
	, lineOffsets(std::move(rhs.lineOffsets))
{
	rhs.lineCount = 0;
	rhs.lineOffsets.clear();
	rhs.lineOffsets.push_back(0);
}

VirtualTextFile& VirtualTextFile::operator=(VirtualTextFile&& rhs) noexcept
{
	if (this == &rhs)
	{
		return *this;
	}

	Close();

	file = std::move(rhs.file);
	lineCount = rhs.lineCount;
	lineOffsets = std::move(rhs.lineOffsets);

	rhs.lineCount = 0;
	rhs.lineOffsets.clear();
	rhs.lineOffsets.push_back(0);

	return *this;
}

VirtualTextFile::~VirtualTextFile()
{
	Close();
}

bool VirtualTextFile::Open(StaticString filePath, size_t chunkBytes, size_t cacheBytes)
{
	if (!file.Open(filePath, chunkBytes, cacheBytes))
	{
		return false;
	}

	RebuildIndex();

	return true;
}

void VirtualTextFile::Close()
{
	file.Close();
	lineCount = 0;
	lineOffsets.clear();
	lineOffsets.push_back(0);
}

bool VirtualTextFile::IsOpen() const noexcept
{
	return file.IsOpen();
}

size_t VirtualTextFile::GetSize() const noexcept
{
	return file.GetSize();
}

size_t VirtualTextFile::GetLineCount() const noexcept
{
	return lineCount;
}

size_t VirtualTextFile::GetLineOffset(size_t line) const
{
	using namespace StringUtil;
	static auto log = Logger::Get(ToFunctionName(__PRETTY_FUNCTION__));

	if (unlikely(line > lineCount))
	{
		log.OutWarning([line, lines = lineCount](auto& ls)
		{ ls << "Line " << line << " is out of range; " << lines << " lines are known."; });

		return InvalidOffset;
	}

	return lineOffsets[line];
}

size_t VirtualTextFile::GetPendingTailOffset() const noexcept
{
	const size_t tailStart = lineOffsets[lineCount];

	return tailStart < file.GetSize() ? tailStart : InvalidOffset;
}

size_t VirtualTextFile::ReadLine(size_t line, void* outBuffer, size_t bytes)
{
	if (line >= lineCount || outBuffer == nullptr || bytes == 0)
	{
		return 0;
	}

	const size_t start = lineOffsets[line];
	const size_t contentBytes = lineOffsets[line + 1] - start - 1;
	const size_t take = std::min(bytes, contentBytes);

	if (take == 0)
	{
		return 0;
	}

	return file.Read(start, outBuffer, take);
}

size_t VirtualTextFile::Refresh(ERefreshPolicy policy)
{
	const size_t oldSize = file.GetSize();
	const size_t newSize = file.Refresh(policy);

	if (newSize == oldSize && !file.WasRebuilt())
	{
		return newSize;
	}

	if (file.WasRebuilt())
	{
		RebuildIndex();

		return newSize;
	}

	ScanFrom(lineOffsets[lineCount]);

	return newSize;
}

std::size_t VirtualTextFile::SunsetIdleChunks(uint64_t idleNanoSecs)
{
	return file.SunsetIdleChunks(idleNanoSecs);
}

void VirtualTextFile::ScanFrom(size_t start)
{
	char buffer[4096];
	size_t offset = start;
	const size_t size = file.GetSize();

	while (offset < size)
	{
		const size_t bytes = file.Read(offset, buffer, sizeof(buffer));

		if (bytes == 0)
		{
			break;
		}

		for (size_t i = 0; i < bytes; ++i)
		{
			if (buffer[i] == '\n')
			{
				lineOffsets.push_back(offset + i + 1);
				++lineCount;
			}
		}

		offset += bytes;
	}
}

void VirtualTextFile::RebuildIndex()
{
	lineCount = 0;
	lineOffsets.clear();
	lineOffsets.push_back(0);

	ScanFrom(0);
}
} // namespace hbe

#ifdef TEST_ENABLED
#include <cstdio>
#include <cstring>

#include "OSAL/OSFileHandle.h"
#include "OSAL/OSFileOpenMode.h"
#include "OSAL/OSInputOutput.h"
#include "String/String.h"

namespace hbe
{
namespace
{
constexpr size_t TestChunkBytes = 4096;

void ClearTextFile(const char* path)
{
	if (OS::Exist(StaticString(path)))
	{
		OS::Delete(StaticString(path));
	}
}

void WriteRaw(const char* path, size_t offset, const char* data, size_t bytes)
{
	OS::FileOpenMode openMode;
	openMode.SetReadWrite();
	openMode.SetCreate();

	OS::FileHandle raw;
	if (!OS::Open(raw, StaticString(path), openMode))
	{
		return;
	}

	OS::WriteAt(raw, data, bytes, offset);
	OS::Close(std::move(raw));
}
} // namespace

VirtualTextFileTest::VirtualTextFileTest() noexcept
	: TestCollection(StringUtil::ToCompactClassName(__PRETTY_FUNCTION__))
{
}

void VirtualTextFileTest::Prepare()
{
	using namespace OS;

	AddTest("Lines from a complete file", [&, this](auto& ls)
	{
		const StaticString path((String("Test.vtext.") + String(static_cast<int>(lf.testIndex))).c_str());
		ClearTextFile(path.c_str());
		WriteRaw(path.c_str(), 0, "alpha\nbeta\ngamma\n", 17);
		{
			VirtualTextFile text;
			if (!text.Open(path, TestChunkBytes, 4 * TestChunkBytes))
			{
				ls << "Open failed." << lferr;
				return;
			}

			if (text.GetLineCount() != 3)
			{
				ls << "Line count is " << text.GetLineCount() << ", but 3 is expected." << lferr;
				return;
			}

			if (text.GetPendingTailOffset() != VirtualTextFile::InvalidOffset)
			{
				ls << "A complete file has no pending tail." << lferr;
				return;
			}

			char buffer[16] = {};
			if (text.ReadLine(1, buffer, sizeof(buffer)) != 4 || std::memcmp(buffer, "beta", 4) != 0)
			{
				ls << "Line 1 is broken: '" << buffer << "'." << lferr;
				return;
			}
		}

		OS::Delete(path);
	});

	AddTest("A partial tail resolves on the next refresh", [&, this](auto& ls)
	{
		const StaticString path((String("Test.vtext.") + String(static_cast<int>(lf.testIndex))).c_str());
		ClearTextFile(path.c_str());
		WriteRaw(path.c_str(), 0, "alpha\nbe", 8);
		{
			VirtualTextFile text;
			if (!text.Open(path, TestChunkBytes, 4 * TestChunkBytes))
			{
				ls << "Open failed." << lferr;
				return;
			}

			if (text.GetLineCount() != 1 || text.GetPendingTailOffset() != 6)
			{
				ls << "The partial tail was not detected." << lferr;
				return;
			}

			WriteRaw(path.c_str(), 8, "ta\ngamma\n", 9);

			if (text.Refresh(ERefreshPolicy::AssumeAppend) != 17)
			{
				ls << "The refresh did not grow the file." << lferr;
				return;
			}

			if (text.GetLineCount() != 3)
			{
				ls << "Line count is " << text.GetLineCount() << ", but 3 is expected." << lferr;
				return;
			}

			char buffer[16] = {};
			if (text.ReadLine(1, buffer, sizeof(buffer)) != 4 || std::memcmp(buffer, "beta", 4) != 0)
			{
				ls << "The resolved line is broken: '" << buffer << "'." << lferr;
				return;
			}

			if (text.GetPendingTailOffset() != VirtualTextFile::InvalidOffset)
			{
				ls << "The tail did not resolve." << lferr;
				return;
			}
		}

		OS::Delete(path);
	});

	AddTest("Appends grow the index incrementally", [&, this](auto& ls)
	{
		const StaticString path((String("Test.vtext.") + String(static_cast<int>(lf.testIndex))).c_str());
		ClearTextFile(path.c_str());
		{
			VirtualTextFile text;
			if (!text.Open(path, TestChunkBytes, 4 * TestChunkBytes))
			{
				ls << "Open failed." << lferr;
				return;
			}

			if (text.GetLineCount() != 0)
			{
				ls << "An empty file has lines." << lferr;
				return;
			}

			for (size_t round = 0; round < 3; ++round)
			{
				char lineData[32];
				const int lineBytes = std::snprintf(lineData, sizeof(lineData), "line %d\n", static_cast<int>(round));
				const size_t before = text.GetSize();
				WriteRaw(path.c_str(), before, lineData, static_cast<size_t>(lineBytes));

				if (text.Refresh(ERefreshPolicy::AssumeAppend) != before + static_cast<size_t>(lineBytes))
				{
					ls << "Round " << round << " did not refresh." << lferr;
					return;
				}
			}

			if (text.GetLineCount() != 3)
			{
				ls << "Line count is " << text.GetLineCount() << ", but 3 is expected." << lferr;
				return;
			}

			char buffer[16] = {};
			if (text.ReadLine(2, buffer, sizeof(buffer)) != 6 || std::memcmp(buffer, "line 2", 6) != 0)
			{
				ls << "Line 2 is broken: '" << buffer << "'." << lferr;
				return;
			}
		}

		OS::Delete(path);
	});

	AddTest("A shrink rebuilds the index", [&, this](auto& ls)
	{
		const StaticString path((String("Test.vtext.") + String(static_cast<int>(lf.testIndex))).c_str());
		ClearTextFile(path.c_str());
		WriteRaw(path.c_str(), 0, "one\ntwo\nthree\nfour\n", 19);
		{
			VirtualTextFile text;
			if (!text.Open(path, TestChunkBytes, 4 * TestChunkBytes))
			{
				ls << "Open failed." << lferr;
				return;
			}

			if (text.GetLineCount() != 4)
			{
				ls << "Line count is " << text.GetLineCount() << ", but 4 is expected." << lferr;
				return;
			}
			{
				OS::FileOpenMode openMode;
				openMode.SetReadWrite();

				OS::FileHandle raw;
				if (!Open(raw, path, openMode))
				{
					ls << "The raw open failed." << lferr;
					return;
				}

				Truncate(raw, 8);
				Close(std::move(raw));
			}

			if (text.Refresh(ERefreshPolicy::VerifyChunks) != 8)
			{
				ls << "The shrink was not observed." << lferr;
				return;
			}

			if (text.GetLineCount() != 2)
			{
				ls << "Line count is " << text.GetLineCount() << ", but 2 is expected." << lferr;
				return;
			}

			char buffer[16] = {};
			if (text.ReadLine(1, buffer, sizeof(buffer)) != 3 || std::memcmp(buffer, "two", 3) != 0)
			{
				ls << "Line 1 is broken: '" << buffer << "'." << lferr;
				return;
			}
		}

		OS::Delete(path);
	});

	AddTest("VerifyChunks catches an edited line", [&, this](auto& ls)
	{
		const StaticString path((String("Test.vtext.") + String(static_cast<int>(lf.testIndex))).c_str());
		ClearTextFile(path.c_str());
		WriteRaw(path.c_str(), 0, "one\ntwo\nthree\n", 14);
		{
			VirtualTextFile text;
			if (!text.Open(path, TestChunkBytes, 4 * TestChunkBytes))
			{
				ls << "Open failed." << lferr;
				return;
			}

			WriteRaw(path.c_str(), 4, "TWO", 3);

			if (text.Refresh(ERefreshPolicy::VerifyChunks) != 14)
			{
				ls << "The edit was not observed." << lferr;
				return;
			}

			char buffer[16] = {};
			if (text.ReadLine(1, buffer, sizeof(buffer)) != 3 || std::memcmp(buffer, "TWO", 3) != 0)
			{
				ls << "The edited line is invisible: '" << buffer << "'." << lferr;
				return;
			}
		}

		OS::Delete(path);
	});

	AddTest("A long line crosses chunk boundaries", [&, this](auto& ls)
	{
		const StaticString path((String("Test.vtext.") + String(static_cast<int>(lf.testIndex))).c_str());
		ClearTextFile(path.c_str());
		{
			char lineData[10001];
			for (size_t i = 0; i < 10000; ++i)
			{
				lineData[i] = static_cast<char>('a' + (i % 26));
			}

			lineData[10000] = '\n';
			WriteRaw(path.c_str(), 0, lineData, sizeof(lineData));
		}
		{
			VirtualTextFile text;
			if (!text.Open(path, TestChunkBytes, 16 * TestChunkBytes))
			{
				ls << "Open failed." << lferr;
				return;
			}

			if (text.GetLineCount() != 1)
			{
				ls << "Line count is " << text.GetLineCount() << ", but 1 is expected." << lferr;
				return;
			}

			char buffer[10001] = {};
			if (text.ReadLine(0, buffer, sizeof(buffer) - 1) != 10000)
			{
				ls << "The long line came back short." << lferr;
				return;
			}

			for (size_t i = 0; i < 10000; i += 997)
			{
				if (buffer[i] != static_cast<char>('a' + (i % 26)))
				{
					ls << "The long line lost its pattern at " << i << "." << lferr;
					return;
				}
			}
		}

		OS::Delete(path);
	});
}
} // namespace hbe
#endif // TEST_ENABLED
