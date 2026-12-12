#include "log.h"

#include "string_util.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <mutex>
#include <string>

namespace ncmt {
namespace {

std::mutex g_mutex;
std::ofstream g_file;
std::wstring g_path;
LogLevel g_level = LogLevel::kInfo;
bool g_initialized = false;

const char* LevelName(LogLevel level) {
  switch (level) {
    case LogLevel::kDebug: return "DEBUG";
    case LogLevel::kInfo: return "INFO";
    case LogLevel::kWarn: return "WARN";
    case LogLevel::kError: return "ERROR";
  }
  return "INFO";
}

std::string Timestamp() {
  auto now = std::chrono::system_clock::now();
  std::time_t t = std::chrono::system_clock::to_time_t(now);
  std::tm tm{};
  localtime_s(&tm, &t);
  char buf[32] = {};
  std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d",
                tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
                tm.tm_min, tm.tm_sec);
  return buf;
}

void OpenLocked() {
  if (g_path.empty()) return;
  CreateDirectoryW(g_path.substr(0, g_path.find_last_of(L"\\/")).c_str(), nullptr);
  g_file.open(g_path, std::ios::app | std::ios::binary);
  if (!g_file.is_open()) {
    // Fallback to TEMP if LOCALAPPDATA is not writable.
    std::wstring temp = GetEnvW(L"TEMP");
    if (temp.empty()) temp = L".";
    g_path = temp + L"\\ncm-theme-follower.log";
    g_file.open(g_path, std::ios::app | std::ios::binary);
  }
}

void RotateLocked() {
  if (!g_file.is_open() || g_path.empty()) return;
  g_file.flush();
  std::streampos size = g_file.tellp();
  if (size < 2 * 1024 * 1024) return;
  g_file.close();
  std::wstring oldPath = g_path + L".1";
  ::MoveFileExW(g_path.c_str(), oldPath.c_str(), MOVEFILE_REPLACE_EXISTING);
  g_file.open(g_path, std::ios::app | std::ios::binary);
}

}  // namespace

void LogInit() {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (g_initialized) return;
  std::wstring local = GetEnvW(L"LOCALAPPDATA");
  if (local.empty()) local = GetEnvW(L"USERPROFILE");
  if (local.empty()) local = L".";
  g_path = local + L"\\NCMThemeFollower\\follower.log";
  OpenLocked();
  g_initialized = true;
}

void LogSetLevel(const std::string& levelName) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (levelName == "debug") g_level = LogLevel::kDebug;
  else if (levelName == "warn") g_level = LogLevel::kWarn;
  else if (levelName == "error") g_level = LogLevel::kError;
  else g_level = LogLevel::kInfo;
}

void Log(LogLevel level, const std::string& message) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (!g_initialized) {
    // Best effort: initialize without re-entering the lock.
    std::wstring local = GetEnvW(L"LOCALAPPDATA");
    if (local.empty()) local = GetEnvW(L"USERPROFILE");
    if (local.empty()) local = L".";
    g_path = local + L"\\NCMThemeFollower\\follower.log";
    OpenLocked();
    g_initialized = true;
  }
  if (!g_file.is_open() || level < g_level) return;
  g_file << Timestamp() << " [" << LevelName(level) << "] " << message << "\n";
  g_file.flush();
  RotateLocked();
}

void Log(LogLevel level, const std::wstring& message) {
  Log(level, Utf16ToUtf8(message));
}

std::wstring GetLogFilePath() {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_path;
}

}  // namespace ncmt
