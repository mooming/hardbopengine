// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <chrono>
#include <cstdint>

#include "Container/Deque.h"
#include "HSTL/HVector.h"
#include "OSAL/OSConsole.h"
#include "OSAL/OSProcess.h"
#include "Resource/VirtualTextFile.h"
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

	enum class ESessionState : uint8_t
	{
		None,
		Running,
		Finished
	};

private:
	struct LogLine
	{
		ELineType type;
		String text;
		uint64_t fileLine = 0;
		bool fromFile = false;
	};

	static constexpr std::size_t MaxLines = 5000;
	static constexpr std::size_t MaxLineBytes = 8192;
	static constexpr std::chrono::milliseconds TickTarget {100};

	Deque<LogLine> lines;
	Deque<int64_t> typeIndices[4];
	int64_t firstLineNumber = 0;

	uint8_t activeTab = 0;
	bool followTail = true;
	uint64_t scrollPosition = 0;

	String input;
	HVector<String> history;
	std::size_t historyIndex = 0;

	ESessionState sessionState = ESessionState::None;
	String sessionDir;
	String donePath;
	OS::Process sessionProcess;
	uint32_t watchedPid = 0;
	String selfPath;
	String logPath;
	VirtualTextFile logFile;
	uint64_t oldestFileLine = 0;
	bool backlogLoaded = false;

	uint16_t columns = 0;
	uint16_t rows = 0;
	uint16_t logTop = 0;
	uint16_t logBottom = 0;
	uint16_t renderedRows = 0;
	bool logFull = false;
	bool scrollBarVisible = false;
	bool repaintNeeded = false;
	String lastStatus;
	bool quitRequested = false;

public:
	explicit ConsoleApp(String sessionDirectory) noexcept;

	void DrawLayout();
	void Run();

private:
	[[nodiscard]] static ELineType ClassifyChildLine(const String& text);
	[[nodiscard]] static String CleanChildLine(const String& raw);
	void AppendLine(ELineType type, String text);
	void AppendLineQuiet(ELineType type, String text);
	void TailFile();
	void FetchHistory(std::size_t count);
	void AppendFileLine(std::size_t line);
	void StoreLine(LogLine&& line);
	void HandleKey(OS::EConsoleKey key, char character);
	void ExecuteCommand();
	void RenderAppends(std::size_t count);
	void RenderLogFull();
	void RenderTabBar();
	void RenderInput();
	void RenderScrollBar();
	void ApplyScroll(int direction);
	[[nodiscard]] std::size_t ViewCount() const;
	[[nodiscard]] const LogLine& ViewLine(std::size_t index) const;
};
} // namespace hbe
