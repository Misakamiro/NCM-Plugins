#pragma once

#include <string>

namespace ncmt {

enum class LogLevel { kDebug = 0, kInfo = 1, kWarn = 2, kError = 3 };

void LogInit();
void LogSetLevel(const std::string& levelName);
void Log(LogLevel level, const std::string& message);
void Log(LogLevel level, const std::wstring& message);
std::wstring GetLogFilePath();

}  // namespace ncmt
