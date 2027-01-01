// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "Config/BuildConfig.h"

#if PLATFORM_WINDOWS
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#else
#include <signal.h>
#include <unistd.h>
#endif // PLATFORM_WINDOWS

#include "Console/ConsoleApp.h"
#include "ConsoleDemo.h"
#include "Engine/Engine.h"
#include "Memory/MemoryManager.h"
#include "OSAL/OSProcess.h"
#include "Test/TestEnv.h"
#include "Test/UnitTestCollection.h"
#include "TestRunner.h"
#include "TestSelector.h"


namespace
{
#ifdef TEST_ENABLED
constexpr auto BaseStreamPassBudget = std::chrono::duration<double>(0.001);

void StartParentWatchdog(const std::uint64_t parentPid)
{
#if PLATFORM_WINDOWS
	if (parentPid == 0)
	{
		return;
	}

	std::thread([parentPid]()
	{
		const void* parent = ::OpenProcess(SYNCHRONIZE, FALSE, static_cast<::DWORD>(parentPid));
		if (parent == nullptr)
		{
			return;
		}
		while (::WaitForSingleObject(parent, 50) == WAIT_TIMEOUT)
		{
		}

		::ExitProcess(129);
	}).detach();
#else
	std::thread([parentPid]()
	{
		if (parentPid == 0)
		{
			const pid_t initialParent = ::getppid();

			while (::getppid() == initialParent)
			{
				std::this_thread::sleep_for(std::chrono::milliseconds(50));
			}
		}
		else
		{
			while (::kill(static_cast<pid_t>(parentPid), 0) == 0)
			{
				std::this_thread::sleep_for(std::chrono::milliseconds(50));
			}
		}

		::_exit(129);
	}).detach();
#endif // PLATFORM_WINDOWS
}

int RunChildTestlet(const int argc, const char* argv[], hbe::TestEnv& testEnv, const std::size_t testletIndex,
					const std::uint64_t parentPid)
{
	StartParentWatchdog(parentPid);

	hbe::Engine childEngine;
	childEngine.Initialize(argc, argv);

	if (!testEnv.SelectTestlets({testletIndex}))
	{
		return 2;
	}

	childEngine.GetTaskSystem()
			.GetStream(hbe::TaskSystem::GetBaseTaskStreamIndex())
			.ConfigureBudget(BaseStreamPassBudget);

	hbe::Test::ScheduleSuiteOnBaseStream();

	childEngine.Run();

	const int recorded = testEnv.GetTestletResult(testletIndex);

	if (recorded < 0)
	{
		std::cerr << "EngineTest: the child testlet " << testletIndex << " never recorded a result" << std::endl;

		return 1;
	}

	return recorded == 1 ? 0 : 1;
}

int DuplicateStdout(int fd)
{
#if PLATFORM_WINDOWS
	return ::_dup(fd);
#else
	return ::dup(fd);
#endif
}

std::FILE* OpenFd(int fd, const char* mode)
{
#if PLATFORM_WINDOWS
	return ::_fdopen(fd, mode);
#else
	return ::fdopen(fd, mode);
#endif
}

void WriteDone(const std::string& sessionDir, int exitCode)
{
	std::ofstream done(sessionDir + "/done");
	done << exitCode << '\n';
}

bool RedirectTo(const std::string& path)
{
#if PLATFORM_WINDOWS
	FILE* out = nullptr;
	FILE* err = nullptr;
	const bool outOk = ::freopen_s(&out, path.c_str(), "w", stdout) == 0;
	const bool errOk = ::freopen_s(&err, path.c_str(), "w", stderr) == 0;

	return outOk && errOk;
#else
	const bool out = std::freopen(path.c_str(), "w", stdout) != nullptr;
	const bool err = std::freopen(path.c_str(), "w", stderr) != nullptr;

	return out && err;
#endif // PLATFORM_WINDOWS
}

void RestoreStdout(int savedOutFd, int savedErrFd)
{
	std::fflush(stdout);
	std::fflush(stderr);

#if PLATFORM_WINDOWS
	::_dup2(savedOutFd, 1);
	::_dup2(savedErrFd, 2);
#else
	::dup2(savedOutFd, 1);
	::dup2(savedErrFd, 2);
#endif // PLATFORM_WINDOWS
}

bool SpawnConsoleChild(const char* selfPath, bool pickRequested, const std::string& sessionArg,
					   const std::uint64_t parentPid)
{
	OS::ProcessSpawnDesc desc;
	desc.path = selfPath;
	desc.arguments.push_back("--console");
	desc.arguments.push_back(("--session=" + sessionArg).c_str());
	desc.arguments.push_back(("--parent-pid=" + std::to_string(parentPid)).c_str());

	if (pickRequested)
	{
		desc.arguments.push_back("--pick");
	}

#if PLATFORM_OSX
	const std::string scriptPath = "/tmp/hbe-console-session.sh";
	{
		std::ofstream script(scriptPath);
		script << "#!/bin/sh\n\"" << selfPath << "\"";

		for (const auto& argument : desc.arguments)
		{
			script << ' ' << argument.c_str();
		}

		script << '\n';
	}

	std::filesystem::permissions(scriptPath, static_cast<std::filesystem::perms>(0755));

	OS::ProcessSpawnDesc terminalDesc;
	terminalDesc.path = "/usr/bin/open";
	terminalDesc.arguments.push_back("-a");
	terminalDesc.arguments.push_back("Terminal");
	terminalDesc.arguments.push_back(scriptPath.c_str());

	OS::Process terminal;

	if (!terminal.Spawn(terminalDesc))
	{
		return false;
	}

	terminal.Detach();

	return true;
#elif PLATFORM_LINUX
	for (const char* terminal : {"/usr/bin/x-terminal-emulator", "/usr/bin/xterm"})
	{
		OS::ProcessSpawnDesc terminalDesc;
		terminalDesc.path = terminal;
		terminalDesc.arguments.push_back("-e");
		terminalDesc.arguments.push_back(selfPath);

		for (const auto& argument : desc.arguments)
		{
			terminalDesc.arguments.push_back(argument.c_str());
		}

		OS::Process process;

		if (process.Spawn(terminalDesc))
		{
			process.Detach();

			return true;
		}
	}

	return false;
#else
	desc.newConsole = true;

	OS::Process process;

	if (!process.Spawn(desc))
	{
		return false;
	}

	process.Detach();

	return true;
#endif
}
#endif // TEST_ENABLED
} // namespace

