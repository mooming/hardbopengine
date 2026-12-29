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
termios originalTermios{};
bool rawModeEntered = false;
EConsoleColour textColour = EConsoleColour::Default;
EConsoleColour backgroundColour = EConsoleColour::Default;

[[nodiscard]] int ReadByte()
{
	unsigned char c = 0;
	const auto bytesRead = read(STDIN_FILENO, &c, 1);

	return bytesRead == 1 ? c : -1;
}

constexpr int32_t EscapeSequenceTimeoutMilliSecs = 50;

[[nodiscard]] int ReadByteTimed(const int32_t timeoutMilliSecs)
{
	fd_set fds;
	FD_ZERO(&fds);
	FD_SET(STDIN_FILENO, &fds);

	timeval timeout{};
	timeout.tv_sec = timeoutMilliSecs / 1000;
	timeout.tv_usec = (timeoutMilliSecs % 1000) * 1000;

	if (select(STDIN_FILENO + 1, &fds, nullptr, nullptr, &timeout) <= 0)
	{
		return -1;
	}

	return ReadByte();
}

[[nodiscard]] int ToAnsiCode(const EConsoleColour colour, const bool isBackground)
{
	const int base = isBackground ? 40 : 30;

	if (colour == EConsoleColour::Default)
	{
		return base + 9;
	}

	const auto index = static_cast<int>(colour);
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

void SetTextColour(const EConsoleColour colour) noexcept
{
	textColour = colour;
	std::printf("\033[%dm", ToAnsiCode(colour, false));
	std::fflush(stdout);
}

void SetBackgroundColour(const EConsoleColour colour) noexcept
{
	backgroundColour = colour;
	std::printf("\033[%dm", ToAnsiCode(colour, true));
	std::fflush(stdout);
}

void ResetColours() noexcept
{
	textColour = EConsoleColour::Default;
	backgroundColour = EConsoleColour::Default;
	std::fputs("\033[0m", stdout);
	std::fflush(stdout);
}

EConsoleColour GetTextColour() noexcept
{
	return textColour;
}

EConsoleColour GetBackgroundColour() noexcept
{
	return backgroundColour;
}

bool GetTextMode(uint16_t& columns, uint16_t& rows) noexcept
{
	winsize size{};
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

		timeval timeout{};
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
		const int bracket = ReadByteTimed(EscapeSequenceTimeoutMilliSecs);

		if (bracket != '[')
		{
			return EConsoleKey::Escape;
		}

		const int code = ReadByteTimed(EscapeSequenceTimeoutMilliSecs);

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
			int modifier = 0;
			int digit = ReadByteTimed(EscapeSequenceTimeoutMilliSecs);

			while (digit >= '0' && digit <= '9')
			{
				value = value * 10 + (digit - '0');
				digit = ReadByteTimed(EscapeSequenceTimeoutMilliSecs);
			}

			if (digit == ';')
			{
				digit = ReadByteTimed(EscapeSequenceTimeoutMilliSecs);

				while (digit >= '0' && digit <= '9')
				{
					modifier = modifier * 10 + (digit - '0');
					digit = ReadByteTimed(EscapeSequenceTimeoutMilliSecs);
				}
			}

			if (digit == 'A')
			{
				return modifier == 2 ? EConsoleKey::LineUp : EConsoleKey::Up;
			}

			if (digit == 'B')
			{
				return modifier == 2 ? EConsoleKey::LineDown : EConsoleKey::Down;
			}

			if (digit != '~')
			{
				return EConsoleKey::Unknown;
			}

			if (value == 1)
			{
				return EConsoleKey::Home;
			}

			if (value == 3)
			{
				return EConsoleKey::Delete;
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

	if (c == 127 || c == 8)
	{
		return EConsoleKey::Backspace;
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
