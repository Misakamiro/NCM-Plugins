#include <winsock2.h>
#include <ws2tcpip.h>

#include "settings_server.h"

#include "config.h"
#include "log.h"
#include "string_util.h"
#include "theme_watcher.h"

#include <objbase.h>
#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <string>
#include <thread>

namespace ncmt {
namespace SettingsServer {
namespace {

std::atomic<bool> g_started(false);
std::atomic<bool> g_available(false);
std::mutex g_mutex;
int g_port = 0;
std::string g_token;
SOCKET g_listen = INVALID_SOCKET;
std::thread g_thread;

// A 1x1 transparent GIF. Loading it tells the page that the settings request
// was accepted, without needing CORS or a readable fetch response.
const unsigned char kGif1x1[] = {
    0x47, 0x49, 0x46, 0x38, 0x39, 0x61, 0x01, 0x00, 0x01, 0x00, 0x80,
    0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0x21, 0xF9, 0x04,
    0x01, 0x00, 0x00, 0x00, 0x00, 0x2C, 0x00, 0x00, 0x00, 0x00, 0x01,
    0x00, 0x01, 0x00, 0x00, 0x02, 0x02, 0x44, 0x01, 0x00, 0x3B};

std::string MakeToken() {
  GUID guid{};
  if (FAILED(CoCreateGuid(&guid))) {
    return std::to_string(::GetTickCount64()) + std::to_string(::GetCurrentProcessId());
  }
  char buffer[33] = {};
  std::snprintf(buffer, sizeof(buffer),
                "%08X%04X%04X%02X%02X%02X%02X%02X%02X%02X%02X", guid.Data1,
                guid.Data2, guid.Data3, guid.Data4[0], guid.Data4[1],
                guid.Data4[2], guid.Data4[3], guid.Data4[4], guid.Data4[5],
                guid.Data4[6], guid.Data4[7]);
  return buffer;
}

int HexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

std::string UrlDecode(const std::string& input) {
  std::string out;
  out.reserve(input.size());
  for (size_t i = 0; i < input.size(); ++i) {
    if (input[i] == '+') {
      out.push_back(' ');
    } else if (input[i] == '%' && i + 2 < input.size()) {
      const int hi = HexValue(input[i + 1]);
      const int lo = HexValue(input[i + 2]);
      if (hi >= 0 && lo >= 0) {
        out.push_back(static_cast<char>((hi << 4) | lo));
        i += 2;
      } else {
        out.push_back(input[i]);
      }
    } else {
      out.push_back(input[i]);
    }
  }
  return out;
}

std::map<std::string, std::string> ParseQuery(const std::string& query) {
  std::map<std::string, std::string> values;
  size_t start = 0;
  while (start < query.size()) {
    size_t amp = query.find('&', start);
    if (amp == std::string::npos) amp = query.size();
    const std::string pair = query.substr(start, amp - start);
    const size_t eq = pair.find('=');
    if (eq != std::string::npos) {
      values[UrlDecode(pair.substr(0, eq))] = UrlDecode(pair.substr(eq + 1));
    }
    start = amp + 1;
  }
  return values;
}

void SendAll(SOCKET socket, const char* data, size_t size) {
  size_t sent = 0;
  while (sent < size) {
    const int n = ::send(socket, data + sent,
                         static_cast<int>(size - sent), 0);
    if (n <= 0) return;
    sent += static_cast<size_t>(n);
  }
}

void SendGif(SOCKET socket) {
  const char* headers =
      "HTTP/1.1 200 OK\r\n"
      "Content-Type: image/gif\r\n"
      "Content-Length: 43\r\n"
      "Cache-Control: no-store\r\n"
      "Access-Control-Allow-Origin: *\r\n"
      "Connection: close\r\n\r\n";
  SendAll(socket, headers, std::strlen(headers));
  SendAll(socket, reinterpret_cast<const char*>(kGif1x1), sizeof(kGif1x1));
}

void SendError(SOCKET socket, const char* headers) {
  SendAll(socket, headers, std::strlen(headers));
}


void OpenSettingsWindow() {
  const std::wstring dllDir = GetModuleDirW(nullptr);
  std::wstring exe = dllDir + L"\\NCMThemeFollowerSettings.exe";
  if (!FileExistsW(exe)) {
    const std::wstring local = GetEnvW(L"LOCALAPPDATA");
    if (!local.empty()) {
      exe = local + L"\\NCMThemeFollower\\NCMThemeFollowerSettings.exe";
    }
  }
  if (!FileExistsW(exe)) {
    Log(LogLevel::kError,
        "settings window not found: " + Utf16ToUtf8(exe));
    return;
  }
  HINSTANCE result = ::ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr,
                                     dllDir.c_str(), SW_SHOWNORMAL);
  if (reinterpret_cast<INT_PTR>(result) <= 32) {
    Log(LogLevel::kWarn,
        "ShellExecuteW(settings) failed code=" +
            std::to_string(reinterpret_cast<INT_PTR>(result)));
  } else {
    Log(LogLevel::kInfo, "opened settings window: " + Utf16ToUtf8(exe));
  }
}

void HandleClient(SOCKET client) {
  char buffer[4096] = {};
  const int received = ::recv(client, buffer, sizeof(buffer) - 1, 0);
  if (received <= 0) {
    ::closesocket(client);
    return;
  }
  std::string request(buffer, static_cast<size_t>(received));
  const size_t lineEnd = request.find("\r\n");
  const std::string line = request.substr(0, lineEnd);
  const size_t sp1 = line.find(' ');
  const size_t sp2 = (sp1 == std::string::npos) ? std::string::npos
                                                : line.find(' ', sp1 + 1);
  if (sp1 == std::string::npos || sp2 == std::string::npos) {
    SendError(client, "HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    ::closesocket(client);
    return;
  }
  const std::string method = line.substr(0, sp1);
  const std::string target = line.substr(sp1 + 1, sp2 - sp1 - 1);
  const size_t question = target.find('?');
  const std::string path = target.substr(0, question);
  const std::map<std::string, std::string> query =
      (question == std::string::npos) ? std::map<std::string, std::string>()
                                      : ParseQuery(target.substr(question + 1));

  const bool isSet = (path == "/set");
  const bool isOpenSettings = (path == "/open-settings");
  const bool isAck = (path == "/ack");
  if (method != "GET" ||
      (!isSet && !isOpenSettings && !isAck)) {
    SendError(client, "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    ::closesocket(client);
    return;
  }

  std::string expectedToken;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    expectedToken = g_token;
  }
  auto tokenIt = query.find("token");
  if (tokenIt == query.end() || tokenIt->second != expectedToken) {
    Log(LogLevel::kWarn, "settings request rejected: bad token");
    SendError(client, "HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    ::closesocket(client);
    return;
  }

  if (isAck) {
    if (query.count("browser") && query.count("epoch") && query.count("state") &&
        ThemeWatcher::Acknowledge(std::atoi(query.at("browser").c_str()),
            std::strtoull(query.at("epoch").c_str(), nullptr, 10), query.at("state"))) {
      SendGif(client);
    } else {
      SendError(client, "HTTP/1.1 409 Conflict\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    }
    ::closesocket(client);
    return;
  }

  if (isOpenSettings) {
    OpenSettingsWindow();
    SendGif(client);
    ::closesocket(client);
    return;
  }

  Config config = GetRuntimeConfig();
  auto enabledIt = query.find("enabled");
  auto respectIt = query.find("respect");
  auto sourceIt = query.find("source");
  auto glassIt = query.find("glass");
  auto glassOpacityIt = query.find("glass_opacity");
  auto amllIt = query.find("amll");
  if (enabledIt != query.end()) {
    config.enabled = (enabledIt->second != "0");
  }
  if (respectIt != query.end()) {
    config.respect_custom_themes = (respectIt->second != "0");
  }
  if (sourceIt != query.end()) {
    config.theme_source =
        (sourceIt->second == "system") ? L"system" : L"apps";
  }
  if (glassIt != query.end()) {
    config.glass_enabled = (glassIt->second != "0");
  }
  if (amllIt != query.end()) {
    config.amll_enabled = (amllIt->second != "0");
  }
  if (glassOpacityIt != query.end()) {
    int opacity = std::atoi(glassOpacityIt->second.c_str());
    if (opacity < 40) opacity = 40;
    if (opacity > 95) opacity = 95;
    config.glass_opacity = opacity;
  }

  if (!SaveUserConfig(config)) {
    SendError(client, "HTTP/1.1 500 Save Failed\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    ::closesocket(client);
    return;
  }
  ThemeWatcher::UpdateConfig(config);
  Log(LogLevel::kInfo,
      std::string("settings updated enabled=") + (config.enabled ? "1" : "0") +
          " respect_custom=" + (config.respect_custom_themes ? "1" : "0") +
          " theme_source=" + Utf16ToUtf8(config.theme_source));

  SendGif(client);
  ::closesocket(client);
}

void AcceptLoop() {
  while (true) {
    SOCKET client = ::accept(g_listen, nullptr, nullptr);
    if (client == INVALID_SOCKET) {
      Sleep(200);
      continue;
    }
    DWORD timeout = 3000;
    ::setsockopt(client, SOL_SOCKET, SO_RCVTIMEO,
                 reinterpret_cast<const char*>(&timeout), sizeof(timeout));
    HandleClient(client);
  }
}

}  // namespace

void Start() {
  bool expected = false;
  if (!g_started.compare_exchange_strong(expected, true)) return;

  WSADATA wsa{};
  if (::WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
    Log(LogLevel::kError, "SettingsServer: WSAStartup failed");
    return;
  }

  SOCKET listener = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (listener == INVALID_SOCKET) {
    Log(LogLevel::kError, "SettingsServer: socket failed");
    return;
  }

  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  address.sin_port = 0;
  if (::bind(listener, reinterpret_cast<sockaddr*>(&address),
             sizeof(address)) != 0 ||
      ::listen(listener, 8) != 0) {
    Log(LogLevel::kError, "SettingsServer: bind/listen failed");
    ::closesocket(listener);
    return;
  }

  int length = sizeof(address);
  if (::getsockname(listener, reinterpret_cast<sockaddr*>(&address),
                    &length) != 0) {
    Log(LogLevel::kError, "SettingsServer: getsockname failed");
    ::closesocket(listener);
    return;
  }

  {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_port = ntohs(address.sin_port);
    g_token = MakeToken();
  }
  g_listen = listener;
  g_available.store(true);
  Log(LogLevel::kInfo,
      "settings server listening on 127.0.0.1:" + std::to_string(g_port));
  g_thread = std::thread(AcceptLoop);
  g_thread.detach();
}

bool Available() { return g_available.load(); }

int Port() {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_port;
}

std::string Token() {
  std::lock_guard<std::mutex> lock(g_mutex);
  return g_token;
}

}  // namespace SettingsServer
}  // namespace ncmt
