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
using OS::EConsoleColour;

constexpr auto SceneDuration = std::chrono::milliseconds(2600);

const char* ColourName(const EConsoleColour colour)
{
	switch (colour)
	{
		case EConsoleColour::Black: return "Black";
		case EConsoleColour::Red: return "Red";
		case EConsoleColour::Green: return "Green";
		case EConsoleColour::Yellow: return "Yellow";
		case EConsoleColour::Blue: return "Blue";
		case EConsoleColour::Magenta: return "Magenta";
		case EConsoleColour::Cyan: return "Cyan";
		case EConsoleColour::White: return "White";
		case EConsoleColour::BrightBlack: return "BrightBlack";
		case EConsoleColour::BrightRed: return "BrightRed";
		case EConsoleColour::BrightGreen: return "BrightGreen";
		case EConsoleColour::BrightYellow: return "BrightYellow";
		case EConsoleColour::BrightBlue: return "BrightBlue";
		case EConsoleColour::BrightMagenta: return "BrightMagenta";
		case EConsoleColour::BrightCyan: return "BrightCyan";
		case EConsoleColour::BrightWhite: return "BrightWhite";
		default: return "Default";
	}
}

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

	constexpr EConsoleColour Wave[] = {EConsoleColour::BrightRed, EConsoleColour::BrightYellow,
		EConsoleColour::BrightGreen, EConsoleColour::BrightCyan, EConsoleColour::BrightBlue,
		EConsoleColour::BrightMagenta, EConsoleColour::BrightWhite};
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

			OS::Console::SetTextColour(Wave[(index + frame) % WaveSize]);

			for (std::size_t row = 0; row < 5; ++row)
			{
				window.WriteAt(static_cast<uint16_t>(column), static_cast<uint16_t>(1 + row), letter.rows[row]);
			}

			column += letter.width + 1;
		}

		OS::Console::SetTextColour(EConsoleColour::BrightWhite);
		window.WriteAt(2, 7, "the engine's console demo");

		OS::Console::WriteAt(8, 12, "  any key: next scene      q: quit  ");
		OS::Console::WriteAt(8, 14, "  \u266a \u266b  hard bop  \u266b \u266a  ");

		WaitFrames(3, quit);
	}

	OS::Console::ResetColours();
}

void ShowPalette(bool& quit)
{
	OS::Console::ClearScreen();
	OS::Console::SetTextColour(EConsoleColour::BrightWhite);
	OS::Console::WriteAt(8, 3, "Text and background colours - sixteen of each, plus default");

	for (uint8_t index = 0; index < 16; ++index)
	{
		const auto colour = static_cast<EConsoleColour>(index);
		const auto column = static_cast<uint16_t>(8 + (index / 8) * 20);
		const auto row = static_cast<uint16_t>(6 + (index % 8) * 2);

		OS::Console::SetBackgroundColour(colour);
		OS::Console::WriteAt(column, row, "        ");

		OS::Console::SetTextColour(colour == EConsoleColour::Black ? EConsoleColour::BrightWhite : EConsoleColour::Black);
		OS::Console::WriteAt(static_cast<uint16_t>(column + 1), row, ColourName(colour));

		OS::Console::ResetColours();
	}

	OS::Console::SetTextColour(EConsoleColour::BrightWhite);
	OS::Console::WriteAt(8, 22, "any key: next scene      q: quit");

	WaitFrames(26, quit);
	OS::Console::ResetColours();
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
	table.AddRow({"Colours", "sixteen foregrounds and backgrounds"});
	table.AddRow({"Text mode", "terminal size in cells"});
	table.AddRow({"Raw keys", "arrows, space, enter, escape"});
	table.AddRow({"Process spawn", "the monitor scene, next"});

	if (haveSize && columns > 0)
	{
		table.SetCell(3, 1,
			(std::to_string(columns) + " x " + std::to_string(rows) + " cells right now").c_str(),
			EConsoleColour::BrightGreen);
	}

	OS::Console::SetTextColour(EConsoleColour::BrightYellow);
	table.Render(8, 3);

	OS::Console::SetTextColour(EConsoleColour::BrightWhite);
	OS::Console::WriteAt(8, 14, "any key: next scene      q: quit");

	WaitFrames(26, quit);
	OS::Console::ResetColours();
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
	OS::Console::SetTextColour(EConsoleColour::BrightWhite);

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

		table.SetCell(static_cast<uint16_t>(index), 0, data.label.c_str(), EConsoleColour::BrightWhite);

		if (data.finished)
		{
			table.SetCell(static_cast<uint16_t>(index), 1, data.killed ? "KILLED" : "DONE",
				data.killed ? EConsoleColour::BrightRed : EConsoleColour::BrightCyan);
			table.SetCell(static_cast<uint16_t>(index), 2, std::to_string(data.exitCode).c_str(), EConsoleColour::BrightWhite);
		}
		else
		{
			table.SetCell(static_cast<uint16_t>(index), 1, "RUNNING", EConsoleColour::BrightGreen);
			table.SetCell(static_cast<uint16_t>(index), 2, "-", EConsoleColour::BrightWhite);
		}

		std::snprintf(elapsed, sizeof(elapsed), "%.1f s ", milliseconds / 1000.0);
		table.SetCell(static_cast<uint16_t>(index), 3, elapsed, EConsoleColour::BrightWhite);
	}

	OS::Console::SetTextColour(EConsoleColour::BrightYellow);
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

	OS::Console::ResetColours();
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

	OS::Console::ResetColours();
	OS::Console::ShowCursor();
	OS::Console::ExitDrawMode();
	OS::Console::ExitRawMode();
}
} // namespace ConsoleDemo
} // namespace hbe
