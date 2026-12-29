// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "TestSelector.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "OSAL/OSConsole.h"
#include "Test/TestEnv.h"


namespace hbe
{
namespace TestSelector
{
namespace
{
constexpr std::size_t ViewportRows = 15;
constexpr std::size_t NameColumnWidth = 32;
constexpr int PickAutoRunSeconds = 10;
constexpr int32_t PickPollMilliSecs = 100;

enum class EKey
{
	Up,
	Down,
	Toggle,
	ToggleAll,
	Confirm,
	Quit,
	None
};

struct Entry
{
	std::string name;
	std::size_t testletCount;
	std::string description;
};

[[nodiscard]] EKey Translate(const OS::EConsoleKey key, const char character)
{
	switch (key)
	{
		case OS::EConsoleKey::Up:
			return EKey::Up;
		case OS::EConsoleKey::Down:
			return EKey::Down;
		case OS::EConsoleKey::Space:
			return EKey::Toggle;
		case OS::EConsoleKey::Enter:
			return EKey::Confirm;
		case OS::EConsoleKey::Escape:
			return EKey::Quit;
		case OS::EConsoleKey::Character:
			if (character == 'a' || character == 'A')
			{
				return EKey::ToggleAll;
			}

			if (character == 'q' || character == 'Q')
			{
				return EKey::Quit;
			}

			return EKey::None;
		default:
			return EKey::None;
	}
}

std::string Truncate(std::string_view text, std::size_t maxWidth)
{
	if (text.size() <= maxWidth)
	{
		return std::string(text);
	}

	return std::string(text.substr(0, maxWidth - 3)) + "...";
}

void Render(const std::vector<Entry>& entries, const std::vector<bool>& ticked, std::size_t cursor, std::size_t& offset,
			const int autoRunSecondsLeft)
{
	const std::size_t count = entries.size();
	const std::size_t visibleRows = std::min(ViewportRows, count);

	if (cursor < offset)
	{
		offset = cursor;
	}

	if (cursor >= offset + visibleRows)
	{
		offset = cursor - visibleRows + 1;
	}

	const std::size_t selectedCount = static_cast<std::size_t>(std::count(ticked.begin(), ticked.end(), true));

	OS::Console::SetCursorPosition(1, 1);

	std::printf("EngineTest - tick the collections to run (%zu of %zu selected)\033[K\n", selectedCount, count);

	std::printf("up/down move, space toggles, a toggles all, enter runs, q quits\033[K\n");

	if (autoRunSecondsLeft >= 0)
	{
		std::printf("nothing picked in %ds runs the whole suite; any key stops the countdown\033[K\n",
					autoRunSecondsLeft);
	}
	else
	{
		std::printf("\033[K\n");
	}

	for (std::size_t row = 0; row < visibleRows; ++row)
	{
		const std::size_t index = offset + row;
		const Entry& entry = entries[index];
		const char* check = ticked[index] ? "x" : " ";
		const char* marker = index == cursor ? ">" : " ";

		std::printf("%s [%s] %-*s %3zu  %s\033[K\n", marker, check, static_cast<int>(NameColumnWidth),
					entry.name.c_str(), entry.testletCount, Truncate(entry.description, 72).c_str());
	}

	std::fflush(stdout);
}

std::vector<Entry> BuildEntries()
{
	const auto& testEnv = TestEnv::GetEnv();
	const auto collectionCount = testEnv.GetCollectionCount();

	std::vector<Entry> entries;
	entries.reserve(collectionCount);

	for (std::size_t index = 0; index < collectionCount; ++index)
	{
		const auto& collection = testEnv.GetCollection(index);

		entries.push_back(Entry{collection.GetName(), collection.GetTestCount(),
								std::string(testEnv.GetCollectionDescription(index))});
	}

	return entries;
}
} // namespace

bool IsInteractive() noexcept
{
	return OS::Console::IsInteractive();
}

std::optional<std::vector<std::size_t>> PickCollections() noexcept
{
	const std::vector<Entry> entries = BuildEntries();
	const std::size_t count = entries.size();

	if (count == 0)
	{
		return std::vector<std::size_t>{};
	}

	std::vector<bool> ticked(count, false);
	std::size_t cursor = 0;
	std::size_t offset = 0;
	bool confirmed = false;
	bool userActive = false;
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(PickAutoRunSeconds);
	int renderedSeconds = -2;

	OS::Console::EnterRawMode();
	OS::Console::EnterDrawMode();
	OS::Console::HideCursor();

	while (true)
	{
		const auto secondsLeft = userActive ? -1
											: static_cast<int>(std::chrono::duration_cast<std::chrono::seconds>(
																	   deadline - std::chrono::steady_clock::now())
																	   .count());

		if (secondsLeft != renderedSeconds)
		{
			Render(entries, ticked, cursor, offset, secondsLeft);
			renderedSeconds = secondsLeft;
		}

		char character = '\0';
		const auto key = OS::Console::ReadKey(character, PickPollMilliSecs);

		if (key == OS::EConsoleKey::None)
		{
			if (!userActive && std::chrono::steady_clock::now() >= deadline)
			{
				std::fill(ticked.begin(), ticked.end(), true);
				confirmed = true;

				break;
			}

			continue;
		}

		userActive = true;
		renderedSeconds = -2;

		const EKey translated = Translate(key, character);

		if (translated == EKey::Quit)
		{
			OS::Console::ShowCursor();
			OS::Console::ExitDrawMode();
			OS::Console::ExitRawMode();
			std::printf("\nQuit without running.\n");

			return std::nullopt;
		}

		switch (translated)
		{
			case EKey::Up:
				cursor = cursor == 0 ? count - 1 : cursor - 1;
				break;

			case EKey::Down:
				cursor = cursor + 1 == count ? 0 : cursor + 1;
				break;

			case EKey::Toggle:
				ticked[cursor] = !ticked[cursor];
				break;

			case EKey::ToggleAll:
				{
					const bool anyUnticked = std::find(ticked.begin(), ticked.end(), false) != ticked.end();
					std::fill(ticked.begin(), ticked.end(), anyUnticked);
					break;
				}

			case EKey::Confirm:
				confirmed = true;
				break;

			case EKey::Quit:
			case EKey::None:
				break;
		}

		if (confirmed)
		{
			break;
		}
	}

	OS::Console::ShowCursor();
	OS::Console::ExitDrawMode();
	OS::Console::ExitRawMode();

	std::vector<std::size_t> picked;
	for (std::size_t index = 0; index < count; ++index)
	{
		if (ticked[index])
		{
			picked.push_back(index);
		}
	}

	return picked;
}
} // namespace TestSelector
} // namespace hbe
