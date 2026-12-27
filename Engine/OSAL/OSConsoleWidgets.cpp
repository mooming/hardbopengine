// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "OSConsoleWidgets.h"

#include <utility>


namespace OS
{
namespace Console
{
namespace
{
struct BorderGlyphs
{
	const char* topLeft;
	const char* topRight;
	const char* bottomLeft;
	const char* bottomRight;
	const char* horizontal;
	const char* vertical;
	const char* downTee;
	const char* upTee;
	const char* rightTee;
	const char* leftTee;
	const char* cross;
};

constexpr BorderGlyphs SingleGlyphs = {"\u250c", "\u2510", "\u2514", "\u2518", "\u2500", "\u2502",
	"\u252c", "\u2534", "\u251c", "\u2524", "\u253c"};

constexpr BorderGlyphs DoubleGlyphs = {"\u2554", "\u2557", "\u255a", "\u255d", "\u2550", "\u2551",
	"\u2566", "\u2569", "\u2560", "\u2563", "\u256c"};

[[nodiscard]] const BorderGlyphs& GlyphsFor(const TextWindow::EBorder border)
{
	return border == TextWindow::EBorder::Double ? DoubleGlyphs : SingleGlyphs;
}

[[nodiscard]] std::size_t CodePointCount(const std::string& text)
{
	std::size_t count = 0;

	for (const char byte : text)
	{
		if ((static_cast<unsigned char>(byte) & 0xC0) != 0x80)
		{
			++count;
		}
	}

	return count;
}

[[nodiscard]] std::string TruncateToCodePoints(const std::string& text, const std::size_t codePoints)
{
	std::size_t count = 0;
	std::size_t bytes = 0;

	while (bytes < text.size())
	{
		if ((static_cast<unsigned char>(text[bytes]) & 0xC0) != 0x80)
		{
			if (count == codePoints)
			{
				break;
			}

			++count;
		}

		++bytes;
	}

	return text.substr(0, bytes);
}

[[nodiscard]] std::string Repeat(const char* glyph, const std::size_t count)
{
	std::string repeated;
	repeated.reserve(count * 3);

	for (std::size_t index = 0; index < count; ++index)
	{
		repeated += glyph;
	}

	return repeated;
}

[[nodiscard]] std::string FitText(const std::string& text, const uint16_t width, const Table::EAlign align)
{
	std::string fitted = TruncateToCodePoints(text, width);
	const auto length = static_cast<uint16_t>(CodePointCount(fitted));

	if (align == Table::EAlign::Right)
	{
		return std::string(width - length, ' ') + fitted;
	}

	return fitted + std::string(width - length, ' ');
}
} // namespace

TextWindow::TextWindow(const uint16_t column, const uint16_t row, const uint16_t width, const uint16_t height,
	const EBorder border)
	: title()
	, column(column)
	, row(row)
	, width(width)
	, height(height)
	, border(border)
{
}

void TextWindow::SetTitle(const char* newTitle)
{
	title = newTitle ? newTitle : "";
}

void TextWindow::Draw() const noexcept
{
	if (border == EBorder::None || width < 2 || height < 2)
	{
		return;
	}

	const auto& glyphs = GlyphsFor(border);
	const auto interior = static_cast<uint16_t>(width - 2);

	std::string titleText = title.empty() ? "" : " " + TruncateToCodePoints(title, interior - 2) + " ";

	std::string top = std::string(glyphs.topLeft) + titleText;
	top += Repeat(glyphs.horizontal, interior - CodePointCount(titleText));
	top += glyphs.topRight;

	Console::WriteAt(column, row, top.c_str());

	for (uint16_t line = 1; line < height - 1; ++line)
	{
		Console::WriteAt(column, static_cast<uint16_t>(row + line), glyphs.vertical);
		Console::WriteAt(static_cast<uint16_t>(column + width - 1),
			static_cast<uint16_t>(row + line), glyphs.vertical);
	}

	std::string bottom = std::string(glyphs.bottomLeft) + Repeat(glyphs.horizontal, interior)
		+ glyphs.bottomRight;

	Console::WriteAt(column, static_cast<uint16_t>(row + height - 1), bottom.c_str());
}

void TextWindow::Clear() const noexcept
{
	if (width < 3 || height < 3)
	{
		return;
	}

	std::string blank(static_cast<std::size_t>(width) - 2, ' ');

	for (uint16_t line = 1; line < height - 1; ++line)
	{
		WriteAt(static_cast<uint16_t>(column + 1), static_cast<uint16_t>(row + line), blank.c_str());
	}
}

void TextWindow::WriteAt(const uint16_t localColumn, const uint16_t localRow, const char* text) const noexcept
{
	if (localColumn == 0 || localRow == 0 || localColumn > width - 2 || localRow > height - 2)
	{
		return;
	}

	const auto room = static_cast<uint16_t>(width - 1 - localColumn);
	const std::string fitted = TruncateToCodePoints(text, room);

	Console::WriteAt(static_cast<uint16_t>(column + localColumn),
		static_cast<uint16_t>(row + localRow), fitted.c_str());
}

uint16_t TextWindow::GetColumn() const noexcept
{
	return column;
}

uint16_t TextWindow::GetRow() const noexcept
{
	return row;
}

uint16_t TextWindow::GetWidth() const noexcept
{
	return width;
}

uint16_t TextWindow::GetHeight() const noexcept
{
	return height;
}

Table::Table(std::initializer_list<Column> initialColumns)
	: columns(initialColumns)
	, rows()
	, border(EBorder::Double)
{
}

void Table::SetBorder(const EBorder newBorder) noexcept
{
	border = newBorder;
}

void Table::AddRow(std::initializer_list<const char*> cells)
{
	std::vector<Cell> row;
	row.reserve(cells.size());

	for (const char* cell : cells)
	{
		row.push_back(Cell{cell ? cell : "", EConsoleColour::Default});
	}

	rows.push_back(std::move(row));
}

void Table::SetCell(const uint16_t row, const uint16_t column, const char* text, const EConsoleColour colour)
{
	if (row >= rows.size() || column >= columns.size())
	{
		return;
	}

	rows[row][column] = Cell{text ? text : "", colour};
}

void Table::Render(const uint16_t column, const uint16_t row) const
{
	const BorderGlyphs& glyphs = border == EBorder::Double ? DoubleGlyphs : SingleGlyphs;

	std::string top;
	std::string separator;
	std::string bottom;

	for (std::size_t index = 0; index < columns.size(); ++index)
	{
		const std::string rule = Repeat(glyphs.horizontal, static_cast<std::size_t>(columns[index].width));

		if (index == 0)
		{
			top = glyphs.topLeft;
			separator = glyphs.rightTee;
			bottom = glyphs.bottomLeft;
		}
		else
		{
			top += glyphs.downTee;
			separator += glyphs.cross;
			bottom += glyphs.upTee;
		}

		top += rule;
		separator += rule;
		bottom += rule;
	}

	top += glyphs.topRight;
	separator += glyphs.leftTee;
	bottom += glyphs.bottomRight;

	WriteAt(column, row, top.c_str());

	std::string header;

	for (std::size_t index = 0; index < columns.size(); ++index)
	{
		header += glyphs.vertical;
		header += " " + FitText(columns[index].header, static_cast<uint16_t>(columns[index].width - 1),
			columns[index].align);
	}

	header += glyphs.vertical;
	WriteAt(column, static_cast<uint16_t>(row + 1), header.c_str());
	WriteAt(column, static_cast<uint16_t>(row + 2), separator.c_str());

	uint16_t offset = 0;
	std::vector<uint16_t> columnOffsets;

	for (const Column& tableColumn : columns)
	{
		columnOffsets.push_back(offset);
		offset = static_cast<uint16_t>(offset + tableColumn.width + 1);
	}

	for (std::size_t rowIndex = 0; rowIndex < rows.size(); ++rowIndex)
	{
		const auto line = static_cast<uint16_t>(row + 3 + rowIndex);

		for (std::size_t cellIndex = 0; cellIndex < columns.size(); ++cellIndex)
		{
			const Cell& cell = rows[rowIndex][cellIndex];
			const EConsoleColour previous = GetTextColour();

			if (cell.colour != EConsoleColour::Default)
			{
				SetTextColour(cell.colour);
			}

			const std::string fitted = " " + FitText(cell.text,
				static_cast<uint16_t>(columns[cellIndex].width - 1), columns[cellIndex].align);

			WriteAt(static_cast<uint16_t>(column + columnOffsets[cellIndex] + 1), line, fitted.c_str());

			if (cell.colour != EConsoleColour::Default)
			{
				SetTextColour(previous);
			}

			WriteAt(static_cast<uint16_t>(column + columnOffsets[cellIndex]), line, glyphs.vertical);
		}

		WriteAt(static_cast<uint16_t>(column + offset), line, glyphs.vertical);
	}

	WriteAt(column, static_cast<uint16_t>(row + 3 + rows.size()), bottom.c_str());
}

uint16_t Table::GetWidth() const noexcept
{
	uint16_t width = 1;

	for (const Column& column : columns)
	{
		width = static_cast<uint16_t>(width + column.width + 1);
	}

	return width;
}

uint16_t Table::GetHeight() const noexcept
{
	return static_cast<uint16_t>(rows.size() + 4);
}

std::size_t Table::GetRowCount() const noexcept
{
	return rows.size();
}
} // namespace Console
} // namespace OS
