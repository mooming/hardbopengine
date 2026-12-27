// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <cstddef>

namespace hbe
{
class TestEnv;

int RunTestletsAsProcesses(const char* selfPath, TestEnv& testEnv);
} // namespace hbe
