// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include "HSTL/HVector.h"
#include "OSFileHandle.h"
#include "String/String.h"


namespace OS
{
/// API reference: docs/OSAL/ProcessSpawnDesc/index.html
struct ProcessSpawnDesc
{
	hbe::String path;
	hbe::HVector<hbe::String> arguments;

	FileHandle strIn;
	FileHandle strOut;
	FileHandle strErr;

	bool newConsole = false;
};
} // namespace OS
