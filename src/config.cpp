#include "config.h"

#include "log.h"
#include "string_util.h"

#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace ncmt {
namespace {

std::mutex g_runtimeMutex;
Config g_runtimeConfig;

std::wstring JoinPath(const std::wstring& a, const std::wstring& b) {
  if (a.empty()) return b;
  if (b.empty()) return a;
  if (a.back() == L'\\' || a.back() == L'/') return a + b;
  return a + L"\\" + b;
}

std::map<std::string, std::string> ParseIni(const std::wstring& path) {
  std::map<std::string, std::string> values;
  std::ifstream file(path, std::ios::binary);
  if (!file.is_open()) return values;
  std::string line;
  while (std::getline(file, line)) {
    line = TrimA(line);
    if (line.empty() || line[0] == ';' || line[0] == '#') continue;
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string key = TrimA(line.substr(0, eq));
    std::string value = TrimA(line.substr(eq + 1));
    for (char& c : key) {
      c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    values[key] = value;
  }
  return values;
}

void ApplyValues(Config* cfg, const std::map<std::string, std::string>& values) {
  if (!cfg) return;
  auto get = [&](const char* key) -> std::string {
    auto it = values.find(key);
    return it == values.end() ? std::string() : it->second;
  };

  if (values.count("enabled")) cfg->enabled = ParseBool(get("enabled"), true);
  if (values.count("respect_custom_themes")) {
    cfg->respect_custom_themes = ParseBool(get("respect_custom_themes"), true);
  }
  if (values.count("startup_apply")) {
    cfg->startup_apply = ParseBool(get("startup_apply"), true);
  }
  if (values.count("probe_only")) cfg->probe_only = ParseBool(get("probe_only"), false);
  if (values.count("resource_hijack")) {
    cfg->resource_hijack = ParseBool(get("resource_hijack"), false);
  }
  if (values.count("glass_enabled")) {
    cfg->glass_enabled = ParseBool(get("glass_enabled"), false);
  }
  if (values.count("glass_osr")) {
    cfg->glass_osr = ParseBool(get("glass_osr"), false);
  }
  if (values.count("amll_enabled")) {
    cfg->amll_enabled = ParseBool(get("amll_enabled"), true);
  }
  if (values.count("glass_opacity")) {
    int opacity = ParseInt(get("glass_opacity"), 75);
    if (opacity < 40) opacity = 40;
    if (opacity > 95) opacity = 95;
    cfg->glass_opacity = opacity;
  }
  if (values.count("theme_source")) {
    cfg->theme_source = (get("theme_source") == "system") ? L"system" : L"apps";
  }
  if (values.count("poll_ms")) {
    int poll = ParseInt(get("poll_ms"), 1000);
    if (poll < 200) poll = 200;
    if (poll > 10000) poll = 10000;
    cfg->poll_ms = poll;
  }
  if (values.count("log_level")) cfg->log_level = get("log_level");
}

std::wstring ProgramDataConfigPath() {
  std::wstring programData = GetEnvW(L"ProgramData");
  if (programData.empty()) return std::wstring();
  return JoinPath(programData, L"NCMThemeFollower\\config.ini");
}

std::wstring LocalConfigPath() {
  std::wstring local = GetEnvW(L"LOCALAPPDATA");
  if (local.empty()) local = GetEnvW(L"USERPROFILE");
  if (local.empty()) return std::wstring();
  return JoinPath(local, L"NCMThemeFollower\\config.ini");
}

std::wstring PortableConfigPath() {
  const std::wstring dllDir = GetModuleDirW(nullptr);
  if (dllDir.empty()) return std::wstring();
  return JoinPath(dllDir, L"ncm-theme-follower.ini");
}

std::wstring ExistingPath(const std::wstring& path) {
  return FileExistsW(path) ? path : std::wstring();
}

}  // namespace

std::wstring GetUserConfigPath() { return LocalConfigPath(); }

std::wstring GetDefaultConfigPath() { return ProgramDataConfigPath(); }

std::wstring GetConfigFilePath() {
  const std::wstring local = LocalConfigPath();
  if (FileExistsW(local)) return local;
  const std::wstring programData = ProgramDataConfigPath();
  if (FileExistsW(programData)) return programData;
  const std::wstring portable = PortableConfigPath();
  if (FileExistsW(portable)) return portable;
  return programData.empty() ? local : programData;
}

Config LoadConfig() {
  Config cfg;

  const std::wstring programData = ProgramDataConfigPath();
  const std::wstring local = LocalConfigPath();
  const std::wstring portable = PortableConfigPath();
  std::vector<std::wstring> readPaths;

  if (FileExistsW(programData)) {
    ApplyValues(&cfg, ParseIni(programData));
    readPaths.push_back(programData);
  }
  if (FileExistsW(local)) {
    ApplyValues(&cfg, ParseIni(local));
    readPaths.push_back(local);
  }
  if (FileExistsW(portable)) {
    ApplyValues(&cfg, ParseIni(portable));
    readPaths.push_back(portable);
  }

  if (const wchar_t* probe = _wgetenv(L"NCM_THEME_FOLLOWER_PROBE")) {
    cfg.probe_only = (probe[0] == L'1');
  }

  std::wstring paths;
  for (size_t i = 0; i < readPaths.size(); ++i) {
    if (i) paths += L", ";
    paths += readPaths[i];
  }
  if (paths.empty()) paths = L"(defaults)";

  SetRuntimeConfig(cfg);
  LogSetLevel(cfg.log_level);
  Log(LogLevel::kInfo,
      "config read=" + Utf16ToUtf8(paths) + " enabled=" +
          (cfg.enabled ? "1" : "0") +
          " respect_custom=" + (cfg.respect_custom_themes ? "1" : "0") +
          " probe_only=" + (cfg.probe_only ? "1" : "0") +
          " resource_hijack=" + (cfg.resource_hijack ? "1" : "0") +
          " glass_enabled=" + (cfg.glass_enabled ? "1" : "0") +
          " glass_osr=" + (cfg.glass_osr ? "1" : "0") +
          " amll_enabled=" + (cfg.amll_enabled ? "1" : "0") +
          " glass_opacity=" + std::to_string(cfg.glass_opacity) +
          " theme_source=" + Utf16ToUtf8(cfg.theme_source) +
          " poll_ms=" + std::to_string(cfg.poll_ms));
  return cfg;
}

bool SaveUserConfig(const Config& config) {
  const std::wstring path = LocalConfigPath();
  if (path.empty()) return false;

  const size_t slash = path.find_last_of(L"\\/");
  if (slash != std::wstring::npos) {
    const std::wstring dir = path.substr(0, slash);
    CreateDirectoryW(dir.c_str(), nullptr);
  }

  const std::wstring temporary = path + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
  std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
  if (!file.is_open()) {
    Log(LogLevel::kWarn,
        "SaveUserConfig: cannot open " + Utf16ToUtf8(path));
    return false;
  }
  file << "; NCM Theme Follower user settings\r\n";
  file << "enabled=" << (config.enabled ? 1 : 0) << "\r\n";
  file << "respect_custom_themes=" << (config.respect_custom_themes ? 1 : 0)
       << "\r\n";
  file << "theme_source=" << ((config.theme_source == L"system") ? "system" : "apps")
       << "\r\n";
  file << "poll_ms=" << config.poll_ms << "\r\n";
  file << "startup_apply=" << (config.startup_apply ? 1 : 0) << "\r\n";
  file << "log_level=" << config.log_level << "\r\n";
  file << "probe_only=" << (config.probe_only ? 1 : 0) << "\r\n";
  file << "resource_hijack=" << (config.resource_hijack ? 1 : 0) << "\r\n";
  file << "glass_enabled=" << (config.glass_enabled ? 1 : 0) << "\r\n";
  file << "glass_osr=" << (config.glass_osr ? 1 : 0) << "\r\n";
  file << "amll_enabled=" << (config.amll_enabled ? 1 : 0) << "\r\n";
  file << "glass_opacity=" << config.glass_opacity << "\r\n";
  file.flush();
  file.close();
  const bool ok = file.good() && MoveFileExW(temporary.c_str(), path.c_str(),
                                            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
  if (!ok) DeleteFileW(temporary.c_str());
  Log(ok ? LogLevel::kInfo : LogLevel::kWarn,
      std::string("SaveUserConfig ") + (ok ? "ok " : "failed ") +
          Utf16ToUtf8(path));
  return ok;
}

Config GetRuntimeConfig() {
  std::lock_guard<std::mutex> lock(g_runtimeMutex);
  return g_runtimeConfig;
}

void SetRuntimeConfig(const Config& config) {
  std::lock_guard<std::mutex> lock(g_runtimeMutex);
  g_runtimeConfig = config;
}

}  // namespace ncmt
