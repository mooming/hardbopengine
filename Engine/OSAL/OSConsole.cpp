// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "OSConsole.h"

#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "OSConsoleBuffer.h"
#include "OSConsoleWidgets.h"


namespace OS
{
namespace
{
std::vector<std::string> screenRows;

[[nodiscard]] std::size_t CodePointCount(const std::string& row)
{
	std::size_t count = 0;

	for (const char byte : row)
	{
		if ((static_cast<unsigned char>(byte) & 0xC0) != 0x80)
		{
			++count;
		}
	}

	return count;
}

[[nodiscard]] std::size_t ByteOffsetForColumn(const std::string& row, const std::size_t codePointIndex)
{
	std::size_t codePoints = 0;

	for (std::size_t byte = 0; byte < row.size(); ++byte)
	{
		if ((static_cast<unsigned char>(row[byte]) & 0xC0) != 0x80)
		{
			if (codePoints == codePointIndex)
			{
				return byte;
			}

			++codePoints;
		}
	}

	return row.size();
}
} // namespace

namespace Console::Buffer
{
void RecordWriteAt(const uint16_t column, const uint16_t row, const char* text) noexcept
{
	if (column == 0 || row == 0 || text == nullptr || text[0] == '\0')
	{
		return;
	}

	try
	{
		while (screenRows.size() < row)
		{
			screenRows.emplace_back();
		}

		std::string& target = screenRows[row - 1];

		if (CodePointCount(target) < static_cast<std::size_t>(column) - 1)
		{
			target.append(column - 1 - CodePointCount(target), ' ');
		}

		const std::size_t startByte = ByteOffsetForColumn(target, column - 1);
		const std::size_t endByte = ByteOffsetForColumn(target, column - 1 + CodePointCount(text));

		target.replace(startByte, endByte - startByte, text);
	}
	catch (...) // hb-standards:ignore
	{
	}
}

void RecordClearScreen() noexcept
{
	screenRows.clear();
}
} // namespace Console::Buffer

namespace Console
{
bool CaptureScreenText(std::string& text) noexcept
{
	try
	{
		text.clear();

		for (const auto& row : screenRows)
		{
			std::size_t length = row.size();

			while (length > 0 && row[length - 1] == ' ')
			{
				--length;
			}

			text.append(row.data(), length);
			text.push_back('\n');
		}

		return true;
	}
	catch (...) // hb-standards:ignore
	{
		return false;
	}
}

bool SaveScreenText(const char* path) noexcept
{
	if (path == nullptr || path[0] == '\0')
	{
		return false;
	}

	std::string text;

	if (!CaptureScreenText(text))
	{
		return false;
	}

	try
	{
		std::ofstream file(path, std::ios::binary | std::ios::trunc);

		if (!file)
		{
			return false;
		}

		file << text;

		return file.good();
	}
	catch (...) // hb-standards:ignore
	{
		return false;
	}
}
} // namespace Console
} // namespace OS

#ifdef TEST_ENABLED

#include "OSProcess.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <utility>

