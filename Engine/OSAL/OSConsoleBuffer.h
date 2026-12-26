// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <cstdint>


namespace OS::Console::Buffer
{
/// API reference: docs/OSAL/OSConsoleBuffer/index.html
void RecordWriteAt(uint16_t column, uint16_t row, const char* text) noexcept;
void RecordClearScreen() noexcept;
}
