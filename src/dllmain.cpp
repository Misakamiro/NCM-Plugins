#include "cef_common.h"
#include "cef_hooks.h"
#include "config.h"
#include "log.h"
#include "module_probe.h"
#include "native_glass.h"
#include "settings_server.h"
#include "string_util.h"
#include "theme_watcher.h"

#include <winver.h>

#include <string>
#include <thread>
#include <vector>

namespace ncmt {
namespace {

// Kept in the binary so uninstall.ps1 can verify the DLL belongs to this
// project before deleting anything from the client directory.
const char kBuildMarker[] = "NCMThemeFollower/1";

std::wstring ReadFileVersion(const std::wstring& path) {
  DWORD handle = 0;
  const DWORD size = ::GetFileVersionInfoSizeW(path.c_str(), &handle);
  if (size == 0) return L"?";
  std::vector<BYTE> data(size);
  if (!::GetFileVersionInfoW(path.c_str(), handle, size, data.data())) {
    return L"?";
  }
  VS_FIXEDFILEINFO* info = nullptr;
  UINT length = 0;
  if (!::VerQueryValueW(data.data(), L"\\", reinterpret_cast<LPVOID*>(&info),
                        &length) ||
      !info) {
    return L"?";
  }
  return std::to_wstring(HIWORD(info->dwFileVersionMS)) + L"." +
         std::to_wstring(LOWORD(info->dwFileVersionMS)) + L"." +
         std::to_wstring(HIWORD(info->dwFileVersionLS)) + L"." +
         std::to_wstring(LOWORD(info->dwFileVersionLS));
}

DWORD WINAPI WorkerThread(LPVOID) {
  LogInit();
  const Config config = LoadConfig();

  const std::wstring exePath = GetModulePathW(nullptr);
  const std::wstring exeDir = GetModuleDirW(nullptr);
  Log(LogLevel::kInfo,
      "worker start marker=" + std::string(kBuildMarker) +
          " pid=" + std::to_string(GetCurrentProcessId()) +
          " exe=" + Utf16ToUtf8(exePath) +
          " version=" + Utf16ToUtf8(ReadFileVersion(exePath)) +
          " dll_dir=" + Utf16ToUtf8(exeDir));

  LogModuleProbe();

  if (config.probe_only) {
    Log(LogLevel::kInfo, "probe_only=1, proxy loaded and forwarding; hooks skipped");
    return 0;
  }


  // Start the UI/settings service before waiting for libcef. The main browser
  // can now be created (and app.html loaded) very early; the injected pill needs
  // the loopback port/token to already exist.
  SettingsServer::Start();
  Log(LogLevel::kInfo,
      std::string("settings server available=") +
          (SettingsServer::Available() ? "1" : "0") + " port=" +
          std::to_string(SettingsServer::Port()));

  const auto started = GetTickCount64();
  ULONGLONG nextNotice = 0;
  while (!GetModuleHandleW(L"libcef.dll")) {
    const auto elapsed = GetTickCount64() - started;
    if (elapsed >= nextNotice) {
      Log(LogLevel::kInfo, "page pid=" + std::to_string(GetCurrentProcessId()) +
          " browser=0 epoch=0 waiting-cef");
      nextNotice = elapsed + 30000;
    }
    Sleep(elapsed < 30000 ? 5 : 1000);
  }
  Log(LogLevel::kInfo, "page pid=" + std::to_string(GetCurrentProcessId()) +
      " browser=0 epoch=0 cef-loaded");
  Log(LogLevel::kInfo, "libcef.dll ready, installing CEF hooks");

  if (!InstallCefHooks()) {
    Log(LogLevel::kError, "InstallCefHooks failed; client left untouched");
    return 0;
  }

  LogModuleProbe(false);
  std::thread([]() {
    ::Sleep(6000);
    LogModuleProbe(true);
  }).detach();

  ThemeWatcher::Start(config);
  Log(LogLevel::kInfo, "theme follower ready");
  return 0;
}

}  // namespace

}  // namespace ncmt

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
  if (reason != DLL_PROCESS_ATTACH) return TRUE;
  ::DisableThreadLibraryCalls(module);

  const std::wstring exePath = ncmt::GetModulePathW(nullptr);
  const std::wstring lowerExe = ncmt::ToLowerW(exePath);
  if (lowerExe.find(L"cloudmusic.exe") == std::wstring::npos) {
    return TRUE;
  }

  const std::wstring commandLine = ncmt::ToLowerW(::GetCommandLineW());
  if (commandLine.find(L"--type=") != std::wstring::npos) {
    return TRUE;  // CEF renderer/GPU/utility process: forwarding only.
  }

  // Register the cloudmusic.dll load notification before the client's main
  // thread can create its first CEF browser. This is what fixes autostart:
  // previously the browser could be created before InstallCefHooks ran, so
  // app.html was missed while native/start.html was still caught.
  ncmt::InstallIatHooksEarly();

  HANDLE thread = ::CreateThread(nullptr, 0, ncmt::WorkerThread, nullptr, 0, nullptr);
  if (thread) ::CloseHandle(thread);
  return TRUE;
}
