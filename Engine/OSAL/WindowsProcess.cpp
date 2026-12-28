// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "Config/BuildConfig.h"
#include "Core/CommonMacros.h"
#include "Log/Logger.h"
#include "OSFileHandle.h"
#include "OSProcess.h"

#if PLATFORM_WINDOWS
#include <windows.h>
#include <filesystem>
#include <optional>
#include <string>

namespace OS
{
namespace
{
[[nodiscard]] std::wstring ToWide(const char* text)
{
	if (text == nullptr || text[0] == '\0')
	{
		return {};
	}

	const int length = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);

	if (length <= 0)
	{
		return {};
	}

	std::wstring wide(static_cast<std::size_t>(length), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, text, -1, wide.data(), length);
	wide.pop_back();

	return wide;
}

[[nodiscard]] std::string ToUtf8(const std::wstring& wide)
{
	if (wide.empty())
	{
		return {};
	}

	const int length = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), -1, nullptr, 0, nullptr, nullptr);

	if (length <= 0)
	{
		return {};
	}

	std::string narrow(static_cast<std::size_t>(length), '\0');
	WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), -1, narrow.data(), length, nullptr, nullptr);
	narrow.pop_back();

	return narrow;
}

void AppendArgument(std::wstring& line, const std::wstring& argument)
{
	line += L" ";

	if (argument.empty() || argument.find_first_of(L" \t\"") == std::wstring::npos)
	{
		line += argument;

		return;
	}

	line += L'"';
	std::size_t backslashes = 0;

	for (const wchar_t character : argument)
	{
		if (character == L'\\')
		{
			++backslashes;

			continue;
		}

		if (character == L'"')
		{
			line.append(backslashes * 2 + 1, L'\\');
			line += L'"';
		}
		else
		{
			line.append(backslashes, L'\\');
			line += character;
		}

		backslashes = 0;
	}

	line.append(backslashes * 2, L'\\');
	line += L'"';
}

[[nodiscard]] std::optional<std::filesystem::path> SearchExecutable(const std::wstring& name)
{
	const std::filesystem::path requested(name);
	const wchar_t* extension = requested.has_extension() ? nullptr : L".exe";
	std::wstring searched(Process::MaxPathBytes, L'\0');
	wchar_t* filePart = nullptr;
	const DWORD written = SearchPathW(nullptr, name.c_str(), extension, Process::MaxPathBytes, searched.data(), &filePart);

	if (written == 0 || written >= Process::MaxPathBytes)
	{
		return {};
	}

	searched.resize(written);

	std::error_code ec;
	const std::filesystem::path canonical = std::filesystem::canonical(std::filesystem::path(searched), ec);

	if (ec)
	{
		return {};
	}

	return canonical;
}
} // namespace

Process Process::GetCurrentProcess()
{
	Process process;
	process.data = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE | SYNCHRONIZE, FALSE,
		::GetCurrentProcessId());

	if (process.data == nullptr)
	{
		return process;
	}

	do
	{
		wchar_t buffer[MaxPathBytes];
		const DWORD length = GetModuleFileNameW(nullptr, buffer, MaxPathBytes);

		if (length == 0 || length >= MaxPathBytes)
			break;

		std::error_code ec;
		const auto canonicalPath = std::filesystem::canonical(std::filesystem::path(buffer), ec);
		if (ec)
			break;

		process.path = ToUtf8(canonicalPath.wstring());
	} ONCE();

	return process;
}

Process::Process()
	: data(nullptr)
{
}

void Process::Release() noexcept
{
	const HANDLE handle = static_cast<HANDLE>(data);

	if (handle != nullptr)
	{
		if (owns)
		{
			Kill();
			(void) ::WaitForSingleObject(handle, INFINITE);
		}

		::CloseHandle(handle);
	}

	data = nullptr;
	owns = false;
}

void Process::Detach() noexcept
{
	if (data != nullptr)
	{
		::CloseHandle(static_cast<HANDLE>(data));
		data = nullptr;
	}

	owns = false;
}

void Process::Kill() const
{
	ReturnIf(!IsValid());

	if (GetProcessId(static_cast<HANDLE>(data)) == ::GetCurrentProcessId())
	{
		const auto log = hbe::Logger::Get("OS::Process");
		log.OutError([pid = ::GetCurrentProcessId()](auto& ls)
		{
			ls << "Refusing to kill the current process (pid:" << pid << ").";
		});

		return;
	}

	const BOOL terminated = TerminateProcess(static_cast<HANDLE>(data), 1);

	if (unlikely(terminated == FALSE))
	{
		const DWORD error = GetLastError();
		const auto log = hbe::Logger::Get("OS::Process");
		log.OutError([error](auto& ls)
		{
			ls << "Process Kill failed. reason(" << error << ").";
		});
	}
}