int main(int argc, const char* argv[]) noexcept
{

#ifdef TEST_ENABLED
	std::vector<std::string_view> collectionNames;
	std::vector<std::size_t> testletSelections;
	bool hasSelection = false;
	bool runAll = false;
	bool wantConsoleDemo = false;
	bool wantConsole = false;
	bool wantPick = false;
	bool wantAdopt = false;
	bool isChildTestlet = false;
	std::size_t childTestletIndex = 0;
	std::uint64_t parentPid = 0;
	std::string sessionArg;

	for (int i = 1; i < argc; ++i)
	{
		const std::string_view arg = argv[i];

		if (arg == "--info")
		{
			hbe::Test::RegisterSuite();

			const auto& testEnv = hbe::TestEnv::GetEnv();
			for (std::size_t index = 0; index < testEnv.GetCollectionCount(); ++index)
			{
				const auto& collection = testEnv.GetCollection(index);
				std::cout << std::left << std::setw(32) << collection.GetName() << std::setw(4)
						  << collection.GetTestCount() << ' ' << testEnv.GetCollectionDescription(index) << std::endl;
			}

			return 0;
		}

		if (arg == "--help" || arg == "-h")
		{
			std::cout
					<< "EngineTest - the HardBop engine test runner\n\n"
					<< "Usage:\n"
					<< "  EngineTest                          run the suite; a collection picker opens on a terminal\n"
					<< "  EngineTest --all                    run everything now, without the picker\n"
					<< "  EngineTest --info                   list the collections with testlet counts and "
					   "descriptions\n"
					<< "  EngineTest --consoledemo            play the console demo in this terminal\n"
					<< "  EngineTest --console                open the streaming log console (run/list/tab/...)\n"
					<< "  EngineTest --collection <name>      run only the named collections (the flag may repeat)\n"
					<< "  EngineTest --testlet <index>        run only the numbered testlets (the flag may repeat)\n"
					<< "  EngineTest --help                   this text\n\n"
					<< "Every run opens a console window: the tests execute silently in this process and the log\n"
					<< "streams into that window. Without --all or --collection the window first shows a collection\n"
					<< "picker; nothing picked within 10 seconds runs the whole suite, and any key stops that\n"
					<< "countdown. --session=<id> and --pick are internal flags of that console child.\n\n"
					<< "Both flags also accept an =value form: --collection=OSMemoryTest, --testlet=7.\n"
					<< "The picker keys: up/down move, space ticks, a ticks all or none, enter runs, q quits.\n"
					<< "--process-probe=<code> is internal: the self-spawn test's child exits <code> immediately."
					<< " --child-testlet=<index> is internal: the runner's child runs one testlet and exits with its "
					   "result."
					<< std::endl;

			return 0;
		}

		constexpr std::string_view ProbePrefix = "--process-probe=";
		if (arg.starts_with(ProbePrefix))
		{
			return std::atoi(argv[i] + ProbePrefix.size());
		}

		if (arg == "--all")
		{
			runAll = true;

			continue;
		}

		if (arg == "--consoledemo")
		{
			wantConsoleDemo = true;

			continue;
		}

		if (arg == "--console")
		{
			wantConsole = true;

			continue;
		}

		if (arg == "--pick")
		{
			wantPick = true;

			continue;
		}

		if (arg == "--adopt")
		{
			wantAdopt = true;

			continue;
		}

		constexpr std::string_view SessionPrefix = "--session=";
		if (arg.starts_with(SessionPrefix))
		{
			sessionArg = std::string(arg.substr(SessionPrefix.size()));

			continue;
		}

		if (arg == "--collection" && i + 1 < argc)
		{
			collectionNames.push_back(argv[++i]);
			hasSelection = true;

			continue;
		}

		constexpr std::string_view CollectionPrefix = "--collection=";
		if (arg.starts_with(CollectionPrefix))
		{
			collectionNames.push_back(arg.substr(CollectionPrefix.size()));
			hasSelection = true;

			continue;
		}

		constexpr std::string_view ChildTestletPrefix = "--child-testlet=";
		if (arg.starts_with(ChildTestletPrefix))
		{
			const std::string text(arg.substr(ChildTestletPrefix.size()));
			char* parseEnd = nullptr;
			const unsigned long long index = std::strtoull(text.c_str(), &parseEnd, 10);

			if (parseEnd == text.c_str())
			{
				std::cerr << "EngineTest: '" << text << "' is not a testlet index" << std::endl;

				return 1;
			}

			childTestletIndex = static_cast<std::size_t>(index);
			isChildTestlet = true;

			continue;
		}

		constexpr std::string_view ParentPidPrefix = "--parent-pid=";
		if (arg.starts_with(ParentPidPrefix))
		{
			parentPid = std::strtoull(std::string(arg.substr(ParentPidPrefix.size())).c_str(), nullptr, 10);

			continue;
		}

		if (arg == "--testlet" && i + 1 < argc)
		{
			char* parseEnd = nullptr;
			const unsigned long long index = std::strtoull(argv[++i], &parseEnd, 10);

			if (parseEnd == argv[i])
			{
				std::cerr << "EngineTest: '" << argv[i] << "' is not a testlet index" << std::endl;

				return 1;
			}

			testletSelections.push_back(static_cast<std::size_t>(index));
			hasSelection = true;

			continue;
		}

		constexpr std::string_view TestletPrefix = "--testlet=";
		if (arg.starts_with(TestletPrefix))
		{
			const std::string text(arg.substr(TestletPrefix.size()));
			char* parseEnd = nullptr;
			const unsigned long long index = std::strtoull(text.c_str(), &parseEnd, 10);

			if (parseEnd == text.c_str())
			{
				std::cerr << "EngineTest: '" << text << "' is not a testlet index" << std::endl;

				return 1;
			}

			testletSelections.push_back(static_cast<std::size_t>(index));
			hasSelection = true;
		}
	}

	hbe::Test::RegisterSuite();

	auto& testEnv = hbe::TestEnv::GetEnv();

	if (isChildTestlet)
	{
		return RunChildTestlet(argc, argv, testEnv, childTestletIndex, parentPid);
	}

	const bool childConsole = wantConsole;
	const bool adoptConsole = wantAdopt && !childConsole;
	const bool needsPick = !childConsole && !adoptConsole && !wantConsoleDemo && !hasSelection && !runAll;
	const OS::Process self = OS::Process::GetCurrentProcess();
	const char* selfPath = self.GetPath();
	const std::string sessionId = !sessionArg.empty() ? sessionArg : std::to_string(self.GetId());
	const std::string sessionDir = (std::filesystem::temp_directory_path() / ("hbe-console-" + sessionId)).string();
	const std::string logPath = sessionDir + "/log";
	bool consoleUp = false;
	bool redirected = false;
	int savedOutFd = -1;
	int savedErrFd = -1;

	if (childConsole)
	{
		StartParentWatchdog(parentPid);
		if (wantPick)
		{
			if (hbe::TestSelector::IsInteractive())
			{
				const auto picked = hbe::TestSelector::PickCollections();
				std::ofstream result(sessionDir + "/pick.result");

				if (!picked.has_value())
				{
					result << "cancel" << '\n';
				}
				else if (picked->empty())
				{
					result << "all" << '\n';
				}
				else
				{
					for (const auto index : *picked)
					{
						result << index << '\n';
					}
				}
			}
			else
			{
				std::ofstream result(sessionDir + "/pick.result");
				result << "all" << '\n';
			}
		}
		{
			std::ofstream consolePid(sessionDir + "/console.pid");
			consolePid << self.GetId() << '\n';
		}

		hbe::Engine consoleEngine;
		consoleEngine.Initialize(argc, argv);

		hbe::ConsoleApp console(sessionDir.c_str());
		console.Run();

		return 0;
	}

	if (!wantConsoleDemo)
	{
		std::filesystem::create_directories(sessionDir);
		std::ofstream(sessionDir + "/pick.result", std::ios::trunc);
		std::ofstream(sessionDir + "/done", std::ios::trunc);

		savedOutFd = DuplicateStdout(1);
		savedErrFd = DuplicateStdout(2);
		redirected = RedirectTo(logPath);

		if (!redirected)
		{
			RestoreStdout(savedOutFd, savedErrFd);

#if PLATFORM_WINDOWS
			const int errnoCode = errno;
			const DWORD lastError = ::GetLastError();
			const std::string reason =
					"errno=" + std::to_string(errnoCode) + " GetLastError=" + std::to_string(lastError) + "\n";
			const HANDLE marker =
					::CreateFileA((sessionDir + "/redirect-failed").c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
								  CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			DWORD written = 0;

			if (marker != INVALID_HANDLE_VALUE)
			{
				(void) ::WriteFile(marker, reason.c_str(), static_cast<DWORD>(reason.size()), &written, nullptr);
				(void) ::CloseHandle(marker);
			}

			int logFd = -1;
			const int opened = ::_sopen_s(&logFd, logPath.c_str(), _O_WRONLY | _O_CREAT | _O_TRUNC | _O_TEXT,
										  _SH_DENYNO, _S_IREAD | _S_IWRITE);

			if (opened == 0 && logFd >= 0)
			{
				(void) ::_dup2(logFd, 1);
				(void) ::_dup2(logFd, 2);
				(void) ::_close(logFd);
				redirected = true;
			}
			else
			{
				(void) RedirectTo("NUL");
			}
#else
			(void) RedirectTo("/dev/tty");
#endif // PLATFORM_WINDOWS
		}
	}

	hbe::Engine hengine;
	hengine.Initialize(argc, argv);

	if (wantConsoleDemo)
	{
		StartParentWatchdog(parentPid);

		hbe::ConsoleDemo::Run();

		return 0;
	}

	if (adoptConsole)
	{
		consoleUp = true;
	}
	else
	{
		consoleUp = self.IsValid() && selfPath != nullptr && selfPath[0] != '\0' &&
					SpawnConsoleChild(selfPath, needsPick, sessionId, self.GetId());

		if (!consoleUp)
		{
			RestoreStdout(savedOutFd, savedErrFd);
			redirected = false;
		}
	}

	if (hasSelection)
	{
		if (!testletSelections.empty() && !testEnv.SelectTestlets(testletSelections))
		{
			WriteDone(sessionDir, 1);

			return 1;
		}

		if (!collectionNames.empty())
		{
			std::vector<std::size_t> collectionIndices;

			for (const auto& name : collectionNames)
			{
				bool found = false;

				for (std::size_t index = 0; index < testEnv.GetCollectionCount(); ++index)
				{
					if (name == testEnv.GetCollection(index).GetName())
					{
						collectionIndices.push_back(index);
						found = true;

						break;
					}
				}

				if (!found)
				{
					std::cerr << "EngineTest: no test collection named '" << name << "'; run with --info to list them"
							  << std::endl;

					WriteDone(sessionDir, 1);

					return 1;
				}
			}

			testEnv.SelectCollections(collectionIndices);
		}
	}
	else if (needsPick && consoleUp)
	{
		bool decided = false;

		while (!decided)
		{
			std::ifstream result(sessionDir + "/pick.result");

			if (result && result.peek() != std::ifstream::traits_type::eof())
			{
				std::vector<std::size_t> collectionIndices;
				bool cancel = false;
				std::string line;

				while (std::getline(result, line))
				{
					if (line == "all")
					{
						break;
					}

					if (line == "cancel")
					{
						cancel = true;

						break;
					}

					if (!line.empty())
					{
						collectionIndices.push_back(static_cast<std::size_t>(std::strtoull(line.c_str(), nullptr, 10)));
					}
				}

				if (cancel)
				{
					WriteDone(sessionDir, 0);

					return 0;
				}

				if (!collectionIndices.empty())
				{
					testEnv.SelectCollections(collectionIndices);
				}

				decided = true;

				break;
			}

			std::this_thread::sleep_for(std::chrono::milliseconds(100));
		}

		if (!decided)
		{
			hengine.ConsoleOutLn("EngineTest: the picker closed without an answer, so the whole suite runs.");
		}
	}
	else if (runAll || wantConsoleDemo || wantConsole)
	{
		if (runAll)
		{
			hengine.ConsoleOutLn(("EngineTest: running all " + std::to_string(testEnv.GetTestletCount()) +
								  " testlets of " + std::to_string(testEnv.GetCollectionCount()) + " collections.")
										 .c_str());
		}
	}
	else if (hbe::TestSelector::IsInteractive())
	{
		const auto picked = hbe::TestSelector::PickCollections();

		if (!picked.has_value())
		{
			return 0;
		}

		if (picked->empty())
		{
			hengine.ConsoleOutLn("EngineTest: nothing was ticked, so nothing runs");

			return 0;
		}

		testEnv.SelectCollections(*picked);
	}
	else
	{
		hengine.ConsoleOutLn("EngineTest: running the whole suite. --info lists the collections, --collection <name> "
							 "and --testlet <index> run a subset, --help shows everything.");
	}

	hbe::RunTestletsAsProcesses(selfPath, testEnv);

	hengine.ShutDown();
	hengine.Run();

	int exitCode = 0;
	std::string summaryLine;

	if (testEnv.GetExecutedTestletCount() != testEnv.GetSelectedTestletCount())
	{
		std::cerr << "EngineTest: only " << testEnv.GetExecutedTestletCount() << " of "
				  << testEnv.GetSelectedTestletCount();
		std::cerr << " selected testlets ran, so the engine never drove the suite it was given" << std::endl;

		exitCode = 1;
		summaryLine = "EngineTest: incomplete run - only " + std::to_string(testEnv.GetExecutedTestletCount()) +
					  " of " + std::to_string(testEnv.GetSelectedTestletCount()) + " selected testlets ran";
	}
	else
	{
		const unsigned int failures = testEnv.GetFailureCount();

		if (failures > 0)
		{
			std::cerr << "EngineTest: " << failures << " testlet(s) FAILED" << std::endl;

			exitCode = 1;
			summaryLine = "EngineTest: " + std::to_string(failures) + " testlet(s) FAILED";
		}
		else
		{
			summaryLine = "EngineTest: all " + std::to_string(testEnv.GetPassCount()) + " collections passed (" +
						  std::to_string(testEnv.GetExecutedTestletCount()) + " testlets)";
		}
	}

	WriteDone(sessionDir, exitCode);

	if (consoleUp)
	{
		std::ofstream stop(sessionDir + "/stop");
	}

	const std::string tallyBlock = "# Total Count = " + std::to_string(testEnv.GetCollectionCount()) + "\n" +
								   "# Test Done = " + std::to_string(testEnv.GetExecutedTestletCount()) + "\n" +
								   "# Invalid Test = 0\n" + "# Pass = " + std::to_string(testEnv.GetPassCount()) +
								   "\n" + "# Fail = " + std::to_string(testEnv.GetFailureCount()) + "\n";

	if (redirected && savedOutFd >= 0)
	{
		if (std::FILE* originalOut = OpenFd(savedOutFd, "w"))
		{
			std::fputs(tallyBlock.c_str(), originalOut);
			std::fprintf(originalOut, "%s\n", summaryLine.c_str());
			std::fflush(originalOut);
		}
	}
	else
	{
		hengine.ConsoleOutLn((tallyBlock + summaryLine).c_str());
	}

	return exitCode;

#else
	std::cerr << "EngineTest: built WITHOUT TEST_ENABLED, so this binary contains no tests." << std::endl;
	std::cerr << "Nothing has been verified, and the exit status used to claim otherwise." << std::endl;
	std::cerr << std::endl;
	std::cerr << "To build and run the suite:" << std::endl;
	std::cerr << "    ./build.sh Applications/EngineTest -dev -debug -release -test" << std::endl;
	std::cerr << "    ./build/Applications/EngineTest/Dev/EngineTest    (or Debug/ or Release/)" << std::endl;
	std::cerr << std::endl;
	std::cerr << "-test adds -DTEST_ENABLED to the entire build tree, and it has to be global: the" << std::endl;
	std::cerr << "test bodies live in the library sources this executable links, not only in this" << std::endl;
	std::cerr << "file. Leaving them out silently is how whole modules stop being tested without" << std::endl;
	std::cerr << "anything failing." << std::endl;
	std::cerr << std::endl;
	std::cerr << "The standards gate does both halves, building and then running the suite:" << std::endl;
	std::cerr << "    .pi/skills/hb-standards/scripts/check.sh --test" << std::endl;

	return 1;
#endif // TEST_ENABLED
}
