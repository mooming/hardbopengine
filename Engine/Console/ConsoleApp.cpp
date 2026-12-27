// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "ConsoleApp.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>

#if PLATFORM_WINDOWS
#include <windows.h>
#else
#include <signal.h>
#endif // PLATFORM_WINDOWS
#include <filesystem>

#include "Log/Logger.h"
#include "OSAL/OSConsoleWidgets.h"
#include "OSAL/OSFileOpenMode.h"
#include "OSAL/OSInputOutput.h"
#include "OSAL/OSProcess.h"
#include "Test/TestEnv.h"


namespace hbe
{
ConsoleApp::ConsoleApp(String sessionDirectory) noexcept
	: sessionDir(std::move(sessionDirectory))
{
}

namespace
{
constexpr const char* const TabNames[] = {"ALL", "INFO", "WARN", "ERROR", "CONSOLE"};
constexpr const char* const HintLine = " Tab tab | Up/Down history | PgUp/PgDn scroll | End follow | Enter run | q quit ";
constexpr char ConsolePrefix[] = "hbe-console-";
constexpr Index ConsolePrefixBytes = static_cast<Index>(sizeof(ConsolePrefix)) - 1;

[[nodiscard]] bool IsProcessAlive(const uint32_t pid)
{
#if PLATFORM_WINDOWS
	const HANDLE handle = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);

	if (handle == nullptr)
	{
		return false;
	}

	DWORD exitCode = 0;
	const bool alive = ::GetExitCodeProcess(handle, &exitCode) != FALSE && exitCode == STILL_ACTIVE;
	::CloseHandle(handle);

	return alive;
#else
	return ::kill(static_cast<pid_t>(pid), 0) == 0;
#endif // PLATFORM_WINDOWS
}

[[nodiscard]] std::size_t CodePointCount(const String& text)
{
	std::size_t count = 0;
	const char* bytes = text.c_str();
	const Index length = text.Length();

	for (Index index = 0; index < length; ++index)
	{
		if ((static_cast<unsigned char>(bytes[index]) & 0xC0) != 0x80)
		{
			++count;
		}
	}

	return count;
}

[[nodiscard]] String Truncate(const String& text, const std::size_t codePoints)
{
	std::size_t count = 0;
	Index bytes = 0;
	const char* raw = text.c_str();
	const Index length = text.Length();

	while (bytes < length)
	{
		if ((static_cast<unsigned char>(raw[bytes]) & 0xC0) != 0x80)
		{
			if (count == codePoints)
			{
				break;
			}

			++count;
		}

		++bytes;
	}

	return text.SubString(0, bytes);
}

[[nodiscard]] String Padded(const String& text, const std::size_t width)
{
	String fitted = Truncate(text, width);
	const std::size_t missing = width - CodePointCount(fitted);

	for (std::size_t index = 0; index < missing; ++index)
	{
		fitted.AppendSelf(' ');
	}

	return fitted;
}

[[nodiscard]] bool EqualsIgnoreCase(const String& text, const char* lowerName)
{
	const Index length = text.Length();

	if (static_cast<std::size_t>(length) != std::strlen(lowerName))
	{
		return false;
	}

	const char* bytes = text.c_str();

	for (Index index = 0; index < length; ++index)
	{
		if (std::tolower(static_cast<unsigned char>(bytes[index])) != lowerName[index])
		{
			return false;
		}
	}

	return true;
}

[[nodiscard]] String FileNameOf(const String& path)
{
	const Index length = path.Length();
	Index last = -1;

	if (const Index slash = path.FindLast('/'); slash < length)
	{
		last = slash;
	}

	if (const Index backslash = path.FindLast('\\'); backslash < length && backslash > last)
	{
		last = backslash;
	}

	return last < 0 ? path : path.SubString(last + 1, length);
}

[[nodiscard]] bool ReadWholeFile(const String& path, String& outText)
{
	OS::FileHandle handle;
	OS::FileOpenMode readMode;
	readMode.SetReadOnly();

	if (!OS::Open(handle, path.c_str(), readMode))
	{
		return false;
	}

	char buffer[1024];

	while (true)
	{
		const std::size_t bytesRead = OS::Read(handle, buffer, sizeof(buffer));

		if (bytesRead == 0)
		{
			break;
		}

		char chunk[1025];
		std::memcpy(chunk, buffer, bytesRead);
		chunk[bytesRead] = '\0';
		outText.AppendSelf(chunk);
	}

	OS::Close(std::move(handle));

	return true;
}

[[nodiscard]] bool ParseExitCode(const String& text, int& outExitCode)
{
	Index end = 0;
	int exitCode = 0;

	while (end < text.Length() && text.c_str()[end] >= '0' && text.c_str()[end] <= '9')
	{
		exitCode = exitCode * 10 + (text.c_str()[end] - '0');
		++end;
	}

	outExitCode = exitCode;

	return end > 0;
}
} // namespace