namespace hbe
{
void OSConsoleTest::Prepare()
{
	AddTest("Spawn the console demo in a new window", [this](auto& ls)
	{
		const OS::Process self = OS::Process::GetCurrentProcess();
		const char* selfPath = self.GetPath();

		if (!self.IsValid() || selfPath == nullptr || selfPath[0] == '\0')
		{
			ls << "The current process path is unavailable" << lferr;

			return;
		}

		OS::Process demoProcess;
		bool spawned = false;

#if PLATFORM_OSX
		const std::string scriptPath = "/tmp/hbe-consoledemo.sh";
		{
			std::ofstream script(scriptPath);
			script << "#!/bin/sh\n\"" << selfPath << "\" --consoledemo --parent-pid=" << self.GetId() << '\n';
		}

		std::filesystem::permissions(scriptPath, static_cast<std::filesystem::perms>(0755));

		OS::ProcessSpawnDesc spawnDesc;
		spawnDesc.path = "/usr/bin/open";
		spawnDesc.arguments.push_back("-a");
		spawnDesc.arguments.push_back("Terminal");
		spawnDesc.arguments.push_back(scriptPath.c_str());

		spawned = demoProcess.Spawn(spawnDesc);
#elif PLATFORM_LINUX
		for (const char* terminal : {"/usr/bin/x-terminal-emulator", "/usr/bin/xterm"})
		{
			OS::ProcessSpawnDesc spawnDesc;
			spawnDesc.path = terminal;
			spawnDesc.arguments.push_back("-e");
			spawnDesc.arguments.push_back(selfPath);
			spawnDesc.arguments.push_back("--consoledemo");

			if (demoProcess.Spawn(spawnDesc))
			{
				spawned = true;

				break;
			}
		}
#else
		ls << "Process spawn is not implemented on this platform yet, so the windowed demo cannot start" << lfwarn;

		return;
#endif

		if (!spawned)
		{
			ls << "No window could be spawned here, so the demo could not start" << lfwarn;

			return;
		}

		int exitCode = 0;
		const auto result = demoProcess.WaitForExit(30000, exitCode);

		if (result != OS::EProcessWaitResult::Exited || exitCode != 0)
		{
			ls << "The demo window should exit with 0, got " << exitCode << " and "
			   << (result == OS::EProcessWaitResult::Exited ? "Exited" : "not Exited") << lferr;

			return;
		}

		ls << "The console demo window ran and closed" << lf;
	});

	AddTest("Capture and save the screen text buffer", [this](auto& ls)
	{
		OS::Console::ClearScreen();
		OS::Console::WriteAt(1, 1, "Hardbop!");
		OS::Console::WriteAt(4, 2, "second row");

		std::string captured;
		if (!OS::Console::CaptureScreenText(captured))
		{
			ls << "CaptureScreenText should succeed" << lferr;
			OS::Console::ClearScreen();

			return;
		}

		if (captured.find("Hardbop!") == std::string::npos || captured.find("second row") == std::string::npos)
		{
			ls << "The captured buffer should hold the drawn text, got: " << captured << lferr;
			OS::Console::ClearScreen();

			return;
		}

		const auto filePath = std::filesystem::temp_directory_path() / "hbe-console-capture.txt";
		if (!OS::Console::SaveScreenText(filePath.string().c_str()))
		{
			ls << "SaveScreenText should write the buffer to a file" << lferr;
			OS::Console::ClearScreen();

			return;
		}

		std::ifstream file(filePath, std::ios::binary);
		std::string saved((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());

		if (saved.find("Hardbop!") == std::string::npos || saved.find("second row") == std::string::npos)
		{
			ls << "The saved file should hold the drawn text, got: " << saved << lferr;
			OS::Console::ClearScreen();

			return;
		}

		OS::Console::ClearScreen();
		ls << "The screen text buffer was captured and saved" << lf;
	});

	AddTest("Render a table and a window into the capture buffer", [this](auto& ls)
	{
		OS::Console::ClearScreen();

		OS::Console::Table table({{"A", 6}, {"B", 6}});
		table.AddRow({"one", "two"});

		OS::Console::SetTextColour(OS::EConsoleColour::BrightYellow);
		table.Render(1, 1);

		OS::Console::TextWindow window(20, 1, 12, 5, OS::Console::TextWindow::EBorder::Double);
		window.SetTitle("T");
		window.Draw();
		window.WriteAt(2, 2, "hi");
		window.WriteAt(2, 3, "0123456789ABCDEF");

		std::string captured;
		if (!OS::Console::CaptureScreenText(captured))
		{
			ls << "CaptureScreenText should succeed" << lferr;

			return;
		}

		std::vector<std::string> lines;
		std::string::size_type position = 0;

		while (position <= captured.size())
		{
			const auto newline = captured.find('\n', position);
			lines.push_back(
					captured.substr(position, newline == std::string::npos ? std::string::npos : newline - position));

			if (newline == std::string::npos)
			{
				break;
			}

			position = newline + 1;
		}

		if (lines.size() < 5)
		{
			ls << "The table should occupy five rows, got " << lines.size() << lferr;

			return;
		}

		const auto codePoints = [](const std::string& line)
		{
			std::vector<uint32_t> points;

			for (std::size_t index = 0; index < line.size();)
			{
				const auto lead = static_cast<unsigned char>(line[index]);
				std::size_t width = 1;
				uint32_t point = lead;

				if ((lead & 0xE0) == 0xC0)
				{
					width = 2;
					point = lead & 0x1F;
				}
				else if ((lead & 0xF0) == 0xE0)
				{
					width = 3;
					point = lead & 0x0F;
				}
				else if ((lead & 0xF8) == 0xF0)
				{
					width = 4;
					point = lead & 0x07;
				}

				for (std::size_t offset = 1; offset < width && index + offset < line.size(); ++offset)
				{
					point = (point << 6) | (static_cast<unsigned char>(line[index + offset]) & 0x3F);
				}

				points.push_back(point);
				index += width;
			}

			return points;
		};

		const auto verticalsAt = [&codePoints](const std::string& line)
		{
			std::vector<std::size_t> columns;
			const auto points = codePoints(line);

			for (std::size_t index = 0; index < points.size() && index < 15; ++index)
			{
				if (points[index] == 0x2551 || points[index] == 0x2502 || points[index] == 0x256C ||
					points[index] == 0x2560 || points[index] == 0x2563)
				{
					columns.push_back(index);
				}
			}

			return columns;
		};

		const std::vector<std::size_t> expected{0, 7, 14};

		for (std::size_t index = 1; index < 4; ++index)
		{
			if (verticalsAt(lines[index]) != expected)
			{
				ls << "Table row " << index << " should hold verticals at 0, 7 and 14, got: " << lines[index] << lferr;

				return;
			}
		}

		const auto windowTop = codePoints(lines[0]);

		if (windowTop.size() < 31 || windowTop[30] != 0x2557)
		{
			ls << "The window frame should end with a corner at column 31, got: " << lines[0] << lferr;

			return;
		}

		const std::string& clipped = lines[3];

		if (clipped.find("012345678") == std::string::npos || clipped.find("ABCDEF") != std::string::npos)
		{
			ls << "The window should clip text to its interior, got: " << clipped << lferr;

			return;
		}

		const auto clippedRow = codePoints(clipped);

		if (clippedRow.size() < 31 || clippedRow[30] != 0x2551)
		{
			ls << "The window frame should stay intact behind clipped text, got: " << clipped << lferr;

			return;
		}

		OS::Console::ClearScreen();
		ls << "The table and the window render with aligned frames and clipped text" << lf;
	});
}
} // namespace hbe
#endif // TEST_ENABLED
