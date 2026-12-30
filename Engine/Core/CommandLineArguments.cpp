// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#include "CommandLineArguments.h"

#include <iostream>

#include "Core/Debug.h"


namespace hbe
{
CommandLineArguments::CommandLineArguments(int argc, const char* argv[])
{
	Parse(argc, argv);
}

void CommandLineArguments::Print()
{
	using namespace std;

	cout << "## Command Line Arguments" << endl;
	cout << "# Path: " << executablePath.c_str() << endl;
	cout << "# Executable Filename: " << executableFilename.c_str() << endl;
	cout << "# Number of Arguments = " << arguments.Size() << endl;

	int index = 0;
	for (auto& argument : arguments)
	{
		cout << ++index << " : " << argument.c_str() << endl;
	}
}

void CommandLineArguments::Parse(int argc, const char* argv[])
{
	using namespace std;

	Assert(argc > 0, "CommandLineArguments::Parse - Incorrect argc = ", argc);

	for (int i = 0; i < argc; ++i)
	{
		cout << i << " : " << argv[i] << endl;
	}
}
} // namespace hbe