ConsoleApp::ELineType ConsoleApp::ClassifyChildLine(const String& text)
{
	if (text.Contains("[Error]"))
	{
		return ConsoleApp::ELineType::Error;
	}

	if (text.Contains("[Warn"))
	{
		return ConsoleApp::ELineType::Warn;
	}

	return ConsoleApp::ELineType::Info;
}

void ConsoleApp::DrawLayout()
{
	OS::Console::ClearScreen();

	OS::Console::TextWindow logWindow(1, 1, columns, static_cast<uint16_t>(rows - 5),
		OS::Console::TextWindow::EBorder::Single);
	OS::Console::TextWindow commandWindow(1, static_cast<uint16_t>(rows - 3), columns, 4,
		OS::Console::TextWindow::EBorder::Single);

	logWindow.SetTitle("Test Log");
	commandWindow.SetTitle("Command");

	logWindow.Draw();
	commandWindow.Draw();

	logTop = 3;
	logBottom = static_cast<uint16_t>(rows - 6);
	std::printf("\033[%u;%ur", logTop, logBottom);
	std::fflush(stdout);

	OS::Console::SetTextColour(OS::EConsoleColour::BrightBlack);
	String separator;

	for (uint16_t index = 0; index < columns; ++index)
	{
		separator.AppendSelf('=');
	}

	OS::Console::WriteAt(1, static_cast<uint16_t>(rows - 4), separator.c_str());
	OS::Console::SetTextColour(OS::EConsoleColour::Default);

	OS::Console::WriteAt(2, static_cast<uint16_t>(rows - 1), HintLine);
	RenderTabBar();
	RenderLogFull();
	RenderInput();
}

