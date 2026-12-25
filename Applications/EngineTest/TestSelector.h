// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <cstddef>
#include <optional>
#include <vector>


namespace hbe
{
namespace TestSelector
{
[[nodiscard]] bool IsInteractive() noexcept;

[[nodiscard]] std::optional<std::vector<std::size_t>> PickCollections() noexcept;
} // namespace TestSelector
} // namespace hbe
