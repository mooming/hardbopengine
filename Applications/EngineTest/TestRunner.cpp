// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "TestRunner.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include "Config/BuildConfig.h"
#include "Engine/Engine.h"
#include "OSAL/OSFileHandle.h"
#include "OSAL/OSInputOutput.h"
#include "OSAL/OSProcess.h"
#include "Test/TestEnv.h"

#if PLATFORM_WINDOWS
#include <windows.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#endif // PLATFORM_WINDOWS


namespace hbe
{
namespace
{
constexpr std::uint32_t PollSliceMs = 20;
constexpr std::size_t DrainBufferBytes = 4096;

[[nodiscard]] std::uint32_t DefaultTestletTimeoutMs() noexcept
{
	if (const char* overrideMs = std::getenv("HBE_TESTLET_TIMEOUT_MS"); overrideMs != nullptr)
	{
		return static_cast<std::uint32_t>(std::strtoul(overrideMs, nullptr, 10));
	}

	return 16000;
}

struct RunnerChild
{
	OS::Process process;
	OS::FileHandle outRead;
	OS::FileHandle errRead;
	std::size_t testletIndex{0};
	std::chrono::steady_clock::time_point deadline{};
	std::string outPending;
	std::string errPending;
	bool outClosed{false};
	bool errClosed{false};
};

static_assert(std::is_move_constructible_v<RunnerChild>);

std::size_t DrainPipe(const OS::FileHandle& handle, std::string& sink, bool& closed)
{
	if (closed || !handle.IsValid())
	{
		return 0;
	}

#if PLATFORM_WINDOWS
	DWORD available = 0;

	if (!::PeekNamedPipe(static_cast<HANDLE>(handle.data), nullptr, 0, nullptr, &available, nullptr))
	{
		closed = true;

		return 0;
	}

	if (available == 0)
	{
		return 0;
	}

	char buffer[DrainBufferBytes];
	const DWORD wanted = available < sizeof(buffer) ? available : static_cast<DWORD>(sizeof(buffer));
	DWORD bytesRead = 0;

	if (!::ReadFile(static_cast<HANDLE>(handle.data), buffer, wanted, &bytesRead, nullptr) || bytesRead == 0)
	{
		closed = true;

		return 0;
	}

	sink.append(buffer, bytesRead);

	return bytesRead;
#else
	char buffer[DrainBufferBytes];
	const ssize_t bytesRead = ::read(handle.fd, buffer, sizeof(buffer));

	if (bytesRead > 0)
	{
		sink.append(buffer, static_cast<std::size_t>(bytesRead));

		return static_cast<std::size_t>(bytesRead);
	}

	if (bytesRead == 0)
	{
		closed = true;

		return 0;
	}

	if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
	{
		return 0;
	}

	closed = true;

	return 0;
#endif // PLATFORM_WINDOWS
}

void StripEscapes(std::string& text)
{
	std::string cleaned;
	cleaned.reserve(text.size());

	for (std::size_t index = 0; index < text.size(); ++index)
	{
		if (text[index] == '\033')
		{
			while (index < text.size() && text[index] != 'm' && text[index] != 'H' && text[index] != 'J' &&
				   text[index] != 'K' && text[index] != 'r' && text[index] != 'A' && text[index] != 'B' &&
				   text[index] != 'C' && text[index] != 'D' && text[index] != 'f')
			{
				++index;
			}

			continue;
		}

		cleaned.push_back(text[index]);
	}

	text = std::move(cleaned);
}

void EmitTaggedLine(const char* label, std::string& line)
{
	while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
	{
		line.pop_back();
	}

	if (line.empty())
	{
		return;
	}

	StripEscapes(line);

	std::string text = "[";
	text += label;
	text += "] ";
	text += line;

	Engine::Get().ConsoleOutLn(text.c_str());
}

void EmitCompleteLines(const char* label, std::string& pending)
{
	std::size_t start = 0;

	while (true)
	{
		const std::size_t end = pending.find('\n', start);

		if (end == std::string::npos)
		{
			break;
		}

		std::string line = pending.substr(start, end - start);
		start = end + 1;
		EmitTaggedLine(label, line);
	}

	pending.erase(0, start);
}

void DrainChild(RunnerChild& child, const char* label)
{
	DrainPipe(child.outRead, child.outPending, child.outClosed);
	DrainPipe(child.errRead, child.errPending, child.errClosed);
	EmitCompleteLines(label, child.outPending);
	EmitCompleteLines(label, child.errPending);
}

ETestletResult ClassifyExitCode(const int exitCode)
{
	if (exitCode == 0)
	{
		return ETestletResult::Passed;
	}

	return exitCode == 1 ? ETestletResult::Failed : ETestletResult::Crashed;
}

void ReportLine(const char* label, const char* text)
{
	std::string line = "[";
	line += label;
	line += "] ";
	line += text;

	Engine::Get().ConsoleOutLn(line.c_str());
}

void RecordOutcome(TestEnv& testEnv, const std::size_t testletIndex, const ETestletResult observed, const int exitCode)
{
	const char* label = testEnv.GetTestletLabel(testletIndex);
	const EExpectedOutcome expected = testEnv.GetTestletExpectedOutcome(testletIndex);
	const bool asDesigned = (expected == EExpectedOutcome::Success && observed == ETestletResult::Passed) ||
							(expected == EExpectedOutcome::Crash && observed == ETestletResult::Crashed) ||
							(expected == EExpectedOutcome::Timeout && observed == ETestletResult::TimedOut);

	switch (observed)
	{
		case ETestletResult::Passed:
			ReportLine(label, "passed");
			break;
		case ETestletResult::Failed:
			ReportLine(label, ("FAILED (exit code " + std::to_string(exitCode) + ")").c_str());
			break;
		case ETestletResult::Crashed:
			ReportLine(label, ("crashed (exit code " + std::to_string(exitCode) + ")").c_str());
			break;
		case ETestletResult::TimedOut:
			ReportLine(label, "TIMEOUT (killed past its deadline)");
			break;
		case ETestletResult::SpawnFailed:
			ReportLine(label, "could not spawn a child process");
			break;
	}

	if (asDesigned && observed != ETestletResult::Passed)
	{
		ReportLine(label, "passed as designed");
	}

	testEnv.NoteChildResult(testletIndex, asDesigned ? ETestletResult::Passed : observed);
}

void StartChild(const char* selfPath, TestEnv& testEnv, const std::size_t testletIndex,
				std::vector<RunnerChild>& running)
{
	OS::FileHandle outRead;
	OS::FileHandle outWrite;
	OS::FileHandle errRead;
	OS::FileHandle errWrite;

	if (!OS::CreatePipe(outRead, outWrite) || !OS::CreatePipe(errRead, errWrite))
	{
		RecordOutcome(testEnv, testletIndex, ETestletResult::SpawnFailed, 0);

		return;
	}

	OS::ProcessSpawnDesc desc;
	desc.path = selfPath;
	desc.arguments.push_back(("--child-testlet=" + std::to_string(testletIndex)).c_str());
	desc.arguments.push_back(("--parent-pid=" + std::to_string(OS::Process::GetCurrentProcess().GetId())).c_str());
	desc.strOut = std::move(outWrite);
	desc.strErr = std::move(errWrite);

	OS::Process spawned;
	const std::uint32_t timeoutMs = testEnv.GetTestletTimeoutMilliSecs(testletIndex);
	const auto deadline = std::chrono::steady_clock::now() +
						  std::chrono::milliseconds(timeoutMs == 0 ? DefaultTestletTimeoutMs() : timeoutMs);

	if (!spawned.Spawn(desc))
	{
		OS::Close(std::move(outRead));
		OS::Close(std::move(errRead));
		RecordOutcome(testEnv, testletIndex, ETestletResult::SpawnFailed, 0);

		return;
	}

	OS::Close(std::move(desc.strOut));
	OS::Close(std::move(desc.strErr));

#if !PLATFORM_WINDOWS
	(void) ::fcntl(outRead.fd, F_SETFL, O_NONBLOCK);
	(void) ::fcntl(errRead.fd, F_SETFL, O_NONBLOCK);
#endif // !PLATFORM_WINDOWS

	running.push_back(RunnerChild{
			std::move(spawned), std::move(outRead), std::move(errRead), testletIndex, deadline, {}, {}, false, false});
}

bool AnySoleRunning(const std::vector<RunnerChild>& running, TestEnv& testEnv)
{
	return std::any_of(running.begin(), running.end(),
					   [&testEnv](const RunnerChild& child) { return testEnv.IsTestletSole(child.testletIndex); });
}
} // namespace

int RunTestletsAsProcesses(const char* selfPath, TestEnv& testEnv)
{
	const std::vector<std::size_t> selected = testEnv.GetSelectedTestletIndices();
	const unsigned int maxParallel = std::max(1u, std::thread::hardware_concurrency());

	std::vector<RunnerChild> running;
	std::size_t next = 0;

	while (next < selected.size() || !running.empty())
	{
		bool soleRunning = AnySoleRunning(running, testEnv);
		bool nextIsSole = next < selected.size() && testEnv.IsTestletSole(selected[next]);

		while (next < selected.size() && running.size() < maxParallel && !soleRunning &&
			   !(nextIsSole && !running.empty()))
		{
			const bool startingSole = testEnv.IsTestletSole(selected[next]);
			StartChild(selfPath, testEnv, selected[next], running);
			++next;

			if (startingSole)
			{
				break;
			}

			soleRunning = AnySoleRunning(running, testEnv);
			nextIsSole = next < selected.size() && testEnv.IsTestletSole(selected[next]);
		}

		for (RunnerChild& child : running)
		{
			DrainChild(child, testEnv.GetTestletLabel(child.testletIndex));
		}

		std::fflush(stdout);

		for (std::size_t index = 0; index < running.size();)
		{
			RunnerChild& child = running[index];
			int exitCode = 0;
			const auto waited = child.process.WaitForExit(0, exitCode);

			if (waited == OS::EProcessWaitResult::Exited)
			{
				DrainChild(child, testEnv.GetTestletLabel(child.testletIndex));
				RecordOutcome(testEnv, child.testletIndex, ClassifyExitCode(exitCode), exitCode);
				running.erase(running.begin() + static_cast<std::ptrdiff_t>(index));

				continue;
			}

			if (waited == OS::EProcessWaitResult::Failed)
			{
				DrainChild(child, testEnv.GetTestletLabel(child.testletIndex));
				RecordOutcome(testEnv, child.testletIndex, ETestletResult::SpawnFailed, exitCode);
				running.erase(running.begin() + static_cast<std::ptrdiff_t>(index));

				continue;
			}

			++index;
		}

		const auto now = std::chrono::steady_clock::now();

		for (std::size_t index = 0; index < running.size();)
		{
			RunnerChild& child = running[index];

			if (now < child.deadline)
			{
				++index;

				continue;
			}

			child.process.Kill();

			int exitCode = 0;
			(void) child.process.WaitForExit(2000, exitCode);
			DrainChild(child, testEnv.GetTestletLabel(child.testletIndex));
			RecordOutcome(testEnv, child.testletIndex, ETestletResult::TimedOut, exitCode);
			running.erase(running.begin() + static_cast<std::ptrdiff_t>(index));
		}

		if (!running.empty())
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(PollSliceMs));
		}
	}

	std::fflush(stdout);

	return 0;
}
} // namespace hbe
