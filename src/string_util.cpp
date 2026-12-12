#include "string_util.h"

#include <cctype>
#include <cwctype>

namespace ncmt {

PFN_FreeCefString g_freeCefUserFree = nullptr;

std::wstring Utf8ToUtf16(const std::string& s) {
  if (s.empty()) return std::wstring();
  int n = ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                                nullptr, 0);
  if (n <= 0) return std::wstring();
  std::wstring out(static_cast<size_t>(n), L'\0');
  ::MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                        out.data(), n);
  return out;
}

std::string Utf16ToUtf8(const std::wstring& s) {
  if (s.empty()) return std::string();
  int n = ::WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                                nullptr, 0, nullptr, nullptr);
  if (n <= 0) return std::string();
  std::string out(static_cast<size_t>(n), '\0');
  ::WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()),
                        out.data(), n, nullptr, nullptr);
  return out;
}

std::wstring TakeCefUserFree(cef_string_userfree_t s) {
  std::wstring out;
  if (!s) return out;
  if (s->str && s->length) {
    out.assign(reinterpret_cast<const wchar_t*>(s->str),
               static_cast<size_t>(s->length));
  }
  if (g_freeCefUserFree) {
    g_freeCefUserFree(s);
  }
  return out;
}

std::wstring CefStringToWString(const cef_string_t* s) {
  if (!s || !s->str || !s->length) return std::wstring();
  return std::wstring(reinterpret_cast<const wchar_t*>(s->str),
                      static_cast<size_t>(s->length));
}

bool ExecuteJavaScript(cef_frame_t* frame, const std::string& script,
                       const wchar_t* scriptUrl) {
  if (!frame) return false;
  const std::wstring code16 = Utf8ToUtf16(script);
  const std::wstring url16 =
      scriptUrl ? std::wstring(scriptUrl) : std::wstring(L"ncm-theme-follower/inject.js");

  cef_string_t code{};
  code.str = reinterpret_cast<cef_char_t*>(const_cast<wchar_t*>(code16.data()));
  code.length = code16.size();
  code.dtor = nullptr;

  cef_string_t url{};
  url.str = reinterpret_cast<cef_char_t*>(const_cast<wchar_t*>(url16.data()));
  url.length = url16.size();
  url.dtor = nullptr;

  frame->execute_java_script(frame, &code, &url, 0);
  return true;
}

std::wstring GetEnvW(const wchar_t* name) {
  DWORD size = ::GetEnvironmentVariableW(name, nullptr, 0);
  if (size == 0) return std::wstring();
  std::wstring out(size, L'\0');
  DWORD got = ::GetEnvironmentVariableW(name, out.data(), size);
  if (got == 0) return std::wstring();
  out.resize(got);
  return out;
}

std::wstring GetModulePathW(HMODULE module) {
  std::wstring buf(MAX_PATH, L'\0');
  for (;;) {
    DWORD n = ::GetModuleFileNameW(module, buf.data(),
                                   static_cast<DWORD>(buf.size()));
    if (n == 0) return std::wstring();
    if (n < buf.size()) {
      buf.resize(n);
      return buf;
    }
    buf.resize(buf.size() * 2);
  }
}

std::wstring GetModuleDirW(HMODULE module) {
  std::wstring path = GetModulePathW(module);
  size_t slash = path.find_last_of(L"\\/");
  if (slash == std::wstring::npos) return path;
  return path.substr(0, slash);
}

bool FileExistsW(const std::wstring& path) {
  DWORD attr = ::GetFileAttributesW(path.c_str());
  return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring ToLowerW(std::wstring s) {
  for (wchar_t& c : s) c = static_cast<wchar_t>(std::towlower(c));
  return s;
}

std::wstring TrimW(const std::wstring& s) {
  size_t begin = 0;
  size_t end = s.size();
  while (begin < end && std::iswspace(s[begin])) ++begin;
  while (end > begin && std::iswspace(s[end - 1])) --end;
  return s.substr(begin, end - begin);
}

std::string TrimA(const std::string& s) {
  size_t begin = 0;
  size_t end = s.size();
  while (begin < end && std::isspace(static_cast<unsigned char>(s[begin]))) ++begin;
  while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
  return s.substr(begin, end - begin);
}

bool ParseBool(const std::string& value, bool defaultValue) {
  std::string v;
  v.reserve(value.size());
  for (char c : value) v.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  if (v == "1" || v == "true" || v == "yes" || v == "on") return true;
  if (v == "0" || v == "false" || v == "no" || v == "off") return false;
  return defaultValue;
}

int ParseInt(const std::string& value, int defaultValue) {
  try {
    size_t used = 0;
    int v = std::stoi(value, &used);
    if (used == 0) return defaultValue;
    return v;
  } catch (...) {
    return defaultValue;
  }
}

}  // namespace ncmt
