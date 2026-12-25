// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "OSInputOutput.h"
#include "OSProcess.h"

#include <string>
#include <string_view>

namespace OS
{
Process::Process(Process&& rhs) noexcept
	: data(rhs.data)
	, path(rhs.path)
	, owns(rhs.owns)
{
	rhs.data = nullptr;
	rhs.owns = false;
	rhs.path = hbe::StaticString();
}

Process& Process::operator=(Process&& rhs) noexcept
{
	if (this != &rhs)
	{
		Release();

		data = rhs.data;
		path = rhs.path;
		owns = rhs.owns;

		rhs.data = nullptr;
		rhs.owns = false;
		rhs.path = hbe::StaticString();
	}

	return *this;
}

Process::~Process()
{
	Release();
}
} // namespace OS

#ifdef TEST_ENABLED

void hbe::OSProcessTest::Prepare()
{
	AddTest("Null process", [this](auto& ls)
	{
		OS::Process process;

		if (process.IsValid())
		{
			ls << "An empty process object should be invalid." << lferr;
		}

		ls << "Test succeeds" << lf;
	});

	AddTest("Spawn a process without a path", [this](auto& ls)
	{
		OS::Process process;
		OS::ProcessSpawnDesc spawnDesc;
		const bool spawned = process.Spawn(spawnDesc);

		if (spawned)
		{
			ls << "A spawn from an empty descriptor should fail." << lferr;
		}

		if (process.IsValid())
		{
			ls << "A failed spawn must leave the process object invalid." << lferr;
		}

		ls << "Test succeeds" << lf;
	});

	AddTest("Capture child stdout through a pipe", [this](auto& ls)
	{
		OS::FileHandle readEnd;
		OS::FileHandle writeEnd;

		if (!OS::CreatePipe(readEnd, writeEnd))
		{
			ls << "CreatePipe should succeed" << lferr;

			return;
		}

#if PLATFORM_WINDOWS
		OS::ProcessSpawnDesc desc{.path = "cmd", .strOut = std::move(writeEnd)};
		desc.arguments.push_back("/c");
		desc.arguments.push_back("echo hello pipe");
#else
		OS::ProcessSpawnDesc desc{.path = "/bin/echo", .strOut = std::move(writeEnd)};
		desc.arguments.push_back("hello");
		desc.arguments.push_back("pipe");
#endif

		OS::Process child;
		if (!child.Spawn(desc))
		{
			ls << "The child should spawn with its stdout wired to the pipe" << lferr;
			OS::Close(std::move(readEnd));
			OS::Close(std::move(desc.strOut));

			return;
		}

		OS::Close(std::move(desc.strOut));

		std::string captured;
		char buffer[256];

		while (true)
		{
			const std::size_t bytesRead = OS::Read(readEnd, buffer, sizeof(buffer));

			if (bytesRead == 0)
			{
				break;
			}

			captured.append(buffer, bytesRead);
		}

		int exitCode = -1;
		const auto result = child.WaitForExit(5000, exitCode);

		if (result != OS::EProcessWaitResult::Exited || exitCode != 0)
		{
			ls << "The child should exit with 0, got " << exitCode << " and "
			   << (result == OS::EProcessWaitResult::Exited ? "Exited" : "not Exited") << lferr;
			OS::Close(std::move(readEnd));

			return;
		}

		if (captured.find("hello pipe") == std::string::npos)
		{
			ls << "The pipe should carry the child's stdout, got: " << captured << lferr;
			OS::Close(std::move(readEnd));

			return;
		}

		OS::Close(std::move(readEnd));
		ls << "The child's stdout was captured through the pipe" << lf;
	});

	AddTest("Self spawn and check exit code", [this](auto& ls)
	{
		const OS::Process self = OS::Process::GetCurrentProcess();
		const char* selfPath = self.GetPath();

		if (!self.IsValid() || selfPath == nullptr || selfPath[0] == '\0')
		{
			ls << "The current process path is unavailable" << lferr;

			return;
		}

		OS::ProcessSpawnDesc spawnDesc;
		spawnDesc.path = selfPath;
		spawnDesc.arguments.push_back("--process-probe=42");

		OS::Process child;
		if (!child.Spawn(spawnDesc))
		{
			ls << "Spawning this executable failed" << lferr;

			return;
		}

		if (std::string_view(child.GetPath()) != selfPath)
		{
			ls << "The spawned process path '" << child.GetPath() << "' differs from '" << selfPath << "'" << lferr;
		}

		int exitCode = 0;
		const auto result = child.WaitForExit(15000, exitCode);

		if (result != OS::EProcessWaitResult::Exited || exitCode != 42)
		{
			ls << "The probe child should exit with 42, got " << exitCode << " and "
			   << (result == OS::EProcessWaitResult::Exited ? "Exited" : "not Exited") << lferr;

			return;
		}

		ls << "Self spawn exited with 42" << lf;
	});
}
#endif // TEST_ENABLED
