// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <chrono>
#include <cstdint>

#include "Container/Deque.h"
#include "HSTL/HVector.h"
#include "OSAL/OSConsole.h"
#include "OSAL/OSFileHandle.h"
#include "OSAL/OSProcess.h"
#include "String/String.h"


namespace hbe
{
/// API reference: docs/Console/ConsoleApp/index.html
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

	explicit ConsoleApp(String sessionDirectory) noexcept;

private:
	struct LogLine
	{
		ELineType type;
		String text;
	};

	static constexpr std::size_t MaxLines = 5000;
	static constexpr std::size_t MinChunkBytes = 64 * 1024;
	static constexpr std::size_t MaxChunkBytes = 1024 * 1024;
	static constexpr std::chrono::milliseconds TickTarget {100};

	Deque<LogLine> lines;
	Deque<uint64_t> typeIndices[4];
	uint64_t firstLineNumber = 0;

	uint8_t activeTab = 0;
	bool followTail = true;
	uint64_t scrollPosition = 0;

	String input;
	HVector<String> history;
	std::size_t historyIndex = 0;

	enum class ESessionState : uint8_t
	{
		None,
		Running,
		Finished
	};

	ESessionState sessionState = ESessionState::None;
	String sessionDir;
	String donePath;
	OS::Process sessionProcess;
	uint32_t watchedPid = 0;
	String selfPath;
	String logPath;
	OS::FileHandle logRead;
	String pendingBytes;
	std::size_t chunkBytes = MinChunkBytes;

	uint16_t columns = 0;
	uint16_t rows = 0;
	uint16_t logTop = 0;
	uint16_t logBottom = 0;
	uint16_t renderedRows = 0;
	bool logFull = false;
	bool repaintNeeded = false;
	String lastStatus;
	bool quitRequested = false;
	HVector<char> readBuffer;

public:
	void DrawLayout();
	void Run();

private:
	[[nodiscard]] static ELineType ClassifyChildLine(const String& text);
	void AppendLine(ELineType type, String text);
	void AppendLineQuiet(ELineType type, String text);
	bool AppendChildLine(const String& raw);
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
