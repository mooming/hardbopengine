// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "Config/BuildConfig.h"
#include "Core/CommonMacros.h"
#include "Core/Debug.h"
#include "Log/Logger.h"
#include "OSFileHandle.h"
#include "OSProcess.h"

#if PLATFORM_OSX
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <filesystem>
#include <mach-o/dyld.h>
#include <spawn.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

extern char** environ;

namespace OS
{
Process Process::GetCurrentProcess()
{
	static_assert(sizeof(int) == sizeof(pid_t), "The size of pid_t should be identical to the size of int.");
	Process process;
	process.pid = static_cast<int>(getpid());

	if (!process.IsValid())
		return process;

	do
	{
		uint32_t size = 0;
		(void) _NSGetExecutablePath(nullptr, &size);

		hbe::Assert(size <= MaxPathBytes);
		if (size > MaxPathBytes)
			break;

		char buffer[MaxPathBytes];
		const int rc = _NSGetExecutablePath(buffer, &size);
		if (rc != 0)
			break;

		std::error_code ec;
		const auto canonicalPath = std::filesystem::canonical(buffer, ec);
		if (ec)
			break;

		process.path = canonicalPath;
	} ONCE();

	return process;
}

Process::Process()
	: pid(0)
{
}

void Process::Release() noexcept
{
	if (owns && IsValid())
	{
		Kill();
		(void) ::waitpid(pid, nullptr, 0);
	}

	pid = 0;
	owns = false;
}

void Process::Detach() noexcept
{
	pid = 0;
	owns = false;
}

void Process::Kill() const
{
	ReturnIf(!IsValid());

	if (pid == static_cast<int>(getpid()))
	{
		const auto log = hbe::Logger::Get("OS::Process");
		log.OutError([pid = pid](auto& ls)
		{
			ls << "Refusing to kill the current process (pid:" << pid << ").";
		});

		return;
	}

	int retCode = kill(pid, SIGKILL);

	if (unlikely(retCode != 0))
	{
		const int error = errno;
		const auto log = hbe::Logger::Get("OS::Process");
		log.OutError([retCode, error, pid = pid](auto& ls)
		{
			ls << "Process Kill (pid:" << pid << ") failed. result = " << retCode << ", reason(" << std::strerror(error)
			   << ')';
		});
	}
}

bool Process::IsValid() const
{
	return pid > 0;
}

bool Process::Spawn(const ProcessSpawnDesc& desc)
{
	const auto log = hbe::Logger::Get("OS::Process");

	if (IsValid())
	{
		log.OutError([pid = pid](auto& ls)
		{
			ls << "Process (pid:" << pid << ") already exists.";
		});

		return false;
	}

	pid_t spawnedPid = 0;
	static_assert(sizeof(spawnedPid) == sizeof(pid));

	if (desc.path.IsEmpty())
	{
		log.OutError([](auto& ls)
		{
			ls << "Process spawn refused: the descriptor names no executable path.";
		});

		return false;
	}

	std::error_code ec;
	const auto canonicalPath = std::filesystem::canonical(desc.path.c_str(), ec);
	if (ec)
	{
		log.OutError([&ec, path = desc.path.c_str()](auto& ls)
		{
			ls << "Cannot resolve process path '" << path << "': " << ec.message();
		});

		return false;
	}

	hbe::HInlineVector<char*> argvStorage;
	argvStorage.reserve(desc.arguments.size() + 2);
	argvStorage.push_back(const_cast<char*>(canonicalPath.c_str()));
	for (const auto& argument : desc.arguments)
	{
		argvStorage.push_back(const_cast<char*>(argument.c_str()));
	}

	argvStorage.push_back(nullptr);
	posix_spawn_file_actions_t actions;
	posix_spawn_file_actions_init(&actions);

	const auto wirePipes = [&actions](const FileHandle& handle, int target)
	{
		ReturnIf(!handle.IsValid());

		posix_spawn_file_actions_adddup2(&actions, handle.fd, target);
		if (handle.fd != target)
		{
			posix_spawn_file_actions_addclose(&actions, handle.fd);
		}
	};

	wirePipes(desc.strIn, STDIN_FILENO);
	wirePipes(desc.strOut, STDOUT_FILENO);
	wirePipes(desc.strErr, STDERR_FILENO);

	const int rc = posix_spawn(&spawnedPid, canonicalPath.c_str(),
		&actions, nullptr, argvStorage.data(), environ);
	posix_spawn_file_actions_destroy(&actions);

	if (rc != 0)
	{
		log.OutError([rc, path = canonicalPath.c_str()](auto& ls)
		{
			ls << "Process spawn failed for '" << path << "': " << std::strerror(rc);
		});

		return false;
	}

	pid = static_cast<int>(spawnedPid);
	path = canonicalPath;
	owns = true;

	return true;
}

EProcessWaitResult Process::WaitForExit(uint32_t timeoutMilliSecs, int& exitCode) noexcept
{
	exitCode = 0;

	ReturnValueIf(EProcessWaitResult::Failed, !IsValid());
	ReturnValueIf(EProcessWaitResult::Failed, pid == static_cast<int>(getpid()));

	const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMilliSecs);

	while (true)
	{
		int status = 0;
		const auto waited = waitpid(pid, &status, WNOHANG);

		if (waited == pid)
		{
			if (WIFEXITED(status))
			{
				exitCode = WEXITSTATUS(status);
			}
			else if (WIFSIGNALED(status))
			{
				exitCode = 128 + WTERMSIG(status);
			}

			pid = 0;

			return EProcessWaitResult::Exited;
		}

		if (waited < 0)
		{
			ContinueIf(errno == EINTR);

			return EProcessWaitResult::Failed;
		}

		if (std::chrono::steady_clock::now() >= deadline)
		{
			return EProcessWaitResult::TimedOut;
		}

		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
}

uint32_t Process::GetId() const noexcept
{
	return static_cast<uint32_t>(pid);
}

const char* Process::GetPath() const
{
	return path.c_str();
}
} // namespace OS

#endif // PLATFORM_OSX
