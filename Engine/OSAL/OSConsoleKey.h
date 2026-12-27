// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <cstdint>


namespace OS
{
/// API reference: docs/OSAL/EConsoleKey/index.html
enum class EConsoleKey : uint8_t
{
	Up,
	Down,
	PageUp,
	PageDown,
	LineUp,
	LineDown,
	Home,
	End,
	Tab,
	Enter,
	Escape,
	Space,
	Backspace,
	Delete,
	Character,
	Unknown,
	None
};
} // namespace OS
