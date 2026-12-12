#include "module_probe.h"

#include "log.h"
#include "string_util.h"

#include <windows.h>
#include <psapi.h>

#include <string>
#include <vector>

namespace ncmt {
namespace {

bool InterestingModule(const std::wstring& lower) {
  static const wchar_t* kNeedles[] = {
      L"dcomp",       L"d3d11",      L"d3d10",      L"d3d9",
      L"dxgi",        L"d2d1",       L"dwrite",     L"libcef",
      L"windows.ui",  L"composition", L"uxtheme",    L"dwmapi",
      L"directmanipulation", L"windows.graphics", L"coremessaging",
      L"microsoft.ui", L"winui",     L"xaml"};
  for (const wchar_t* needle : kNeedles) {
    if (lower.find(needle) != std::wstring::npos) return true;
  }
  return false;
}

}  // namespace

void LogModuleProbe(bool log_all) {
  // GetModuleHandle bypasses PEB-module hiding and confirms the important
  // graphics stacks even when EnumProcessModules is filtered by Aegis.
  const wchar_t* kKnown[] = {L"libcef.dll",   L"dcomp.dll",   L"d3d11.dll",
                             L"d3d10.dll",    L"d3d9.dll",    L"dxgi.dll",
                             L"d2d1.dll",     L"dwrite.dll",  L"d3dcompiler_47.dll",
                             L"chrome_elf.dll", L"windows.ui.dll", L"coremessaging.dll"};
  for (const wchar_t* name : kKnown) {
    if (::GetModuleHandleW(name)) {
      Log(LogLevel::kInfo, std::string("module handle: ") +
                               Utf16ToUtf8(name));
    }
  }

  HMODULE modules[1024] = {};
  DWORD needed = 0;
  if (!::EnumProcessModules(::GetCurrentProcess(), modules, sizeof(modules),
                            &needed)) {
    Log(LogLevel::kWarn,
        "module probe: EnumProcessModules failed err=" +
            std::to_string(::GetLastError()));
    return;
  }
  const size_t count = needed / sizeof(HMODULE);
  Log(LogLevel::kInfo,
      "module probe: count=" + std::to_string(count) + " pid=" +
          std::to_string(::GetCurrentProcessId()) +
          " all=" + (log_all ? "1" : "0"));
  for (size_t i = 0; i < count; ++i) {
    wchar_t path[MAX_PATH] = {};
    if (!::GetModuleFileNameW(modules[i], path, MAX_PATH)) continue;
    const std::wstring full = path;
    const size_t slash = full.find_last_of(L"\\/");
    const std::wstring name = slash == std::wstring::npos
                                  ? full
                                  : full.substr(slash + 1);
    const std::wstring lower = ToLowerW(name);
    if (log_all || InterestingModule(lower)) {
      Log(LogLevel::kInfo, "module: " + Utf16ToUtf8(name));
    }
  }
}

}  // namespace ncmt
