// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "EngineConfig.h"

#include "OSAL/OSMemory.h"


namespace hbe
{
namespace Config
{
size_t GetMaxSystemMemoryTarget() noexcept
{
	return OS::GetPhysicalMemorySize();
}
} // namespace Config
} // namespace hbe
