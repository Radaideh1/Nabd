// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Diagnosis only: prints functions and lines when a Windows program crashes.
#include <windows.h>

#include <dbghelp.h>

#include <cstdio>

inline LONG CALLBACK printCrash(EXCEPTION_POINTERS *info) {
  if (info->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
  const HANDLE process = GetCurrentProcess();
  SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
  SymInitialize(process, nullptr, TRUE);
  std::fprintf(stderr, "TRACE access %llu of %llx\n", info->ExceptionRecord->ExceptionInformation[0], info->ExceptionRecord->ExceptionInformation[1]);
  CONTEXT context = *info->ContextRecord;
  STACKFRAME64 frame{};
  frame.AddrPC = {context.Rip, 0, AddrModeFlat};
  frame.AddrFrame = {context.Rbp, 0, AddrModeFlat};
  frame.AddrStack = {context.Rsp, 0, AddrModeFlat};
  for (int i = 0; i < 25 && StackWalk64(IMAGE_FILE_MACHINE_AMD64, process, GetCurrentThread(), &frame, &context, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr); ++i) {
    alignas(SYMBOL_INFO) char memory[sizeof(SYMBOL_INFO) + 512]{};
    auto *symbol = reinterpret_cast<SYMBOL_INFO *>(memory);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 500;
    DWORD64 offset = 0;
    DWORD column = 0;
    IMAGEHLP_LINE64 line{};
    line.SizeOfStruct = sizeof line;
    const bool named = SymFromAddr(process, frame.AddrPC.Offset, &offset, symbol);
    const bool lined = SymGetLineFromAddr64(process, frame.AddrPC.Offset, &column, &line);
    std::fprintf(stderr, "TRACE %s %s:%lu\n", named ? symbol->Name : "?", lined ? line.FileName : "?", lined ? line.LineNumber : 0);
  }
  std::fflush(stderr);
  return EXCEPTION_CONTINUE_SEARCH;
}
