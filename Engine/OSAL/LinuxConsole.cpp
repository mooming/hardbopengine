// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "Config/BuildConfig.h"
#include "OSConsole.h"
#include "OSConsoleBuffer.h"

#if PLATFORM_LINUX
#include <cstdio>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>

namespace OS
{
namespace
{
termios originalTermios {};
bool rawModeEntered = false;
EConsoleColor textColor = EConsoleColor::Default;
EConsoleColor backgroundColor = EConsoleColor::Default;

[[nodiscard]] int ReadByte()
{
	unsigned char c = 0;
	const auto bytesRead = read(STDIN_FILENO, &c, 1);

	return bytesRead == 1 ? c : -1;
}

[[nodiscard]] int ToAnsiCode(const EConsoleColor color, const bool isBackground)
{
	const int base = isBackground ? 40 : 30;

	if (color == EConsoleColor::Default)
	{
		return base + 9;
	}

	const auto index = static_cast<int>(color);
	const bool isBright = index >= 8;

	return base + (index % 8) + (isBright ? 60 : 0);
}
} // namespace

namespace Console
{
bool IsInteractive() noexcept
{
	return isatty(STDIN_FILENO) != 0;
}

void EnterRawMode() noexcept
{
	tcgetattr(STDIN_FILENO, &originalTermios);
	termios raw = originalTermios;
	raw.c_lflag &= ~(ICANON | ECHO);
	tcsetattr(STDIN_FILENO, TCSANOW, &raw);

	rawModeEntered = true;
}

void ExitRawMode() noexcept
{
	if (rawModeEntered)
	{
		tcsetattr(STDIN_FILENO, TCSANOW, &originalTermios);
		rawModeEntered = false;
	}
}

void HideCursor() noexcept
{
	std::fputs("\033[?25l", stdout);
	std::fflush(stdout);
}

void ShowCursor() noexcept
{
	std::fputs("\033[?25h", stdout);
	std::fflush(stdout);
}

void ClearScreen() noexcept
{
	Buffer::RecordClearScreen();
	std::fputs("\033[H\033[J", stdout);
	std::fflush(stdout);
}

void EnterDrawMode() noexcept
{
	Buffer::RecordClearScreen();
	std::fputs("\033[?1049h", stdout);
	std::fflush(stdout);
}

void ExitDrawMode() noexcept
{
	Buffer::RecordClearScreen();
	std::fputs("\033[?1049l", stdout);
	std::fflush(stdout);
}

void SetCursorPosition(const uint16_t column, const uint16_t row) noexcept
{
	std::printf("\033[%hu;%huH", row, column);
	std::fflush(stdout);
}

void WriteAt(const uint16_t column, const uint16_t row, const char* text) noexcept
{
	Buffer::RecordWriteAt(column, row, text);
	SetCursorPosition(column, row);
	std::fputs(text, stdout);
	std::fflush(stdout);
}

void SetTitle(const char* title) noexcept
{
	std::printf("\033]0;%s\007", title);
	std::fflush(stdout);
}

void SetTextColor(const EConsoleColor color) noexcept
{
	textColor = color;
	std::printf("\033[%dm", ToAnsiCode(color, false));
	std::fflush(stdout);
}

void SetBackgroundColor(const EConsoleColor color) noexcept
{
	backgroundColor = color;
	std::printf("\033[%dm", ToAnsiCode(color, true));
	std::fflush(stdout);
}

void ResetColors() noexcept
{
	textColor = EConsoleColor::Default;
	backgroundColor = EConsoleColor::Default;
	std::fputs("\033[0m", stdout);
	std::fflush(stdout);
}

EConsoleColor GetTextColor() noexcept
{
	return textColor;
}

EConsoleColor GetBackgroundColor() noexcept
{
	return backgroundColor;
}

bool GetTextMode(uint16_t& columns, uint16_t& rows) noexcept
{
	winsize size {};
	if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) != 0)
	{
		return false;
	}

	columns = size.ws_col;
	rows = size.ws_row;

	return true;
}

bool SetTextMode(uint16_t, uint16_t) noexcept
{
	return false;
}

EConsoleKey ReadKey(char& character, const int32_t timeoutMilliSecs) noexcept
{
	character = '\0';

	if (timeoutMilliSecs >= 0)
	{
		fd_set fds;
		FD_ZERO(&fds);
		FD_SET(STDIN_FILENO, &fds);

		timeval timeout {};
		timeout.tv_sec = timeoutMilliSecs / 1000;
		timeout.tv_usec = (timeoutMilliSecs % 1000) * 1000;

		if (select(STDIN_FILENO + 1, &fds, nullptr, nullptr, &timeout) <= 0)
		{
			return EConsoleKey::None;
		}
	}

	const int c = ReadByte();

	if (c < 0)
	{
		return EConsoleKey::Unknown;
	}

	if (c == 27)
	{
		const int bracket = ReadByte();

		if (bracket != '[')
		{
			return EConsoleKey::Escape;
		}

		const int code = ReadByte();

		if (code == 'A')
		{
			return EConsoleKey::Up;
		}

		if (code == 'B')
		{
			return EConsoleKey::Down;
		}

		if (code == 'H')
		{
			return EConsoleKey::Home;
		}

		if (code == 'F')
		{
			return EConsoleKey::End;
		}

		if (code >= '0' && code <= '9')
		{
			int value = code - '0';
			int digit = ReadByte();

			while (digit >= '0' && digit <= '9')
			{
				value = value * 10 + (digit - '0');
				digit = ReadByte();
			}

			if (digit != '~')
			{
				return EConsoleKey::Unknown;
			}

			if (value == 1)
			{
				return EConsoleKey::Home;
			}

			if (value == 4)
			{
				return EConsoleKey::End;
			}

			if (value == 5)
			{
				return EConsoleKey::PageUp;
			}

			if (value == 6)
			{
				return EConsoleKey::PageDown;
			}
		}

		return EConsoleKey::Unknown;
	}

	if (c == '\t')
	{
		return EConsoleKey::Tab;
	}

	if (c == ' ')
	{
		return EConsoleKey::Space;
	}

	if (c == '\r' || c == '\n')
	{
		return EConsoleKey::Enter;
	}

	if (c >= 32 && c < 127)
	{
		character = static_cast<char>(c);

		return EConsoleKey::Character;
	}

	return EConsoleKey::Unknown;
}
} // namespace Console
} // namespace OS

#endif // PLATFORM_LINUX
