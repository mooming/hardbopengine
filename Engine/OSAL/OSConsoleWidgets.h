// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

#include "OSConsole.h"


namespace OS
{
namespace Console
{
/// API reference: docs/OSAL/TextWindow/index.html
class TextWindow final
{
public:
	enum class EBorder : uint8_t
	{
		None,
		Single,
		Double
	};

private:
	std::string title;
	uint16_t column;
	uint16_t row;
	uint16_t width;
	uint16_t height;
	EBorder border;

public:
	TextWindow(uint16_t column, uint16_t row, uint16_t width, uint16_t height, EBorder border = EBorder::Single);

	void SetTitle(const char* title);
	void Draw() const noexcept;
	void Clear() const noexcept;
	void WriteAt(uint16_t column, uint16_t row, const char* text) const noexcept;

	[[nodiscard]] uint16_t GetColumn() const noexcept;
	[[nodiscard]] uint16_t GetRow() const noexcept;
	[[nodiscard]] uint16_t GetWidth() const noexcept;
	[[nodiscard]] uint16_t GetHeight() const noexcept;
};

/// API reference: docs/OSAL/Table/index.html
class Table final
{
public:
	enum class EBorder : uint8_t
	{
		Single,
		Double
	};

	enum class EAlign : uint8_t
	{
		Left,
		Right
	};

	struct Cell
	{
		std::string text;
		EConsoleColour colour = EConsoleColour::Default;
	};

	struct Column
	{
		std::string header;
		uint16_t width;
		EAlign align = EAlign::Left;
	};

private:
	std::vector<Column> columns;
	std::vector<std::vector<Cell>> rows;
	EBorder border = EBorder::Double;

public:
	Table(std::initializer_list<Column> columns);

	void SetBorder(EBorder border) noexcept;
	void AddRow(std::initializer_list<const char*> cells);
	void SetCell(uint16_t row, uint16_t column, const char* text, EConsoleColour colour = EConsoleColour::Default);

	void Render(uint16_t column, uint16_t row) const;

	[[nodiscard]] uint16_t GetWidth() const noexcept;
	[[nodiscard]] uint16_t GetHeight() const noexcept;
	[[nodiscard]] std::size_t GetRowCount() const noexcept;
};
} // namespace Console
} // namespace OS
