// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "OSAL/OSConsole.h"
#include "OSAL/OSFileHandle.h"
#include "OSAL/OSProcess.h"


namespace hbe
{
class ConsoleApp final
{
public:
	enum class ELineType : uint8_t
	{
		Info,
		Warn,
		Error,
		Console
	};

	explicit ConsoleApp(std::string sessionDirectory) noexcept;

private:
	struct LogLine
	{
		ELineType type;
		std::string text;
	};

	static constexpr std::size_t MaxLines = 5000;
	static constexpr std::size_t MinChunkBytes = 64 * 1024;
	static constexpr std::size_t MaxChunkBytes = 1024 * 1024;
	static constexpr std::chrono::milliseconds TickTarget {100};

	std::deque<LogLine> lines;
	std::deque<uint64_t> typeIndices[4];
	uint64_t firstLineNumber = 0;

	uint8_t activeTab = 0;
	bool followTail = true;
	uint64_t scrollPosition = 0;

	std::string input;
	std::vector<std::string> history;
	std::size_t historyIndex = 0;

	enum class ESessionState : uint8_t
	{
		None,
		Running,
		Finished
	};

	ESessionState sessionState = ESessionState::None;
	std::string sessionDir;
	std::string donePath;
	OS::Process sessionProcess;
	uint32_t watchedPid = 0;
	std::string selfPath;
	std::string logPath;
	OS::FileHandle logRead;
	std::string pendingBytes;
	std::size_t chunkBytes = MinChunkBytes;

	uint16_t columns = 0;
	uint16_t rows = 0;
	uint16_t logTop = 0;
	uint16_t logBottom = 0;
	uint16_t renderedRows = 0;
	bool logFull = false;
	bool repaintNeeded = false;
	std::string lastStatus;
	bool quitRequested = false;
	std::vector<char> readBuffer;

public:
	void DrawLayout();
	void Run();

private:
	[[nodiscard]] static ELineType ClassifyChildLine(const std::string& text);
	void AppendLine(ELineType type, std::string text);
	void AppendLineQuiet(ELineType type, std::string text);
	bool AppendChildLine(const std::string& raw);
	void TailFile();
	void HandleKey(OS::EConsoleKey key, char character);
	void ExecuteCommand();
	void RenderAppends(std::size_t count);
	void RenderLogFull();
	void RenderTabBar();
	void RenderInput();
	void ApplyScroll(int direction);
	[[nodiscard]] std::size_t ViewCount() const;
	[[nodiscard]] const LogLine& ViewLine(std::size_t index) const;
};
} // namespace hbe
