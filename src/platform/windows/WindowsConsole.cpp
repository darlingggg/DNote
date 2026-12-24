#include "platform/Console.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdio>

namespace {

bool hasUsableHandle(DWORD which)
{
    HANDLE handle = GetStdHandle(which);
    if (!handle || handle == INVALID_HANDLE_VALUE)
        return false;
    return GetFileType(handle) != FILE_TYPE_UNKNOWN;
}

void reopenStream(const char *name, const char *mode, FILE *stream)
{
    FILE *ignored = nullptr;
    freopen_s(&ignored, name, mode, stream);
}

} // namespace

namespace Platform::Console {

void attachParent()
{
    const bool needOut = !hasUsableHandle(STD_OUTPUT_HANDLE);
    const bool needErr = !hasUsableHandle(STD_ERROR_HANDLE);
    if (!needOut && !needErr)
        return;
    if (!AttachConsole(ATTACH_PARENT_PROCESS))
        return;
    if (needOut)
        reopenStream("CONOUT$", "w", stdout);
    if (needErr)
        reopenStream("CONOUT$", "w", stderr);
    if (!hasUsableHandle(STD_INPUT_HANDLE))
        reopenStream("CONIN$", "r", stdin);
}

} // namespace Platform::Console
