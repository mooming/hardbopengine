// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "Config/BuildConfig.h"
#include "OSConsole.h"
#include "OSConsoleBuffer.h"

#if PLATFORM_WINDOWS
#include <windows.h>
#include <chrono>
#include <conio.h>
#include <cstdio>
#include <io.h>

namespace OS
{
namespace
{
DWORD originalInputMode = 0;
bool rawModeEntered = false;
EConsoleColour textColour = EConsoleColour::Default;
EConsoleColour backgroundColour = EConsoleColour::Default;

[[nodiscard]] HANDLE GetOutputHandle()
{
	return GetStdHandle(STD_OUTPUT_HANDLE);
}

[[nodiscard]] WORD ToAttribute(const EConsoleColour colour, const bool isBackground)
{
	WORD value = 0;

	if (colour != EConsoleColour::Default)
	{
		const auto index = static_cast<WORD>(colour);

		WORD bits = 0;
		switch (index % 8)
		{
			case 1: bits = FOREGROUND_RED; break;
			case 2: bits = FOREGROUND_GREEN; break;
			case 3: bits = FOREGROUND_RED | FOREGROUND_GREEN; break;
			case 4: bits = FOREGROUND_BLUE; break;
			case 5: bits = FOREGROUND_RED | FOREGROUND_BLUE; break;
			case 6: bits = FOREGROUND_GREEN | FOREGROUND_BLUE; break;
			case 7: bits = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE; break;
			default: break;
		}

		if (index >= 8)
		{
			bits |= FOREGROUND_INTENSITY;
		}

		value = bits;
	}
	else
	{
		value = isBackground ? 0 : FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;
	}

	return isBackground ? static_cast<WORD>(value << 4) : value;
}

void ApplyColours()
{
	SetConsoleTextAttribute(GetOutputHandle(), ToAttribute(textColour, false) | ToAttribute(backgroundColour, true));
}
} // namespace

namespace Console
{
bool IsInteractive() noexcept
{
	return _isatty(_fileno(stdin)) != 0;
}

void EnterRawMode() noexcept
{
	const HANDLE inputHandle = GetStdHandle(STD_INPUT_HANDLE);
	GetConsoleMode(inputHandle, &originalInputMode);
	SetConsoleMode(inputHandle, ENABLE_PROCESSED_INPUT);

	const HANDLE outputHandle = GetOutputHandle();
	DWORD outputMode = 0;
	if (GetConsoleMode(outputHandle, &outputMode))
	{
		SetConsoleMode(outputHandle, outputMode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
	}

	SetConsoleOutputCP(CP_UTF8);
	SetConsoleCP(CP_UTF8);

	rawModeEntered = true;
}

void ExitRawMode() noexcept
{
	if (rawModeEntered)
	{
		SetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), originalInputMode);
		rawModeEntered = false;
	}
}

void HideCursor() noexcept
{
	CONSOLE_CURSOR_INFO info {};
	GetConsoleCursorInfo(GetOutputHandle(), &info);
	info.bVisible = FALSE;
	SetConsoleCursorInfo(GetOutputHandle(), &info);
}

void ShowCursor() noexcept
{
	CONSOLE_CURSOR_INFO info {};
	GetConsoleCursorInfo(GetOutputHandle(), &info);
	info.bVisible = TRUE;
	SetConsoleCursorInfo(GetOutputHandle(), &info);
}

void ClearScreen() noexcept
{
	const HANDLE handle = GetOutputHandle();
	CONSOLE_SCREEN_BUFFER_INFO info {};
	if (!GetConsoleScreenBufferInfo(handle, &info))
	{
		return;
	}

	const DWORD cellCount = static_cast<DWORD>(info.dwSize.X) * static_cast<DWORD>(info.dwSize.Y);
	DWORD written = 0;
	const COORD origin {0, 0};

	FillConsoleOutputCharacter(handle, ' ', cellCount, origin, &written);
	FillConsoleOutputAttribute(handle, info.wAttributes, cellCount, origin, &written);
	SetConsoleCursorPosition(handle, origin);
	Buffer::RecordClearScreen();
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
	const COORD position {static_cast<SHORT>(column - 1), static_cast<SHORT>(row - 1)};
	SetConsoleCursorPosition(GetOutputHandle(), position);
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
	const auto length = MultiByteToWideChar(CP_UTF8, 0, title, -1, nullptr, 0);
	if (length <= 0)
	{
		return;
	}

	wchar_t wideTitle[256];
	MultiByteToWideChar(CP_UTF8, 0, title, -1, wideTitle, static_cast<int>(sizeof(wideTitle) / sizeof(wchar_t)));
	SetConsoleTitleW(wideTitle);
}

void SetTextColour(const EConsoleColour colour) noexcept
{
	textColour = colour;
	ApplyColours();
}

void SetBackgroundColour(const EConsoleColour colour) noexcept
{
	backgroundColour = colour;
	ApplyColours();
}

void ResetColours() noexcept
{
	textColour = EConsoleColour::Default;
	backgroundColour = EConsoleColour::Default;
	ApplyColours();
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
	CONSOLE_SCREEN_BUFFER_INFO info {};
	if (!GetConsoleScreenBufferInfo(GetOutputHandle(), &info))
	{
		return false;
	}

	columns = static_cast<uint16_t>(info.srWindow.Right - info.srWindow.Left + 1);
	rows = static_cast<uint16_t>(info.srWindow.Bottom - info.srWindow.Top + 1);

	return true;
}

bool SetTextMode(const uint16_t columns, const uint16_t rows) noexcept
{
	const HANDLE handle = GetOutputHandle();
	CONSOLE_SCREEN_BUFFER_INFO info {};
	if (!GetConsoleScreenBufferInfo(handle, &info))
	{
		return false;
	}

	const COORD size {static_cast<SHORT>(columns), static_cast<SHORT>(rows)};
	if (!SetConsoleScreenBufferSize(handle, size))
	{
		return false;
	}

	SMALL_RECT window {0, 0, static_cast<SHORT>(columns - 1), static_cast<SHORT>(rows - 1)};

	return SetConsoleWindowInfo(handle, TRUE, &window);
}

EConsoleKey ReadKey(char& character, const int32_t timeoutMilliSecs) noexcept
{
	character = '\0';

	if (timeoutMilliSecs >= 0)
	{
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMilliSecs);

		while (_kbhit() == 0)
		{
			if (std::chrono::steady_clock::now() >= deadline)
			{
				return EConsoleKey::None;
			}

			Sleep(20);
		}
	}

	const int c = _getch();

	if (c == 0 || c == 0xE0)
	{
		const int special = _getch();

		const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;

		if (special == 72)
		{
			return shift ? EConsoleKey::LineUp : EConsoleKey::Up;
		}

		if (special == 80)
		{
			return shift ? EConsoleKey::LineDown : EConsoleKey::Down;
		}

		if (special == 71)
		{
			return EConsoleKey::Home;
		}

		if (special == 79)
		{
			return EConsoleKey::End;
		}

		if (special == 73)
		{
			return EConsoleKey::PageUp;
		}

		if (special == 83)
		{
			return EConsoleKey::Delete;
		}

		if (special == 81)
		{
			return EConsoleKey::PageDown;
		}

		return EConsoleKey::Unknown;
	}

	if (c == 8 || c == 127)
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

	if (c == 27)
	{
		return EConsoleKey::Escape;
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

#endif // PLATFORM_WINDOWS
