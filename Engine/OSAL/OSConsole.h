// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <cstdint>
#include <string>

#include "OSConsoleColour.h"
#include "OSConsoleKey.h"


namespace OS
{
namespace Console
{
/// API reference: docs/OSAL/OSConsole/index.html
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

void SetTextColour(EConsoleColour colour) noexcept;
void SetBackgroundColour(EConsoleColour colour) noexcept;
void ResetColours() noexcept;

[[nodiscard]] EConsoleColour GetTextColour() noexcept;
[[nodiscard]] EConsoleColour GetBackgroundColour() noexcept;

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