void ConsoleApp::Run()
{
	const OS::Process self = OS::Process::GetCurrentProcess();
	selfPath = self.GetPath();

	if (selfPath.IsEmpty())
	{
		Logger::Get("ConsoleApp").OutError("EngineTest --console: cannot resolve the current process path");

		return;
	}

	logPath = sessionDir + "/log";
	donePath = sessionDir + "/done";

	{
		String sessionId = FileNameOf(sessionDir);

		if (sessionId.StartsWith("hbe-console-"))
		{
			sessionId = sessionId.SubString(ConsolePrefixBytes, sessionId.Length());
		}

		if (!sessionId.IsEmpty() && sessionId != String(self.GetId()))
		{
			watchedPid = static_cast<uint32_t>(std::strtoul(sessionId.c_str(), nullptr, 10));
		}
	}

	if (!OS::Console::IsInteractive() || !OS::Console::GetTextMode(columns, rows) || rows < 12 || columns < 40)
	{
		Logger::Get("ConsoleApp").OutError("EngineTest --console: this mode needs an interactive terminal of at least 40x12");

		return;
	}

	{
		String doneText;

		if (ReadWholeFile(donePath, doneText))
		{
			sessionState = doneText.IsEmpty() ? ESessionState::Running : ESessionState::Finished;
		}
	}

	if (sessionState != ESessionState::None)
	{
		logFile.Open(logPath.c_str());
	}

	OS::Console::EnterRawMode();
	OS::Console::EnterDrawMode();
	OS::Console::HideCursor();
	DrawLayout();

	while (!quitRequested)
	{
		char character = '\0';
		const auto key = OS::Console::ReadKey(character, sessionState == ESessionState::Running ? 100 : 500);

		if (key != OS::EConsoleKey::None)
		{
			HandleKey(key, character);
		}

		uint16_t newColumns = 0;
		uint16_t newRows = 0;

		if (OS::Console::GetTextMode(newColumns, newRows) && (newColumns != columns || newRows != rows)
			&& newRows >= 12 && newColumns >= 40)
		{
			columns = newColumns;
			rows = newRows;
			DrawLayout();
		}

		if (sessionState == ESessionState::Running)
		{
			TailFile();

			String doneText;
			int exitCode = 0;

			if (ReadWholeFile(donePath, doneText) && ParseExitCode(doneText, exitCode))
			{
				sessionState = ESessionState::Finished;
				AppendLine(ELineType::Console, String("session finished with code ") + String(exitCode));
				TailFile();
				RenderTabBar();

				if (sessionProcess.IsValid())
				{
					int processExitCode = 0;
					(void) sessionProcess.WaitForExit(0, processExitCode);
				}
			}
			else
			{
				bool sessionGone = false;

				if (sessionProcess.IsValid())
				{
					int processExitCode = 0;
					sessionGone = sessionProcess.WaitForExit(0, processExitCode) == OS::EProcessWaitResult::Exited;
				}
				else if (watchedPid != 0)
				{
					sessionGone = !IsProcessAlive(watchedPid);
				}

				if (sessionGone)
				{
					String finalDoneText;
					int exitCode = 0;

					if (ReadWholeFile(donePath, finalDoneText) && ParseExitCode(finalDoneText, exitCode))
					{
						sessionState = ESessionState::Finished;
						AppendLine(ELineType::Console, String("session finished with code ") + String(exitCode));
						TailFile();
						RenderTabBar();
					}
					else
					{
						AppendLine(ELineType::Console, "the session process is gone; closing the console");
						quitRequested = true;
					}

					const bool readOk = ReadWholeFile(donePath, finalDoneText);
					const bool parseOk = ParseExitCode(finalDoneText, exitCode);

					if (readOk && parseOk)
					{
						sessionState = ESessionState::Finished;
						AppendLine(ELineType::Console, String("session finished with code ") + String(exitCode));
						TailFile();
						RenderTabBar();
					}
					else
					{
						AppendLine(ELineType::Console, "the session process is gone; closing the console");
						quitRequested = true;
					}
				}
			}
		}

		if (watchedPid != 0 && sessionState != ESessionState::None)
		{
			if (OS::Exist(sessionDir + "/stop"))
			{
				AppendLineQuiet(ELineType::Console, "the session asked this console to close");
				quitRequested = true;
			}
		}
	}

	std::fputs("\033[r", stdout);
	std::fflush(stdout);
	OS::Console::ShowCursor();
	OS::Console::ExitDrawMode();
	OS::Console::ExitRawMode();
}

void ConsoleApp::AppendLine(const ELineType type, String text)
{
	AppendLineQuiet(type, std::move(text));
	RenderAppends(1);
}

void ConsoleApp::AppendLineQuiet(const ELineType type, String text)
{
	StoreLine(LogLine{type, std::move(text), 0, false});
}

void ConsoleApp::StoreLine(LogLine&& line)
{
	const auto lineNumber = static_cast<int64_t>(firstLineNumber + lines.Size());
	lines.PushBack(std::move(line));
	typeIndices[static_cast<std::size_t>(lines.Back().type)].PushBack(lineNumber);

	while (static_cast<std::size_t>(lines.Size()) > MaxLines)
	{
		if (lines.Front().fromFile)
		{
			oldestFileLine = lines.Front().fileLine + 1;
		}

		lines.PopFront();
		++firstLineNumber;

		for (auto& indices : typeIndices)
		{
			while (!indices.IsEmpty() && indices.Front() < firstLineNumber)
			{
				indices.PopFront();
			}
		}

		repaintNeeded = true;
	}
}

