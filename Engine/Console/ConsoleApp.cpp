// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "ConsoleApp.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#if PLATFORM_WINDOWS
#include <windows.h>
#else
#include <signal.h>
#endif // PLATFORM_WINDOWS
#include <filesystem>
#include <fstream>

#include "OSAL/OSConsoleWidgets.h"
#include "OSAL/OSFileOpenMode.h"
#include "OSAL/OSInputOutput.h"
#include "OSAL/OSProcess.h"
#include "Test/TestEnv.h"


namespace hbe
{
ConsoleApp::ConsoleApp(std::string sessionDirectory) noexcept
	: sessionDir(std::move(sessionDirectory))
{
}

namespace
{
constexpr const char* const TabNames[] = {"ALL", "INFO", "WARN", "ERROR", "CONSOLE"};
constexpr const char* const HintLine = " Tab tab | Up/Down history | PgUp/PgDn scroll | End follow | Enter run | q quit ";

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

[[nodiscard]] std::size_t CodePointCount(const std::string& text)
{
	std::size_t count = 0;

	for (const char byte : text)
	{
		if ((static_cast<unsigned char>(byte) & 0xC0) != 0x80)
		{
			++count;
		}
	}

	return count;
}

[[nodiscard]] std::string Truncate(const std::string& text, const std::size_t codePoints)
{
	std::size_t count = 0;
	std::size_t bytes = 0;

	while (bytes < text.size())
	{
		if ((static_cast<unsigned char>(text[bytes]) & 0xC0) != 0x80)
		{
			if (count == codePoints)
			{
				break;
			}

			++count;
		}

		++bytes;
	}

	return text.substr(0, bytes);
}

[[nodiscard]] std::string Padded(const std::string& text, const std::size_t width)
{
	std::string fitted = Truncate(text, width);
	fitted.append(width - CodePointCount(fitted), ' ');

	return fitted;
}
} // namespace

ConsoleApp::ELineType ConsoleApp::ClassifyChildLine(const std::string& text)
{
	if (text.find("[Error]") != std::string::npos)
	{
		return ConsoleApp::ELineType::Error;
	}

	if (text.find("[Warn") != std::string::npos)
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
	const std::string separator(columns, '=');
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

	if (selfPath.empty())
	{
		std::fprintf(stderr, "EngineTest --console: cannot resolve the current process path\n");

		return;
	}

	logPath = sessionDir + "/log";
	donePath = sessionDir + "/done";

	{
		const OS::Process self = OS::Process::GetCurrentProcess();
		std::string sessionId = std::filesystem::path(sessionDir).filename().string();
		sessionId.erase(0, std::strlen("hbe-console-"));

		if (!sessionId.empty() && sessionId != std::to_string(self.GetId()))
		{
			watchedPid = static_cast<uint32_t>(std::strtoul(sessionId.c_str(), nullptr, 10));
		}
	}

	if (!OS::Console::IsInteractive() || !OS::Console::GetTextMode(columns, rows) || rows < 12 || columns < 40)
	{
		std::fprintf(stderr, "EngineTest --console: this mode needs an interactive terminal of at least 40x12\n");

		return;
	}

	{
		std::ifstream done(donePath);

		if (done)
		{
			sessionState = done.peek() == std::ifstream::traits_type::eof() ? ESessionState::Running : ESessionState::Finished;
		}
	}

	if (sessionState != ESessionState::None)
	{
		OS::FileOpenMode readMode;
		readMode.SetReadOnly();
		OS::Open(logRead, logPath.c_str(), readMode);
	}

	readBuffer.resize(MaxChunkBytes);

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

			std::ifstream done(donePath);
			int exitCode = 0;

			if (done && done >> exitCode)
			{
				sessionState = ESessionState::Finished;
				AppendLine(ELineType::Console, "session finished with code " + std::to_string(exitCode));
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
					AppendLine(ELineType::Console, "the session process is gone; closing the console");
					quitRequested = true;
				}
			}
		}

		if (watchedPid != 0 && sessionState != ESessionState::None)
		{
			std::ifstream stop(sessionDir + "/stop");

			if (stop)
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

void ConsoleApp::AppendLine(const ELineType type, std::string text)
{
	AppendLineQuiet(type, std::move(text));
	RenderAppends(1);
}

void ConsoleApp::AppendLineQuiet(const ELineType type, std::string text)
{
	lines.push_back(LogLine{type, std::move(text)});
	typeIndices[static_cast<std::size_t>(type)].push_back(firstLineNumber + lines.size() - 1);

	while (lines.size() > MaxLines)
	{
		lines.pop_front();
		++firstLineNumber;

		for (auto& indices : typeIndices)
		{
			while (!indices.empty() && indices.front() < firstLineNumber)
			{
				indices.pop_front();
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

bool ConsoleApp::AppendChildLine(const std::string& raw)
{
	std::string text;
	text.reserve(raw.size());

	for (std::size_t index = 0; index < raw.size(); ++index)
	{
		if (raw[index] == '\033')
		{
			while (index < raw.size() && raw[index] != 'm' && raw[index] != 'H' && raw[index] != 'J'
				&& raw[index] != 'K' && raw[index] != 'r' && raw[index] != 'A' && raw[index] != 'B'
				&& raw[index] != 'C' && raw[index] != 'D' && raw[index] != 'f')
			{
				++index;
			}

			continue;
		}

		text.push_back(raw[index]);
	}

	while (!text.empty() && (text.back() == '\r' || text.back() == ' '))
	{
		text.pop_back();
	}

	if (text.empty())
	{
		return false;
	}

	AppendLineQuiet(ClassifyChildLine(text), std::move(text));

	return true;
}

void ConsoleApp::TailFile()
{
	if (!logRead.IsValid())
	{
		return;
	}

	const auto tickStart = std::chrono::steady_clock::now();
	std::size_t appended = 0;

	while (true)
	{
		const auto bytesRead = OS::Read(logRead, readBuffer.data(), chunkBytes);

		if (bytesRead == 0)
		{
			break;
		}

		std::size_t start = 0;

		for (std::size_t index = 0; index < bytesRead; ++index)
		{
			if (readBuffer[index] != '\n')
			{
				continue;
			}

			pendingBytes.append(readBuffer.data() + start, index - start);

			if (AppendChildLine(pendingBytes))
			{
				++appended;
			}

			pendingBytes.clear();
			start = index + 1;
		}

		pendingBytes.append(readBuffer.data() + start, bytesRead - start);

		const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
			std::chrono::steady_clock::now() - tickStart);

		if (bytesRead < chunkBytes)
		{
			break;
		}

		if (elapsed >= TickTarget)
		{
			chunkBytes = std::max(chunkBytes / 2, MinChunkBytes);

			break;
		}

		if (elapsed < TickTarget / 2)
		{
			chunkBytes = std::min(chunkBytes * 2, MaxChunkBytes);
		}
	}

	RenderAppends(appended);
}

void ConsoleApp::HandleKey(const OS::EConsoleKey key, const char character)
{
	switch (key)
	{
	case OS::EConsoleKey::Character:
		if (character == 'q' && input.empty())
		{
			quitRequested = true;

			return;
		}

		input += character;
		RenderInput();

		return;
	case OS::EConsoleKey::Space:
		input += ' ';
		RenderInput();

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
		input = history[historyIndex];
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
			input.clear();
		}
		else
		{
			input = history[historyIndex];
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
	if (input.empty())
	{
		return;
	}

	const std::string command = input;
	input.clear();
	history.push_back(command);
	historyIndex = history.size();

	AppendLine(ELineType::Console, "> " + command);

	const std::size_t space = command.find(' ');
	const std::string head = command.substr(0, space);
	const std::string rest = space == std::string::npos ? "" : command.substr(space + 1);

	if (head == "run")
	{
		std::string name = rest;
		constexpr std::string_view CollectionPrefix = "--collection ";

		if (name.starts_with(CollectionPrefix))
		{
			name.erase(0, CollectionPrefix.size());
		}

		std::string sessionId = std::filesystem::path(sessionDir).filename().string();
		sessionId.erase(0, std::strlen("hbe-console-"));

		std::vector<std::string> owned;
		owned.push_back("--adopt");
		owned.push_back("--session=" + sessionId);

		if (name.empty())
		{
			owned.push_back("--all");
		}
		else
		{
			owned.push_back("--collection");
			owned.push_back(name);
		}

		std::vector<const char*> arguments;

		for (const auto& argument : owned)
		{
			arguments.push_back(argument.c_str());
		}

		if (logRead.IsValid())
		{
			OS::Close(std::move(logRead));
		}

		std::filesystem::create_directories(sessionDir);
		std::ofstream(donePath, std::ios::trunc);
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

		OS::FileOpenMode readMode;
		readMode.SetReadOnly();

		if (!OS::Open(logRead, logPath.c_str(), readMode))
		{
			AppendLine(ELineType::Console, "cannot read the session log " + logPath);
			RenderInput();

			return;
		}

		sessionState = ESessionState::Running;
		AppendLine(ELineType::Console, name.empty() ? "session started: the whole suite runs here"
			: "session started: " + name);
		RenderTabBar();
	}
	else if (head == "list")
	{
		const auto& testEnv = TestEnv::GetEnv();
		AppendLine(ELineType::Console, std::to_string(testEnv.GetCollectionCount()) + " collections");

		for (std::size_t index = 0; index < testEnv.GetCollectionCount(); ++index)
		{
			const auto& collection = testEnv.GetCollection(index);
			AppendLine(ELineType::Console, std::string("  ") + collection.GetName() + " ("
				+ std::to_string(collection.GetTestCount()) + ")");
		}
	}
	else if (head == "tab")
	{
		std::string lower = rest;

		for (char& character : lower)
		{
			character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
		}

		for (std::size_t index = 0; index < 5; ++index)
		{
			std::string name = TabNames[index];

			for (char& character : name)
			{
				character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
			}

			if (lower == name)
			{
				activeTab = static_cast<uint8_t>(index);
				followTail = true;
				scrollPosition = 0;
				RenderTabBar();
				RenderLogFull();

				return;
			}
		}

		AppendLine(ELineType::Console, "unknown tab '" + rest + "' (all, info, warn, error, console)");
	}
	else if (head == "clear")
	{
		lines.clear();

		for (auto& indices : typeIndices)
		{
			indices.clear();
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
		AppendLine(ELineType::Console, "unknown command '" + head + "' (try help)");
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
				Padded("", columns - 3).c_str());

			continue;
		}

		OS::Console::WriteAt(2, static_cast<uint16_t>(logTop + row),
			Padded(ViewLine(viewIndex).text, columns - 3).c_str());
	}

	renderedRows = static_cast<uint16_t>(firstVisible < viewCount ? std::min(viewCount - firstVisible, height) : 0);
	logFull = firstVisible + height >= viewCount;
}

void ConsoleApp::RenderTabBar()
{
	uint16_t column = 2;

	for (std::size_t index = 0; index < 5; ++index)
	{
		const std::string label = std::string("[") + TabNames[index] + "] ";
		OS::Console::SetTextColour(index == activeTab ? OS::EConsoleColour::BrightWhite
			: OS::EConsoleColour::BrightBlack);
		OS::Console::WriteAt(column, 2, label.c_str());
		column = static_cast<uint16_t>(column + label.size());
	}

	const char* status = nullptr;

	switch (sessionState)
	{
		case ESessionState::Running: status = "session: running"; break;
		case ESessionState::Finished: status = "session: finished"; break;
		default: status = "session: none    "; break;
	}

	const std::string statusText = status;

	if (statusText != lastStatus)
	{
		OS::Console::SetTextColour(OS::EConsoleColour::BrightCyan);
		OS::Console::WriteAt(static_cast<uint16_t>(columns - statusText.size() - 1), 2, statusText.c_str());
		lastStatus = statusText;
	}

	OS::Console::SetTextColour(OS::EConsoleColour::Default);
}

void ConsoleApp::RenderInput()
{
	OS::Console::SetTextColour(OS::EConsoleColour::BrightWhite);
	OS::Console::WriteAt(2, static_cast<uint16_t>(rows - 2), Padded("> " + input, columns - 3).c_str());
	OS::Console::SetCursorPosition(static_cast<uint16_t>(3 + input.size()), static_cast<uint16_t>(rows - 2));
	OS::Console::SetTextColour(OS::EConsoleColour::Default);
}

void ConsoleApp::ApplyScroll(const int direction)
{
	const auto height = static_cast<uint64_t>(logBottom - logTop + 1);

	if (direction < 0)
	{
		followTail = false;
		scrollPosition = scrollPosition > height ? scrollPosition - height : 0;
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
	return activeTab == 0 ? lines.size() : typeIndices[activeTab - 1].size();
}

const ConsoleApp::LogLine& ConsoleApp::ViewLine(const std::size_t index) const
{
	if (activeTab == 0)
	{
		return lines[index];
	}

	return lines[typeIndices[activeTab - 1][index] - firstLineNumber];
}
} // namespace hbe
