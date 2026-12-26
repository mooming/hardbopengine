// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "ConsoleDemo.h"

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "OSAL/OSConsole.h"
#include "OSAL/OSConsoleWidgets.h"
#include "OSAL/OSProcess.h"


namespace hbe
{
namespace ConsoleDemo
{
namespace
{
using OS::EConsoleColor;

constexpr auto SceneDuration = std::chrono::milliseconds(2600);

struct BannerLetter
{
	const char* rows[5];
	uint8_t width;
};

const BannerLetter Banner[] = {
	{{"█   █", "█   █", "█████", "█   █", "█   █"}, 5},
	{{" ███ ", "█   █", "█████", "█   █", "█   █"}, 5},
	{{"████ ", "█   █", "████ ", "█  █ ", "█   █"}, 5},
	{{"████ ", "█   █", "█   █", "█   █", "████ "}, 5},
	{{"████ ", "█   █", "████ ", "█   █", "████ "}, 5},
	{{" ███ ", "█   █", "█   █", "█   █", " ███ "}, 5},
	{{"████ ", "█   █", "████ ", "█    ", "█    "}, 5},
	{{"█", "█", "█", " ", "█"}, 1},
};

void HandleKey(const OS::EConsoleKey key, const char character, bool& quit, bool& skip)
{
	if (key == OS::EConsoleKey::Escape)
	{
		quit = true;

		return;
	}

	if (key == OS::EConsoleKey::Character && (character == 'q' || character == 'Q'))
	{
		quit = true;

		return;
	}

	if (key != OS::EConsoleKey::None && key != OS::EConsoleKey::Unknown)
	{
		skip = true;
	}
}

void WaitFrames(const std::size_t frameCount, bool& quit)
{
	const auto deadline = std::chrono::steady_clock::now() + SceneDuration;

	for (std::size_t frame = 0; frame < frameCount; ++frame)
	{
		char character = '\0';
		const auto key = OS::Console::ReadKey(character, 100);

		bool skip = false;
		HandleKey(key, character, quit, skip);

		if (quit || skip)
		{
			return;
		}

		if (std::chrono::steady_clock::now() >= deadline)
		{
			return;
		}
	}
}

void ShowBanner(bool& quit)
{
	OS::Console::ClearScreen();

	constexpr EConsoleColor Wave[] = {EConsoleColor::BrightRed, EConsoleColor::BrightYellow,
		EConsoleColor::BrightGreen, EConsoleColor::BrightCyan, EConsoleColor::BrightBlue,
		EConsoleColor::BrightMagenta, EConsoleColor::BrightWhite};
	constexpr auto WaveSize = sizeof(Wave) / sizeof(Wave[0]);
	constexpr auto LetterCount = sizeof(Banner) / sizeof(Banner[0]);

	OS::Console::TextWindow window(8, 3, 46, 9, OS::Console::TextWindow::EBorder::Double);
	window.SetTitle("Hardbop");
	window.Draw();

	for (std::size_t frame = 0; frame < 26 && !quit; ++frame)
	{
		auto column = 2;

		for (std::size_t index = 0; index < LetterCount; ++index)
		{
			const auto& letter = Banner[index];

			OS::Console::SetTextColor(Wave[(index + frame) % WaveSize]);

			for (std::size_t row = 0; row < 5; ++row)
			{
				window.WriteAt(static_cast<uint16_t>(column), static_cast<uint16_t>(1 + row), letter.rows[row]);
			}

			column += letter.width + 1;
		}

		OS::Console::SetTextColor(EConsoleColor::BrightWhite);
		window.WriteAt(2, 7, "the engine's console demo");

		OS::Console::WriteAt(8, 12, "  any key: next scene      q: quit  ");
		OS::Console::WriteAt(8, 14, "  \u266a \u266b  hard bop  \u266b \u266a  ");

		WaitFrames(3, quit);
	}

	OS::Console::ResetColors();
}

void ShowPalette(bool& quit)
{
	OS::Console::ClearScreen();
	OS::Console::SetTextColor(EConsoleColor::BrightWhite);
	OS::Console::WriteAt(8, 3, "Text and background colors - sixteen of each, plus default");

	for (uint8_t index = 0; index < 16; ++index)
	{
		const auto color = static_cast<EConsoleColor>(index);
		const auto column = 8 + (index % 8) * 8;
		const auto row = 6 + (index / 8) * 2;

		OS::Console::SetTextColor(color);
		OS::Console::WriteAt(static_cast<uint16_t>(column), static_cast<uint16_t>(row),
			"\xE2\x96\x93\xE2\x96\x93\xE2\x96\x93\xE2\x96\x93");

		OS::Console::SetBackgroundColor(color);
		OS::Console::SetTextColor(EConsoleColor::Black);
		OS::Console::WriteAt(static_cast<uint16_t>(column), static_cast<uint16_t>(row + 1), " text ");

		OS::Console::ResetColors();
	}

	OS::Console::SetTextColor(EConsoleColor::BrightWhite);
	OS::Console::WriteAt(8, 11, "any key: next scene      q: quit");

	WaitFrames(26, quit);
	OS::Console::ResetColors();
}

void ShowCapabilities(bool& quit)
{
	OS::Console::ClearScreen();

	uint16_t columns = 0;
	uint16_t rows = 0;
	const bool haveSize = OS::Console::GetTextMode(columns, rows);

	OS::Console::Table table({{"Capability", 18}, {"What this window shows", 42}});
	table.AddRow({"Draw mode", "alternate screen buffer, restored on exit"});
	table.AddRow({"Cursor control", "hidden while rendering"});
	table.AddRow({"Colors", "sixteen foregrounds and backgrounds"});
	table.AddRow({"Text mode", "terminal size in cells"});
	table.AddRow({"Raw keys", "arrows, space, enter, escape"});
	table.AddRow({"Process spawn", "the monitor scene, next"});

	if (haveSize && columns > 0)
	{
		table.SetCell(3, 1,
			(std::to_string(columns) + " x " + std::to_string(rows) + " cells right now").c_str(),
			EConsoleColor::BrightGreen);
	}

	OS::Console::SetTextColor(EConsoleColor::BrightYellow);
	table.Render(8, 3);

	OS::Console::SetTextColor(EConsoleColor::BrightWhite);
	OS::Console::WriteAt(8, 14, "any key: next scene      q: quit");

	WaitFrames(26, quit);
	OS::Console::ResetColors();
}

struct MonitorRow
{
	OS::Process process;
	std::string label;
	std::chrono::steady_clock::time_point startedAt;
	bool finished = false;
	int exitCode = 0;
	bool killed = false;
};

void RenderMonitor(OS::Console::Table& table, const std::vector<MonitorRow>& rows,
	const std::size_t finishedCount)
{
	OS::Console::SetTextColor(EConsoleColor::BrightWhite);

	char title[64];
	std::snprintf(title, sizeof(title), "Process monitor - %zu of %zu finished", finishedCount, rows.size());
	OS::Console::WriteAt(1, 1, title);
	OS::Console::WriteAt(1, 2, "spawned with OS::Process::Spawn; polled with WaitForExit(0)");

	char elapsed[16];

	for (std::size_t index = 0; index < rows.size(); ++index)
	{
		const auto& data = rows[index];
		const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(
			std::chrono::steady_clock::now() - data.startedAt).count();

		table.SetCell(static_cast<uint16_t>(index), 0, data.label.c_str(), EConsoleColor::BrightWhite);

		if (data.finished)
		{
			table.SetCell(static_cast<uint16_t>(index), 1, data.killed ? "KILLED" : "DONE",
				data.killed ? EConsoleColor::BrightRed : EConsoleColor::BrightCyan);
			table.SetCell(static_cast<uint16_t>(index), 2, std::to_string(data.exitCode).c_str(), EConsoleColor::BrightWhite);
		}
		else
		{
			table.SetCell(static_cast<uint16_t>(index), 1, "RUNNING", EConsoleColor::BrightGreen);
			table.SetCell(static_cast<uint16_t>(index), 2, "-", EConsoleColor::BrightWhite);
		}

		std::snprintf(elapsed, sizeof(elapsed), "%.1f s ", milliseconds / 1000.0);
		table.SetCell(static_cast<uint16_t>(index), 3, elapsed, EConsoleColor::BrightWhite);
	}

	OS::Console::SetTextColor(EConsoleColor::BrightYellow);
	table.Render(1, 4);
}

void ShowProcessMonitor(bool& quit)
{
	OS::Console::ClearScreen();

	std::vector<MonitorRow> rows;
	OS::Console::Table table({{"label", 13}, {"state", 15}, {"exit code", 14}, {"elapsed ", 13,
		OS::Console::Table::EAlign::Right}});
	const char* const sleepPath = "/bin/sleep";

	for (const int seconds : {1, 2, 3})
	{
		OS::ProcessSpawnDesc desc;
		desc.path = sleepPath;
		desc.arguments.push_back(std::to_string(seconds).c_str());

		MonitorRow row;
		row.label = "sleep " + std::to_string(seconds) + "s";

		if (row.process.Spawn(desc))
		{
			row.startedAt = std::chrono::steady_clock::now();
			rows.push_back(std::move(row));
			table.AddRow({row.label.c_str(), "RUNNING", "-", "-"});
		}
	}

	OS::ProcessSpawnDesc longDesc;
	longDesc.path = sleepPath;
	longDesc.arguments.push_back("60");

	MonitorRow victim;
	victim.label = "sleep 60s";
	victim.killed = true;

	if (victim.process.Spawn(longDesc))
	{
		victim.startedAt = std::chrono::steady_clock::now();
		rows.push_back(std::move(victim));
		table.AddRow({victim.label.c_str(), "RUNNING", "-", "-"});
	}

	bool killArmed = true;

	while (!quit)
	{
		std::size_t finishedCount = 0;

		for (auto& row : rows)
		{
			if (row.finished)
			{
				++finishedCount;

				continue;
			}

			const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
				std::chrono::steady_clock::now() - row.startedAt).count();

			if (row.killed && killArmed && elapsed > 1500)
			{
				row.process.Kill();
				killArmed = false;
			}

			int exitCode = 0;
			if (row.process.WaitForExit(0, exitCode) == OS::EProcessWaitResult::Exited)
			{
				row.finished = true;
				row.exitCode = exitCode;
				++finishedCount;
			}
		}

		RenderMonitor(table, rows, finishedCount);

		char character = '\0';
		const auto key = OS::Console::ReadKey(character, 100);

		bool skip = false;
		HandleKey(key, character, quit, skip);

		if (skip || finishedCount == rows.size())
		{
			break;
		}
	}

	for (auto& row : rows)
	{
		if (!row.finished)
		{
			row.process.Kill();

			int exitCode = 0;
			(void) row.process.WaitForExit(1000, exitCode);
		}
	}

	if (!quit)
	{
		WaitFrames(26, quit);
	}

	OS::Console::ResetColors();
}
} // namespace

void Run()
{
	OS::Console::EnterRawMode();
	OS::Console::EnterDrawMode();
	OS::Console::HideCursor();
	OS::Console::SetTitle("HardBop - Console Demo");

	bool quit = false;
	ShowBanner(quit);

	if (!quit)
	{
		ShowPalette(quit);
	}

	if (!quit)
	{
		ShowCapabilities(quit);
	}

	if (!quit)
	{
		ShowProcessMonitor(quit);
	}

	OS::Console::ResetColors();
	OS::Console::ShowCursor();
	OS::Console::ExitDrawMode();
	OS::Console::ExitRawMode();
}
} // namespace ConsoleDemo
} // namespace hbe
