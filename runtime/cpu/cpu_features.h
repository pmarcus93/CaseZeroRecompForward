// Whether this processor can run the recompiled game code this build was made with.
#pragma once
#include <string>

namespace CpuFeatures
{
// The instruction set the recompiled code was compiled for, for the log.
const char* CodeLevel();

// What this processor lacks for that code, as names separated by spaces; empty when nothing.
// Always empty unless the build used -DCZ_PPC_X64_V3=ON.
std::string Missing();
} // namespace CpuFeatures