void ConsoleApp::RenderAppends(const std::size_t count)
{
	if (repaintNeeded)
	{
		repaintNeeded = false;
		RenderLogFull();

		return;
	}

	if (count == 0 || !followTail)
	{
		return;
	}

	const auto height = static_cast<std::size_t>(logBottom - logTop + 1);

	if (activeTab != 0 || (logFull && count > height))
	{
		RenderLogFull();

		return;
	}

	if (logFull)
	{
		OS::Console::SetCursorPosition(1, logBottom);

		for (std::size_t index = 0; index < count; ++index)
		{
			std::fputs("\n", stdout);
		}

		std::fflush(stdout);
		OS::Console::WriteAt(2, logBottom, Padded(ViewLine(ViewCount() - 1).text, columns - 3).c_str());

		return;
	}

	for (std::size_t index = 0; index < count && renderedRows < height; ++index)
	{
		const std::size_t viewIndex = ViewCount() - count + index;
		OS::Console::WriteAt(2, static_cast<uint16_t>(logTop + renderedRows),
			Padded(ViewLine(viewIndex).text, columns - 3).c_str());
		++renderedRows;
	}

	logFull = renderedRows >= height;
}

String ConsoleApp::CleanChildLine(const String& raw)
{
	const char* bytes = raw.c_str();
	const Index length = raw.Length();
	String text;

	for (Index index = 0; index < length; ++index)
	{
		if (bytes[index] == '\033')
		{
			while (index < length && bytes[index] != 'm' && bytes[index] != 'H' && bytes[index] != 'J'
				&& bytes[index] != 'K' && bytes[index] != 'r' && bytes[index] != 'A' && bytes[index] != 'B'
				&& bytes[index] != 'C' && bytes[index] != 'D' && bytes[index] != 'f')
			{
				++index;
			}

			continue;
		}

		text.AppendSelf(bytes[index]);
	}

	while (!text.IsEmpty())
	{
		const char last = text.c_str()[text.Length() - 1];

		if (last != '\r' && last != ' ')
		{
			break;
		}

		text = text.SubString(0, text.Length() - 1);
	}

	return text;
}

void ConsoleApp::TailFile()
{
	if (!logFile.IsOpen() && !logFile.Open(logPath.c_str()))
	{
		return;
	}

	if (!backlogLoaded && lines.IsEmpty() && logFile.GetLineCount() > 0)
	{
		backlogLoaded = true;

		for (std::size_t line = 0; line < logFile.GetLineCount(); ++line)
		{
			AppendFileLine(line);
		}

		RenderLogFull();

		return;
	}

	backlogLoaded = true;

	const std::size_t known = logFile.GetLineCount();
	logFile.Refresh(ERefreshPolicy::AssumeAppend);

	for (std::size_t line = known; line < logFile.GetLineCount(); ++line)
	{
		AppendFileLine(line);
	}

	RenderAppends(logFile.GetLineCount() - known);
}

void ConsoleApp::AppendFileLine(const std::size_t line)
{
	const size_t start = logFile.GetLineOffset(line);
	const size_t end = logFile.GetLineOffset(line + 1);

	if (start == VirtualTextFile::InvalidOffset || end == VirtualTextFile::InvalidOffset || end <= start + 1)
	{
		return;
	}

	char buffer[MaxLineBytes];
	const size_t contentBytes = std::min(end - start - 1, sizeof(buffer) - 1);
	logFile.ReadLine(line, buffer, contentBytes);
	buffer[contentBytes] = '\0';

	String text;
	text.AppendSelf(buffer);
	text = CleanChildLine(text);

	if (text.IsEmpty())
	{
		return;
	}

	StoreLine(LogLine{ClassifyChildLine(text), std::move(text), line, true});
}

