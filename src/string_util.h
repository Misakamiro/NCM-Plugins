#pragma once

#include "cef_common.h"

#include <string>

namespace ncmt {

std::wstring Utf8ToUtf16(const std::string& s);
std::string Utf16ToUtf8(const std::wstring& s);

std::wstring TakeCefUserFree(cef_string_userfree_t s);
std::wstring CefStringToWString(const cef_string_t* s);

bool ExecuteJavaScript(cef_frame_t* frame, const std::string& script,
                       const wchar_t* scriptUrl = L"ncm-theme-follower/inject.js");

std::wstring GetEnvW(const wchar_t* name);
std::wstring GetModulePathW(HMODULE module = nullptr);
std::wstring GetModuleDirW(HMODULE module = nullptr);
bool FileExistsW(const std::wstring& path);
std::wstring ToLowerW(std::wstring s);
std::wstring TrimW(const std::wstring& s);
std::string TrimA(const std::string& s);
bool ParseBool(const std::string& value, bool defaultValue);
int ParseInt(const std::string& value, int defaultValue);

}  // namespace ncmt
