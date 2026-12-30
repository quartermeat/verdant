#include "Modules/ModuleManager.h"

#if PLATFORM_LINUX && !WITH_EDITOR
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace
{
#if UE_BUILD_SHIPPING
// Keep the marker readable by offline inspectors even with section GC and stripping.
__attribute__((used, retain)) constexpr char ReleaseStamp[] = "VERDANT_BUILD_INFO_B64:" VERDANT_RELEASE_B64 ":END";
constexpr unsigned char VersionLine[] = { VERDANT_RELEASE_BYTES, '\n' };
#else
constexpr char VersionLine[] = "{\"version\":\"development\"}";
#endif

// glibc passes process arguments to ELF constructors. Handle the one
// informational invocation before Unreal initializes a display or profile.
__attribute__((constructor(101))) void PrintVersion(int Argc, char** Argv, char**)
{
    if (Argc == 2 && strcmp(Argv[1], "--version") == 0)
    {
#if UE_BUILD_SHIPPING
        const bool Printed = fwrite(VersionLine, 1, sizeof(VersionLine), stdout) == sizeof(VersionLine);
#else
        const bool Printed = puts(VersionLine) >= 0;
#endif
        _Exit(Printed && fflush(stdout) == 0 ? EXIT_SUCCESS : EXIT_FAILURE);
    }
}
}
#endif

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, Verdant, "Verdant");