bool Process::IsValid() const
{
	return data != nullptr;
}

bool Process::Spawn(const ProcessSpawnDesc& desc)
{
	const auto log = hbe::Logger::Get("OS::Process");

	if (IsValid())
	{
		log.OutError([](auto& ls)
		{
			ls << "Process already exists.";
		});

		return false;
	}

	if (desc.path.IsEmpty())
	{
		log.OutError([](auto& ls)
		{
			ls << "Process spawn refused: the descriptor names no executable path.";
		});

		return false;
	}

	const std::wstring executableName = ToWide(desc.path.c_str());
	std::error_code ec;
	std::filesystem::path canonicalPath = std::filesystem::canonical(std::filesystem::path(executableName), ec);

	if (ec)
	{
		const std::optional<std::filesystem::path> searched = SearchExecutable(executableName);

		if (!searched.has_value())
		{
			log.OutError([&ec, path = desc.path.c_str()](auto& ls)
			{
				ls << "Cannot resolve process path '" << path << "': " << ec.message();
			});

			return false;
		}

		canonicalPath = *searched;
	}

	std::wstring commandLine = L'"' + canonicalPath.wstring() + L'"';
	for (const auto& argument : desc.arguments)
	{
		AppendArgument(commandLine, ToWide(argument.c_str()));
	}

	const bool wireStreams = desc.strIn.IsValid() || desc.strOut.IsValid() || desc.strErr.IsValid();

	STARTUPINFOW startupInfo {};
	startupInfo.cb = sizeof(startupInfo);

	if (wireStreams)
	{
		startupInfo.dwFlags = STARTF_USESTDHANDLES;
		startupInfo.hStdInput = desc.strIn.IsValid() ? static_cast<HANDLE>(desc.strIn.data) : nullptr;
		startupInfo.hStdOutput = desc.strOut.IsValid() ? static_cast<HANDLE>(desc.strOut.data) : nullptr;
		startupInfo.hStdError = desc.strErr.IsValid() ? static_cast<HANDLE>(desc.strErr.data) : nullptr;
	}

	PROCESS_INFORMATION processInformation {};
	const DWORD creationFlags = desc.newConsole ? CREATE_NEW_CONSOLE : 0;
	const BOOL created = CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, wireStreams ? TRUE : FALSE,
		creationFlags, nullptr, nullptr, &startupInfo, &processInformation);

	if (created == FALSE)
	{
		const DWORD error = GetLastError();
		log.OutError([error, path = desc.path.c_str()](auto& ls)
		{
			ls << "Process spawn failed for '" << path << "': error(" << error << ").";
		});

		return false;
	}

	CloseHandle(processInformation.hThread);
	data = processInformation.hProcess;
	path = ToUtf8(canonicalPath.wstring());
	owns = true;

	return true;
}

EProcessWaitResult Process::WaitForExit(uint32_t timeoutMilliSecs, int& exitCode) noexcept
{
	exitCode = 0;

	ReturnValueIf(EProcessWaitResult::Failed, !IsValid());
	ReturnValueIf(EProcessWaitResult::Failed, GetProcessId(static_cast<HANDLE>(data)) == ::GetCurrentProcessId());

	const DWORD waited = WaitForSingleObject(static_cast<HANDLE>(data), timeoutMilliSecs);

	if (waited == WAIT_TIMEOUT)
	{
		return EProcessWaitResult::TimedOut;
	}

	if (waited != WAIT_OBJECT_0)
	{
		return EProcessWaitResult::Failed;
	}

	DWORD code = 0;
	if (GetExitCodeProcess(static_cast<HANDLE>(data), &code) == FALSE)
	{
		return EProcessWaitResult::Failed;
	}

	exitCode = static_cast<int>(code);
	CloseHandle(static_cast<HANDLE>(data));
	data = nullptr;

	return EProcessWaitResult::Exited;
}

uint32_t Process::GetId() const noexcept
{
	return ::GetProcessId(static_cast<HANDLE>(data));
}

const char* Process::GetPath() const
{
	return path.c_str();
}
} // namespace OS

#endif // PLATFORM_WINDOWS
