// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include <cstdint>

#include "OSProcessSpawnDesc.h"
#include "OSProcessWaitResult.h"
#include "String/StaticString.h"


namespace OS
{
/// API reference: docs/OSAL/Process/index.html
class Process final
{
public:
	static constexpr uint32_t MaxPathBytes = 4096;

private:
	union
	{
		void* data;
		int pid;
	};

	hbe::StaticString path;
	bool owns = false;

	void Release() noexcept;

public:
	static Process GetCurrentProcess();

	Process();
	Process(Process&& rhs) noexcept;
	Process(const Process&) = delete;
	Process& operator=(const Process&) = delete;
	Process& operator=(Process&& rhs) noexcept;
	~Process();

	void Kill() const;
	void Detach() noexcept;

	[[nodiscard]] bool IsValid() const;
	[[nodiscard]] bool Spawn(const ProcessSpawnDesc& desc);
	[[nodiscard]] EProcessWaitResult WaitForExit(uint32_t timeoutMilliSecs, int& exitCode) noexcept;
	[[nodiscard]] uint32_t GetId() const noexcept;
	[[nodiscard]] const char* GetPath() const;
};
} // namespace OS

#ifdef TEST_ENABLED
#include "Test/TestCollection.h"

namespace hbe
{
class OSProcessTest final : public TestCollection
{
public:
	OSProcessTest()
		: TestCollection("OSProcessTest")
	{
	}

protected:
	void Prepare() override;
};
} // namespace hbe
#endif // TEST_ENABLED
