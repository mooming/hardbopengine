// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#ifdef TEST_ENABLED

#include <cstddef>

#include "TestCollection.h"

namespace hbe
{
namespace Test
{
void RegisterSuite();

void ScheduleSuiteOnBaseStream();

void RegisterPerfBenchmarkSuite();

class RunnerFaultTest final : public TestCollection
{
public:
	RunnerFaultTest()
		: TestCollection("RunnerFaultTest")
	{
	}

protected:
	void Prepare() override;
};
} // namespace Test
} // namespace hbe

#endif // TEST_ENABLED