void ConsoleApp::FetchHistory(const std::size_t count)
{
	if (!logFile.IsOpen() || count == 0)
	{
		return;
	}

	std::size_t fetched = 0;
	uint64_t fileLine = oldestFileLine;

	while (fetched < count && fileLine > 0)
	{
		--fileLine;

		const size_t start = logFile.GetLineOffset(fileLine);
		const size_t end = logFile.GetLineOffset(fileLine + 1);

		if (start == VirtualTextFile::InvalidOffset || end == VirtualTextFile::InvalidOffset)
		{
			break;
		}

		char buffer[MaxLineBytes];
		const size_t contentBytes = std::min(end - start - 1, sizeof(buffer) - 1);
		logFile.ReadLine(fileLine, buffer, contentBytes);
		buffer[contentBytes] = '\0';

		String text;
		text.AppendSelf(buffer);
		text = CleanChildLine(text);

		--firstLineNumber;

		if (!text.IsEmpty())
		{
			const auto type = ClassifyChildLine(text);
			lines.PushFront(LogLine{type, std::move(text), fileLine, true});
			typeIndices[static_cast<std::size_t>(type)].PushFront(firstLineNumber);
			++fetched;
		}

		oldestFileLine = fileLine;
	}

	repaintNeeded = true;
}
void ConsoleApp::HandleKey(const OS::EConsoleKey key, const char character)
{
	switch (key)
	{
	case OS::EConsoleKey::Character:
		if (character == 'q' && input.IsEmpty())
		{
			quitRequested = true;

			return;
		}

		input.AppendSelf(character);
		RenderInput();

		return;
	case OS::EConsoleKey::Space:
		input.AppendSelf(' ');
		RenderInput();

		return;
	case OS::EConsoleKey::Backspace:
		while (!input.IsEmpty())
		{
			const char last = input.c_str()[input.Length() - 1];
			input = input.SubString(0, input.Length() - 1);

			if ((static_cast<unsigned char>(last) & 0xC0) != 0x80)
			{
				break;
			}
		}

		RenderInput();

		return;
	case OS::EConsoleKey::Delete:
		return;
	case OS::EConsoleKey::Escape:
		quitRequested = true;

		return;
	case OS::EConsoleKey::Tab:
		activeTab = static_cast<uint8_t>((activeTab + 1) % 5);
		followTail = true;
		scrollPosition = 0;
		RenderTabBar();
		RenderLogFull();

		return;
	case OS::EConsoleKey::Enter:
		ExecuteCommand();

		return;
	case OS::EConsoleKey::Up:
		if (history.empty())
		{
			return;
		}

		historyIndex = historyIndex == 0 ? history.size() - 1 : historyIndex - 1;
		input = history[historyIndex].Clone();
		RenderInput();

		return;
	case OS::EConsoleKey::Down:
		if (history.empty() || historyIndex >= history.size())
		{
			return;
		}

		++historyIndex;

		if (historyIndex >= history.size())
		{
			input = String();
		}
		else
		{
			input = history[historyIndex].Clone();
		}

		RenderInput();

		return;
	case OS::EConsoleKey::PageUp:
		ApplyScroll(-1);

		return;
	case OS::EConsoleKey::PageDown:
		ApplyScroll(1);

		return;
	case OS::EConsoleKey::Home:
		followTail = false;
		scrollPosition = 0;
		RenderLogFull();

		return;
	case OS::EConsoleKey::End:
		followTail = true;
		RenderLogFull();

		return;
	default:
		return;
	}
}

