// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <cstdint>
#include <string>


namespace OS
{
/// API reference: docs/OSAL/EConsoleColor/index.html
enum class EConsoleColor : uint8_t
{
	Black,
	Red,
	Green,
	Yellow,
	Blue,
	Magenta,
	Cyan,
	White,
	BrightBlack,
	BrightRed,
	BrightGreen,
	BrightYellow,
	BrightBlue,
	BrightMagenta,
	BrightCyan,
	BrightWhite,
	Default
};

/// API reference: docs/OSAL/EConsoleKey/index.html
enum class EConsoleKey : uint8_t
{
	Up,
	Down,
	PageUp,
	PageDown,
	Home,
	End,
	Tab,
	Enter,
	Escape,
	Space,
	Character,
	Unknown,
	None
};

namespace Console
{
[[nodiscard]] bool IsInteractive() noexcept;

void EnterRawMode() noexcept;
void ExitRawMode() noexcept;

void HideCursor() noexcept;
void ShowCursor() noexcept;
void ClearScreen() noexcept;

void EnterDrawMode() noexcept;
void ExitDrawMode() noexcept;
void SetCursorPosition(uint16_t column, uint16_t row) noexcept;
void WriteAt(uint16_t column, uint16_t row, const char* text) noexcept;

void SetTitle(const char* title) noexcept;

void SetTextColor(EConsoleColor color) noexcept;
void SetBackgroundColor(EConsoleColor color) noexcept;
void ResetColors() noexcept;

[[nodiscard]] EConsoleColor GetTextColor() noexcept;
[[nodiscard]] EConsoleColor GetBackgroundColor() noexcept;

[[nodiscard]] bool GetTextMode(uint16_t& columns, uint16_t& rows) noexcept;
bool SetTextMode(uint16_t columns, uint16_t rows) noexcept;

[[nodiscard]] bool CaptureScreenText(std::string& text) noexcept;
bool SaveScreenText(const char* path) noexcept;

[[nodiscard]] EConsoleKey ReadKey(char& character, int32_t timeoutMilliSecs) noexcept;
} // namespace Console
} // namespace OS

#ifdef TEST_ENABLED
#include "Test/TestCollection.h"

namespace hbe
{
class OSConsoleTest final : public TestCollection
{
public:
	OSConsoleTest()
		: TestCollection("OSConsoleTest")
	{
	}

protected:
	void Prepare() override;
};
} // namespace hbe
#endif // TEST_ENABLED
