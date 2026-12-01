/* mGBA - mode manette (fork DestyNova42/mgba)
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

// Start-up log next to the program (Windows): manette-log.txt says how far mGBA got, and a
// crash writes its code and address there. Helps when nothing shows up.
#pragma once

#ifdef _WIN32
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <cwchar>

namespace ManetteTrace
{
inline const wchar_t* LogPath()
{
  static wchar_t path[MAX_PATH * 2] = {};
  if (!path[0])
  {
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    wchar_t* slash = wcsrchr(path, L'\\');
    if (slash)
      wcscpy(slash + 1, L"manette-log.txt");
  }
  return path;
}

inline void Write(const char* text, bool reset = false)
{
  FILE* f = _wfopen(LogPath(), reset ? L"w" : L"a");
  if (!f)
    return;
  SYSTEMTIME t;
  GetLocalTime(&t);
  fprintf(f, "%02d:%02d:%02d.%03d  %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, text);
  fclose(f);
}

inline LONG WINAPI OnCrash(EXCEPTION_POINTERS* info)
{
  char line[512];
  void* addr = info->ExceptionRecord->ExceptionAddress;
  HMODULE module = nullptr;
  char name[MAX_PATH] = "?";
  if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                             GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                         static_cast<LPCSTR>(addr), &module))
    GetModuleFileNameA(module, name, MAX_PATH);
  snprintf(line, sizeof(line), "PLANTAGE code %08lx a %p (%s + 0x%llx)",
           info->ExceptionRecord->ExceptionCode, addr, name,
           static_cast<unsigned long long>(static_cast<char*>(addr) - reinterpret_cast<char*>(module)));
  Write(line);
  return EXCEPTION_CONTINUE_SEARCH;
}

inline void Start()
{
  Write("demarrage (main)");
  SetUnhandledExceptionFilter(OnCrash);
}
}  // namespace ManetteTrace
#else
namespace ManetteTrace
{
inline void Write(const char*, bool = false) {}
inline void Start() {}
}  // namespace ManetteTrace
#endif