void ConsoleApp::ExecuteCommand()
{
	if (input.IsEmpty())
	{
		return;
	}

	const String command = input;
	input = String();
	history.push_back(command);
	historyIndex = history.size();

	AppendLine(ELineType::Console, String("> ") + command);

	const Index space = command.Find(' ');
	const bool hasSpace = space < command.Length();
	const String head = hasSpace ? command.SubString(0, space) : command;
	const String rest = hasSpace ? command.SubString(space + 1, command.Length()) : String();

	if (head == "run")
	{
		String name = rest;
		constexpr const char* const CollectionPrefix = "--collection ";

		if (name.StartsWith(CollectionPrefix))
		{
			name = name.SubString(std::strlen(CollectionPrefix));
		}

		String sessionId = FileNameOf(sessionDir);

		if (sessionId.StartsWith("hbe-console-"))
		{
			sessionId = sessionId.SubString(ConsolePrefixBytes, sessionId.Length());
		}

		HVector<String> owned;
		owned.push_back("--adopt");
		owned.push_back(String("--session=") + sessionId);

		if (name.IsEmpty())
		{
			owned.push_back("--all");
		}
		else
		{
			owned.push_back("--collection");
			owned.push_back(name);
		}

		HVector<const char*> arguments;

		for (const auto& argument : owned)
		{
			arguments.push_back(argument.c_str());
		}

		logFile.Close();
		oldestFileLine = 0;
		backlogLoaded = true;

		for (auto& line : lines)
		{
			line.fromFile = false;
		}

		std::filesystem::create_directories(sessionDir.c_str());
		{
			OS::FileHandle doneTruncate;
			OS::FileOpenMode truncateMode;
			truncateMode.SetWriteOnly();
			truncateMode.SetCreate();
			truncateMode.SetTruncate();

			if (OS::Open(doneTruncate, donePath.c_str(), truncateMode))
			{
				OS::Close(std::move(doneTruncate));
			}
		}
		{
			OS::FileHandle logWrite;
			OS::FileOpenMode truncateMode;
			truncateMode.SetWriteOnly();
			truncateMode.SetCreate();
			truncateMode.SetTruncate();

			if (OS::Open(logWrite, logPath.c_str(), truncateMode))
			{
				OS::Close(std::move(logWrite));
			}
		}

		if (sessionState == ESessionState::Running)
		{
			AppendLine(ELineType::Console, "a session is already running");
			RenderInput();

			return;
		}

		OS::ProcessSpawnDesc desc;
		desc.path = selfPath.c_str();

		for (const char* argument : arguments)
		{
			desc.arguments.push_back(argument);
		}

		if (sessionProcess.IsValid())
		{
			int processExitCode = 0;
			(void) sessionProcess.WaitForExit(0, processExitCode);
		}

		if (!sessionProcess.Spawn(desc))
		{
			AppendLine(ELineType::Console, "session spawn failed");
			RenderInput();

			return;
		}

		sessionState = ESessionState::Running;
		AppendLine(ELineType::Console, name.IsEmpty() ? String("session started: the whole suite runs here")
			: String("session started: ") + name);
		RenderTabBar();
	}
	else if (head == "list")
	{
		const auto& testEnv = TestEnv::GetEnv();
		AppendLine(ELineType::Console, String(testEnv.GetCollectionCount()) + " collections");

		for (std::size_t index = 0; index < testEnv.GetCollectionCount(); ++index)
		{
			const auto& collection = testEnv.GetCollection(index);
			AppendLine(ELineType::Console, String("  ") + collection.GetName() + " ("
				+ String(collection.GetTestCount()) + ")");
		}
	}
	else if (head == "tab")
	{
		for (std::size_t index = 0; index < 5; ++index)
		{
			if (EqualsIgnoreCase(rest, TabNames[index]))
			{
				activeTab = static_cast<uint8_t>(index);
				followTail = true;
				scrollPosition = 0;
				RenderTabBar();
				RenderLogFull();

				return;
			}
		}

		AppendLine(ELineType::Console, String("unknown tab '") + rest + "' (all, info, warn, error, console)");
	}
	else if (head == "clear")
	{
		lines.Clear();
		backlogLoaded = true;

		for (auto& indices : typeIndices)
		{
			indices.Clear();
		}

		firstLineNumber = 0;
		renderedRows = 0;
		logFull = false;
		RenderLogFull();
	}
	else if (head == "help")
	{
		AppendLine(ELineType::Console, "run [collection]   run the whole suite or one collection in this window");
		AppendLine(ELineType::Console, "list               list the test collections");
		AppendLine(ELineType::Console, "tab <name>         switch the log filter");
		AppendLine(ELineType::Console, "clear              drop all buffered lines");
		AppendLine(ELineType::Console, "quit               close the console");
	}
	else if (head == "quit" || head == "exit")
	{
		quitRequested = true;
	}
	else
	{
		AppendLine(ELineType::Console, String("unknown command '") + head + "' (try help)");
	}

	RenderInput();
}

void ConsoleApp::RenderLogFull()
{
	const auto height = static_cast<std::size_t>(logBottom - logTop + 1);
	const std::size_t viewCount = ViewCount();
	const std::size_t firstVisible = followTail ? (viewCount > height ? viewCount - height : 0) : scrollPosition;

	for (std::size_t row = 0; row < height; ++row)
	{
		const std::size_t viewIndex = firstVisible + row;

		if (viewIndex >= viewCount)
		{
			OS::Console::WriteAt(2, static_cast<uint16_t>(logTop + row),
				Padded(String(), columns - 3).c_str());

			continue;
		}

		OS::Console::WriteAt(2, static_cast<uint16_t>(logTop + row),
			Padded(ViewLine(viewIndex).text, columns - 3).c_str());
	}

	renderedRows = static_cast<uint16_t>(firstVisible < viewCount ? std::min(viewCount - firstVisible, height) : 0);
	logFull = firstVisible + height >= viewCount;

	RenderScrollBar();
}

