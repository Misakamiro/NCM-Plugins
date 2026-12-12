#pragma once

#include <string>

namespace ncmt {

struct Config {
  bool enabled = true;
  bool respect_custom_themes = true;
  bool startup_apply = true;
  bool probe_only = false;
  // Experimental: rewrite orpheus:// resources in memory. Disabled by default
  // because the 3.1.43 scheme handler streams asynchronously and a naive
  // read_response buffer can truncate the page. The bridge + reload path is
  // the reliable default.
  bool resource_hijack = false;
  // Native Mica glass PoC. Off by default; enabled from the plugin page later.
  bool glass_enabled = false;
  // Deep path: intercept CEF OSR paint buffers and composite the UI onto our
  // own per-pixel-alpha window instead of relying on DWM Mica.
  bool glass_osr = false;
  bool amll_enabled = true;
  int glass_opacity = 75;  // perceived glass concentration, 40..95
  std::wstring theme_source = L"apps";  // apps | system
  int poll_ms = 1000;
  std::string log_level = "info";
};

// Reads defaults, then ProgramData defaults, then the per-user LocalAppData
// override, then an optional portable ini next to the DLL. Also stores the
// effective config as the runtime config.
Config LoadConfig();

// Writes the effective config to %LOCALAPPDATA%\NCMThemeFollower\config.ini.
bool SaveUserConfig(const Config& config);

Config GetRuntimeConfig();
void SetRuntimeConfig(const Config& config);

std::wstring GetConfigFilePath();
std::wstring GetUserConfigPath();
std::wstring GetDefaultConfigPath();

}  // namespace ncmt
