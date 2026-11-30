// Copyright (c) 2026 Hansol Park (mooming.go@gmail.com). All rights reserved.

#pragma once

#include "OSFileHandle.h"
#include "HSTL/HVector.h"
#include "String/String.h"


namespace OS
{
struct ProcessSpawnDesc final
{
	hbe::String path;
	FileHandle inStream;
	FileHandle outStream;
	hbe::HVector<hbe::String> arguments;
	hbe::HVector<hbe::String> envVars;
};
} // namespace OS