void ConsoleApp::RenderScrollBar()
{
	const auto trackHeight = static_cast<std::size_t>(logBottom - logTop + 1);
	const std::size_t viewTotal = ViewCount();

	if (viewTotal <= trackHeight)
	{
		if (scrollBarVisible)
		{
			scrollBarVisible = false;

			for (std::size_t row = 0; row < trackHeight; ++row)
			{
				OS::Console::WriteAt(static_cast<uint16_t>(columns - 1), static_cast<uint16_t>(logTop + row), " ");
			}
		}

		return;
	}

	const std::size_t visibleTop = followTail ? viewTotal - trackHeight : scrollPosition;
	const std::size_t thumbRows = std::max(trackHeight * trackHeight / viewTotal, static_cast<std::size_t>(1));
	const std::size_t scrollable = viewTotal - trackHeight;
	const std::size_t thumbTop = visibleTop * (trackHeight - thumbRows) / scrollable;

	for (std::size_t row = 0; row < trackHeight; ++row)
	{
		const bool onThumb = row >= thumbTop && row < thumbTop + thumbRows;
		OS::Console::SetTextColour(onThumb ? OS::EConsoleColour::BrightWhite : OS::EConsoleColour::BrightBlack);
		OS::Console::WriteAt(static_cast<uint16_t>(columns - 1), static_cast<uint16_t>(logTop + row),
			onThumb ? "\xE2\x96\x88" : "\xE2\x96\x91");
	}

	OS::Console::SetTextColour(OS::EConsoleColour::Default);
	scrollBarVisible = true;
}

void ConsoleApp::RenderTabBar()
{
	uint16_t column = 2;

	for (std::size_t index = 0; index < 5; ++index)
	{
		const String label = String("[") + TabNames[index] + "] ";
		OS::Console::SetTextColour(index == activeTab ? OS::EConsoleColour::BrightWhite
			: OS::EConsoleColour::BrightBlack);
		OS::Console::WriteAt(column, 2, label.c_str());
		column = static_cast<uint16_t>(column + label.Length());
	}

	const char* status = nullptr;

	switch (sessionState)
	{
		case ESessionState::Running: status = "session: running"; break;
		case ESessionState::Finished: status = "session: finished"; break;
		default: status = "session: none    "; break;
	}

	const String statusText = status;

	if (statusText != lastStatus)
	{
		OS::Console::SetTextColour(OS::EConsoleColour::BrightCyan);
		OS::Console::WriteAt(static_cast<uint16_t>(columns - statusText.Length() - 1), 2, statusText.c_str());
		lastStatus = statusText;
	}

	OS::Console::SetTextColour(OS::EConsoleColour::Default);
}

void ConsoleApp::RenderInput()
{
	OS::Console::SetTextColour(OS::EConsoleColour::BrightWhite);
	OS::Console::WriteAt(2, static_cast<uint16_t>(rows - 2), Padded(String("> ") + input, columns - 3).c_str());
	OS::Console::SetCursorPosition(static_cast<uint16_t>(3 + input.Length()), static_cast<uint16_t>(rows - 2));
	OS::Console::SetTextColour(OS::EConsoleColour::Default);
}

void ConsoleApp::ApplyScroll(const int direction)
{
	const auto height = static_cast<uint64_t>(logBottom - logTop + 1);

	if (direction < 0)
	{
		followTail = false;

		if (scrollPosition == 0)
		{
			FetchHistory(height);
		}
		else
		{
			scrollPosition = scrollPosition > height ? scrollPosition - height : 0;
		}
	}
	else if (!followTail)
	{
		scrollPosition += height;

		if (scrollPosition + height >= ViewCount())
		{
			followTail = true;
		}
	}

	RenderLogFull();
}

std::size_t ConsoleApp::ViewCount() const
{
	return activeTab == 0 ? lines.Size() : typeIndices[activeTab - 1].Size();
}

const ConsoleApp::LogLine& ConsoleApp::ViewLine(const std::size_t index) const
{
	const auto line = static_cast<int>(index);

	if (activeTab == 0)
	{
		return lines[line];
	}

	return lines[static_cast<int>(typeIndices[activeTab - 1][line] - firstLineNumber)];
}
} // namespace hbe
