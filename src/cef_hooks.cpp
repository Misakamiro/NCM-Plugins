#include "cef_hooks.h"

#include "cef_common.h"
#include "capi/cef_app_capi.h"
#include "capi/cef_render_handler_capi.h"
#include "log.h"
#include "native_glass.h"
#include "settings_server.h"
#include "string_util.h"
#include "theme_bridge.h"
#include "theme_watcher.h"
#include "web_assets.h"

#include "detours.h"

#include <dwmapi.h>
#include <psapi.h>

#include <cstring>
#include <cwchar>

namespace ncmt {
namespace {

using PFN_CreateSync = cef_browser_t*(CEF_CALLBACK*)(
    const cef_window_info_t*, cef_client_t*, const cef_string_t*,
    const cef_browser_settings_t*, cef_dictionary_value_t*,
    cef_request_context_t*);

using PFN_CreateAsync = int(CEF_CALLBACK*)(
    const cef_window_info_t*, cef_client_t*, const cef_string_t*,
    const cef_browser_settings_t*, cef_dictionary_value_t*,
    cef_request_context_t*);

using PFN_RegisterScheme = int(CEF_CALLBACK*)(
    const cef_string_t*, const cef_string_t*, cef_scheme_handler_factory_t*);
using PFN_CefInitialize = int(CEF_CALLBACK*)(
    const cef_main_args_t*, const cef_settings_t*, cef_app_t*, void*);

using PFN_GetLoadHandler = cef_load_handler_t*(CEF_CALLBACK*)(cef_client_t*);
using PFN_OnLoadStart = void(CEF_CALLBACK*)(cef_load_handler_t*,
                                            cef_browser_t*, cef_frame_t*,
                                            cef_transition_type_t);
using PFN_FactoryCreate = cef_resource_handler_t*(CEF_CALLBACK*)(
    cef_scheme_handler_factory_t*, cef_browser_t*, cef_frame_t*,
    const cef_string_t*, cef_request_t*);

using PFN_GetResponseHeaders = void(CEF_CALLBACK*)(cef_resource_handler_t*,
                                                   cef_response_t*, int64*,
                                                   cef_string_t*);
using PFN_ReadResponse = int(CEF_CALLBACK*)(cef_resource_handler_t*, void*, int,
                                            int*, cef_callback_t*);
using PFN_Read = int(CEF_CALLBACK*)(cef_resource_handler_t*, void*, int, int*,
                                     cef_resource_read_callback_t*);

PFN_CreateSync g_origCreateSync = nullptr;
PFN_CreateAsync g_origCreateAsync = nullptr;
PFN_RegisterScheme g_origRegisterScheme = nullptr;
PFN_CefInitialize g_origCefInitialize = nullptr;
std::atomic<bool> g_hooksInstalled(false);

// IAT hooks must be installed before the client calls
// cef_browser_host_create_browser_sync(), which can happen before our normal
// worker reaches InstallCefHooks(). The IAT patch is applied from an
// LdrRegisterDllNotification callback when cloudmusic.dll loads.
std::atomic<bool> g_iatNotifRegistered(false);
std::atomic<bool> g_iatCreateSync(false);
std::atomic<bool> g_iatCreateAsync(false);
std::atomic<bool> g_iatRegister(false);
std::atomic<bool> g_iatInitialize(false);
PVOID g_ldrCookie = nullptr;



cef_browser_t* CEF_CALLBACK HookCreateSync(
    const cef_window_info_t*, cef_client_t*, const cef_string_t*,
    const cef_browser_settings_t*, cef_dictionary_value_t*,
    cef_request_context_t*);
int CEF_CALLBACK HookCreateAsync(const cef_window_info_t*, cef_client_t*,
                                 const cef_string_t*,
                                 const cef_browser_settings_t*,
                                 cef_dictionary_value_t*,
                                 cef_request_context_t*);
int CEF_CALLBACK HookRegisterScheme(const cef_string_t*, const cef_string_t*,
                                    cef_scheme_handler_factory_t*);
int CEF_CALLBACK HookCefInitialize(const cef_main_args_t*, const cef_settings_t*,
                                   cef_app_t*, void*);

std::mutex g_mutex;
std::map<cef_client_t*, PFN_GetLoadHandler> g_clientLoadHandlerOrig;
std::map<cef_load_handler_t*, PFN_OnLoadStart> g_loadStartOrig;
std::map<cef_scheme_handler_factory_t*, PFN_FactoryCreate> g_factoryCreateOrig;

struct ResourceState {
  std::wstring url;
  bool processed = false;
  bool processing = false;
  std::string data;
  size_t offset = 0;
  PFN_GetResponseHeaders origHeaders = nullptr;
  PFN_ReadResponse origReadResponse = nullptr;
  PFN_Read origRead = nullptr;
};

std::map<cef_resource_handler_t*, ResourceState> g_resources;

void CEF_CALLBACK NoopCont(cef_callback_t*) {}
void CEF_CALLBACK NoopReadCont(cef_resource_read_callback_t*, int) {}

cef_callback_t MakeNoopCallback() {
  cef_callback_t cb{};
  cb.base.size = sizeof(cef_callback_t);
  cb.cont = NoopCont;
  return cb;
}

cef_resource_read_callback_t MakeNoopReadCallback() {
  cef_resource_read_callback_t cb{};
  cb.base.size = sizeof(cef_resource_read_callback_t);
  cb.cont = NoopReadCont;
  return cb;
}

std::string ShortUrl(const std::wstring& url) {
  std::string s = Utf16ToUtf8(url);
  if (s.size() > 160) s = s.substr(0, 160) + "...";
  return s;
}

// --- Early IAT hooks -------------------------------------------------------
// cloudmusic.dll imports the CEF browser creation APIs directly. Patching its
// IAT when the module loads happens before its code can create the main
// browser, removing the autostart race. No Detours transaction is needed for
// the patched functions.

struct LdrUnicodeString {
  USHORT Length;
  USHORT MaximumLength;
  PWSTR Buffer;
};

struct LdrDllLoadedNotificationData {
  ULONG Flags;
  const LdrUnicodeString* FullDllName;
  const LdrUnicodeString* BaseDllName;
  PVOID DllBase;
  ULONG SizeOfImage;
};

union LdrDllNotificationData {
  ULONG Flags;
  LdrDllLoadedNotificationData Loaded;
};

using PFN_LdrNotificationCallback =
    VOID(NTAPI*)(ULONG, const LdrDllNotificationData*, PVOID);
using PFN_LdrRegisterDllNotification =
    LONG(NTAPI*)(ULONG, PFN_LdrNotificationCallback, PVOID, PVOID*);

bool PatchImportFunction(HMODULE module, const char* dll_name,
                         const char* function_name, void* hook,
                         void** original) {
  if (!module || !hook) return false;
  auto* dos = reinterpret_cast<PIMAGE_DOS_HEADER>(module);
  if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
  auto* nt = reinterpret_cast<PIMAGE_NT_HEADERS>(
      reinterpret_cast<BYTE*>(module) + dos->e_lfanew);
  if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
  const auto& dir =
      nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  if (!dir.VirtualAddress || !dir.Size) return false;

  auto* descriptor = reinterpret_cast<PIMAGE_IMPORT_DESCRIPTOR>(
      reinterpret_cast<BYTE*>(module) + dir.VirtualAddress);
  for (; descriptor->Name; ++descriptor) {
    const char* dll =
        reinterpret_cast<const char*>(module) + descriptor->Name;
    if (_stricmp(dll, dll_name) != 0) continue;
    if (!descriptor->OriginalFirstThunk) continue;

    auto* original_thunk = reinterpret_cast<PIMAGE_THUNK_DATA>(
        reinterpret_cast<BYTE*>(module) + descriptor->OriginalFirstThunk);
    auto* iat = reinterpret_cast<PIMAGE_THUNK_DATA>(
        reinterpret_cast<BYTE*>(module) + descriptor->FirstThunk);
    for (; original_thunk->u1.AddressOfData; ++original_thunk, ++iat) {
      if (IMAGE_SNAP_BY_ORDINAL(original_thunk->u1.Ordinal)) continue;
      auto* import_name = reinterpret_cast<PIMAGE_IMPORT_BY_NAME>(
          reinterpret_cast<BYTE*>(module) +
          static_cast<DWORD>(original_thunk->u1.AddressOfData));
      if (strcmp(reinterpret_cast<const char*>(import_name->Name),
                 function_name) != 0) {
        continue;
      }

      void** slot = reinterpret_cast<void**>(&iat->u1.Function);
      if (*slot == hook) {
        // Already patched; keep the original we captured on the first pass.
        return true;
      }
      DWORD old_protect = 0;
      if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old_protect)) {
        return false;
      }
      if (original) *original = *slot;
      *slot = hook;
      VirtualProtect(slot, sizeof(void*), old_protect, &old_protect);
      return true;
    }
  }
  return false;
}


void PatchModuleIat(HMODULE module) {
  if (!module) return;
  if (PatchImportFunction(
          module, "libcef.dll", "cef_browser_host_create_browser_sync",
          reinterpret_cast<void*>(HookCreateSync),
          reinterpret_cast<void**>(&g_origCreateSync))) {
    g_iatCreateSync.store(true);
  }
  if (PatchImportFunction(
          module, "libcef.dll", "cef_browser_host_create_browser",
          reinterpret_cast<void*>(HookCreateAsync),
          reinterpret_cast<void**>(&g_origCreateAsync))) {
    g_iatCreateAsync.store(true);
  }
  if (PatchImportFunction(
          module, "libcef.dll", "cef_register_scheme_handler_factory",
          reinterpret_cast<void*>(HookRegisterScheme),
          reinterpret_cast<void**>(&g_origRegisterScheme))) {
    g_iatRegister.store(true);
  }
  if (PatchImportFunction(
          module, "libcef.dll", "cef_initialize",
          reinterpret_cast<void*>(HookCefInitialize),
          reinterpret_cast<void**>(&g_origCefInitialize))) {
    g_iatInitialize.store(true);
  }
}

void NTAPI LdrDllNotification(ULONG reason,
                              const LdrDllNotificationData* data,
                              PVOID /*context*/) {
  if (reason != 1 || !data) return;  // LDR_DLL_NOTIFICATION_REASON_LOADED
  const LdrUnicodeString* name = data->Loaded.BaseDllName;
  if (!name || !name->Buffer || !data->Loaded.DllBase) return;
  HMODULE module = reinterpret_cast<HMODULE>(data->Loaded.DllBase);
  if (name->Length == 28 &&
      _wcsnicmp(name->Buffer, L"cloudmusic.dll", 14) == 0) {
    PatchModuleIat(module);
  }
}

}  // namespace


void InstallIatHooksEarly() {
  bool expected = false;
  if (g_iatNotifRegistered.compare_exchange_strong(expected, true)) {
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    auto reg = reinterpret_cast<PFN_LdrRegisterDllNotification>(
        GetProcAddress(ntdll, "LdrRegisterDllNotification"));
    PVOID cookie = nullptr;
    if (!reg || reg(0, LdrDllNotification, nullptr, &cookie) != 0) {
      g_iatNotifRegistered.store(false);
    } else {
      g_ldrCookie = cookie;
    }
  }
  if (HMODULE module = GetModuleHandleW(L"cloudmusic.dll")) {
    PatchModuleIat(module);
  }
}

namespace {

template <typename CallbackT, typename OrigFn>
std::string ReadOriginalBody(cef_resource_handler_t* self, OrigFn orig,
                             CallbackT* callback) {
  std::string body;
  if (!orig) return body;
  char buffer[65536];
  for (int i = 0; i < 8192; ++i) {
    int bytesRead = 0;
    const int result = orig(self, buffer, static_cast<int>(sizeof(buffer)),
                            &bytesRead, callback);
    if (bytesRead > 0) body.append(buffer, static_cast<size_t>(bytesRead));
    if (result == 0) break;
    if (bytesRead <= 0) break;
  }
  return body;
}

int ServeState(ResourceState* state, void* data_out, int bytes_to_read,
               int* bytes_read) {
  if (!state || state->offset >= state->data.size()) {
    if (bytes_read) *bytes_read = 0;
    return 0;
  }
  const size_t count = std::min<size_t>(
      static_cast<size_t>(bytes_to_read), state->data.size() - state->offset);
  if (count > 0 && data_out) {
    std::memcpy(data_out, state->data.data() + state->offset, count);
    state->offset += count;
  }
  if (bytes_read) *bytes_read = static_cast<int>(count);
  return count > 0 ? 1 : 0;
}

// Ensures the target response body is fully read and rewritten exactly once.
bool EnsureProcessed(cef_resource_handler_t* self, bool readResponseStyle) {
  std::wstring url;
  ResourceState snapshot;
  bool needProcess = false;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_resources.find(self);
    if (it == g_resources.end()) return false;
    if (it->second.processed) return true;
    if (it->second.processing) return false;
    it->second.processing = true;
    url = it->second.url;
    snapshot = it->second;
    needProcess = true;
  }
  if (!needProcess) return false;

  std::string body;
  if (readResponseStyle && snapshot.origReadResponse) {
    cef_callback_t cb = MakeNoopCallback();
    body = ReadOriginalBody(self, snapshot.origReadResponse, &cb);
  } else if (snapshot.origRead) {
    cef_resource_read_callback_t cb = MakeNoopReadCallback();
    body = ReadOriginalBody(self, snapshot.origRead, &cb);
  } else if (snapshot.origReadResponse) {
    cef_callback_t cb = MakeNoopCallback();
    body = ReadOriginalBody(self, snapshot.origReadResponse, &cb);
  }

  const ULONGLONG started = ::GetTickCount64();
  std::wstring wideBody = Utf8ToUtf16(body);
  std::wstring rewritten;
  std::string action;
  bool changed = false;
  try {
    changed = ThemeBridge::ProcessResource(
        url, wideBody, GetRuntimeConfig(), ThemeWatcher::IsDark(), &rewritten,
        &action);
  } catch (...) {
    Log(LogLevel::kError, "resource processing threw, url=" + ShortUrl(url));
  }

  std::string finalBody = changed ? Utf16ToUtf8(rewritten) : body;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_resources.find(self);
    if (it != g_resources.end()) {
      it->second.data = std::move(finalBody);
      it->second.offset = 0;
      it->second.processed = true;
      it->second.processing = false;
    }
  }
  Log(LogLevel::kInfo,
      "resource " + ShortUrl(url) + " action=" + action +
          " original=" + std::to_string(body.size()) +
          " rewritten=" + std::to_string(changed ? Utf16ToUtf8(rewritten).size()
                                                : body.size()) +
          " ms=" + std::to_string(::GetTickCount64() - started));
  return true;
}

void CEF_CALLBACK HookGetResponseHeaders(cef_resource_handler_t* self,
                                         cef_response_t* response,
                                         int64* response_length,
                                         cef_string_t* redirectUrl) {
  PFN_GetResponseHeaders orig = nullptr;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_resources.find(self);
    if (it != g_resources.end()) orig = it->second.origHeaders;
  }
  if (orig) orig(self, response, response_length, redirectUrl);
  if (response_length) *response_length = -1;
}

int CEF_CALLBACK HookReadResponse(cef_resource_handler_t* self, void* data_out,
                                  int bytes_to_read, int* bytes_read,
                                  cef_callback_t* callback) {
  EnsureProcessed(self, true);
  std::lock_guard<std::mutex> lock(g_mutex);
  auto it = g_resources.find(self);
  if (it == g_resources.end()) return 0;
  return ServeState(&it->second, data_out, bytes_to_read, bytes_read);
}

int CEF_CALLBACK HookRead(cef_resource_handler_t* self, void* data_out,
                          int bytes_to_read, int* bytes_read,
                          cef_resource_read_callback_t* callback) {
  EnsureProcessed(self, false);
  std::lock_guard<std::mutex> lock(g_mutex);
  auto it = g_resources.find(self);
  if (it == g_resources.end()) return 0;
  return ServeState(&it->second, data_out, bytes_to_read, bytes_read);
}

cef_resource_handler_t* CEF_CALLBACK HookFactoryCreate(
    cef_scheme_handler_factory_t* self, cef_browser_t* browser,
    cef_frame_t* frame, const cef_string_t* scheme_name,
    cef_request_t* request) {
  PFN_FactoryCreate orig = nullptr;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_factoryCreateOrig.find(self);
    if (it != g_factoryCreateOrig.end()) orig = it->second;
  }
  if (!orig) return nullptr;

  cef_resource_handler_t* handler = orig(self, browser, frame, scheme_name, request);
  if (!handler || !request) return handler;

  const std::wstring url = TakeCefUserFree(request->get_url(request));
  if (!ThemeBridge::IsTargetResource(url)) return handler;

  {
    std::lock_guard<std::mutex> lock(g_mutex);
    ResourceState state;
    state.url = url;
    state.origHeaders = handler->get_response_headers;
    state.origReadResponse = handler->read_response;
    state.origRead = handler->read;
    g_resources[handler] = std::move(state);
  }
  if (handler->get_response_headers) {
    handler->get_response_headers = HookGetResponseHeaders;
  }
  if (handler->read_response) {
    handler->read_response = HookReadResponse;
  }
  if (handler->read) {
    handler->read = HookRead;
  }
  Log(LogLevel::kInfo, "hijack target: " + ShortUrl(url));
  return handler;
}

int CEF_CALLBACK HookRegisterScheme(
    const cef_string_t* scheme_name, const cef_string_t* domain_name,
    cef_scheme_handler_factory_t* factory) {
  if (factory && GetRuntimeConfig().resource_hijack) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_factoryCreateOrig.count(factory)) {
      g_factoryCreateOrig[factory] = factory->create;
      factory->create = HookFactoryCreate;
    }
  }
  if (!g_origRegisterScheme) return 0;
  return g_origRegisterScheme(scheme_name, domain_name, factory);
}

using LoadEnd = void(CEF_CALLBACK*)(cef_load_handler_t*, cef_browser_t*, cef_frame_t*, int);
std::map<cef_load_handler_t*, LoadEnd> g_loadEndOrig;

void CEF_CALLBACK HookOnLoadStart(cef_load_handler_t* self, cef_browser_t* browser,
                                   cef_frame_t* frame, cef_transition_type_t transition) {
  PFN_OnLoadStart original = nullptr;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    original = g_loadStartOrig[self];
  }
  if (frame && frame->is_main(frame)) ThemeWatcher::ObserveBrowser(browser, true);
  if (original) original(self, browser, frame, transition);
}

void CEF_CALLBACK HookOnLoadEnd(cef_load_handler_t* self, cef_browser_t* browser,
                                 cef_frame_t* frame, int status) {
  LoadEnd original = nullptr;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    original = g_loadEndOrig[self];
  }
  if (frame && frame->is_main(frame)) ThemeWatcher::ObserveBrowser(browser, false);
  if (original) original(self, browser, frame, status);
}

cef_load_handler_t* CEF_CALLBACK HookGetLoadHandler(cef_client_t* self) {
  PFN_GetLoadHandler original = nullptr;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    original = g_clientLoadHandlerOrig[self];
  }
  auto* handler = original ? original(self) : nullptr;
  if (!handler) return nullptr;
  std::lock_guard<std::mutex> lock(g_mutex);
  if (handler->on_load_start != HookOnLoadStart) {
    g_loadStartOrig[handler] = handler->on_load_start;
    handler->on_load_start = HookOnLoadStart;
  }
  if (handler->on_load_end != HookOnLoadEnd) {
    g_loadEndOrig[handler] = handler->on_load_end;
    handler->on_load_end = HookOnLoadEnd;
  }
  return handler;
}


using LifeHandler = cef_life_span_handler_t;
std::map<cef_client_t*, decltype(cef_client_t::get_life_span_handler)> g_lifeHandlers;
std::map<LifeHandler*, decltype(LifeHandler::on_after_created)> g_created;
std::map<LifeHandler*, decltype(LifeHandler::on_before_close)> g_closing;

void CEF_CALLBACK AfterCreated(LifeHandler* self, cef_browser_t* browser) {
  decltype(LifeHandler::on_after_created) original;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    original = g_created[self];
  }
  ThemeWatcher::ObserveBrowser(browser, false);
  if (original) original(self, browser);
}

void CEF_CALLBACK BeforeClose(LifeHandler* self, cef_browser_t* browser) {
  decltype(LifeHandler::on_before_close) original;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    original = g_closing[self];
  }
  CloseGlassBrowser(browser);
  ThemeWatcher::ForgetBrowser(browser);
  if (original) original(self, browser);
}

LifeHandler* CEF_CALLBACK GetLifeHandler(cef_client_t* client) {
  decltype(cef_client_t::get_life_span_handler) original;
  {
    std::lock_guard<std::mutex> lock(g_mutex);
    original = g_lifeHandlers[client];
  }
  auto* handler = original ? original(client) : nullptr;
  if (!handler) return nullptr;
  std::lock_guard<std::mutex> lock(g_mutex);
  if (handler->on_after_created != AfterCreated) {
    g_created[handler] = handler->on_after_created;
    handler->on_after_created = AfterCreated;
  }
  if (handler->on_before_close != BeforeClose) {
    g_closing[handler] = handler->on_before_close;
    handler->on_before_close = BeforeClose;
  }
  return handler;
}

void WrapClient(cef_client_t* client) {
  if (!client) return;
  std::lock_guard<std::mutex> lock(g_mutex);
  if (client->get_load_handler == HookGetLoadHandler) return;
  g_clientLoadHandlerOrig[client] = client->get_load_handler;
  client->get_load_handler = HookGetLoadHandler;
  if (client->get_life_span_handler && client->get_life_span_handler != GetLifeHandler) {
    g_lifeHandlers[client] = client->get_life_span_handler;
    client->get_life_span_handler = GetLifeHandler;
  }
}

cef_browser_t* CEF_CALLBACK HookCreateSync(
    const cef_window_info_t* window_info, cef_client_t* client,
    const cef_string_t* url, const cef_browser_settings_t* settings,
    cef_dictionary_value_t* extra_info, cef_request_context_t* request_context) {
  WrapClient(client);
  if (!g_origCreateSync) return nullptr;
  GlassRequest request(window_info, client, url, settings);
  auto* created = request.Create(g_origCreateSync, window_info, client, url, settings, extra_info, request_context);
  if (created) ThemeWatcher::ObserveBrowser(created, false);
  return created;
}

int CEF_CALLBACK HookCreateAsync(const cef_window_info_t* window_info,
                                 cef_client_t* client, const cef_string_t* url,
                                 const cef_browser_settings_t* settings,
                                 cef_dictionary_value_t* extra_info,
                                 cef_request_context_t* request_context) {
  WrapClient(client);
  if (!g_origCreateAsync) return 0;
  GlassRequest request(window_info, client, url, settings);
  return request.Create(g_origCreateAsync, window_info, client, url, settings, extra_info, request_context);
}

int CEF_CALLBACK HookCefInitialize(
    const cef_main_args_t* args, const cef_settings_t* settings,
    cef_app_t* application, void* windows_sandbox_info) {
  if (!g_origCefInitialize) return 0;
  if (!settings || !EnableGlassRendering()) {
    return g_origCefInitialize(args, settings, application,
                               windows_sandbox_info);
  }
  cef_settings_t transparent_settings = *settings;
  transparent_settings.windowless_rendering_enabled = 1;
  return g_origCefInitialize(args, &transparent_settings, application,
                             windows_sandbox_info);
}

}  // namespace

bool InstallCefHooks() {
  if (g_hooksInstalled.load()) return true;

  // DllMain normally calls this before cloudmusic.dll loads. Calling again is
  // harmless and covers non-standard launch paths.
  InstallIatHooksEarly();

  HMODULE libcef = ::GetModuleHandleW(L"libcef.dll");
  if (!libcef) {
    Log(LogLevel::kError, "InstallCefHooks: libcef.dll not loaded");
    return false;
  }
  g_freeCefUserFree = reinterpret_cast<PFN_FreeCefString>(
      ::GetProcAddress(libcef, "cef_string_userfree_utf16_free"));
  if (!g_freeCefUserFree) {
    Log(LogLevel::kWarn, "cef_string_userfree_utf16_free not found");
  }

  const bool iat_notify = g_iatNotifRegistered.load();
  const bool iat_sync = g_iatCreateSync.load();
  const bool iat_async = g_iatCreateAsync.load();
  const bool iat_reg = g_iatRegister.load();
  const bool iat_initialize = g_iatInitialize.load();

  // Resolve Detour targets only for functions not covered by the cloudmusic.dll
  // IAT patch. When the Ldr notification is registered, cloudmusic.dll will be
  // patched on load; do not Detour the libcef exports as well (double wrap).
  bool detour_sync = false;
  bool detour_async = false;
  bool detour_reg = false;
  if (!iat_notify && !iat_sync) {
    g_origCreateSync = reinterpret_cast<PFN_CreateSync>(
        DetourFindFunction("libcef.dll", "cef_browser_host_create_browser_sync"));
    detour_sync = g_origCreateSync != nullptr;
  }
  if (!iat_notify && !iat_async) {
    g_origCreateAsync = reinterpret_cast<PFN_CreateAsync>(
        DetourFindFunction("libcef.dll", "cef_browser_host_create_browser"));
    detour_async = g_origCreateAsync != nullptr;
  }
  if (!iat_notify && !iat_reg) {
    g_origRegisterScheme = reinterpret_cast<PFN_RegisterScheme>(
        DetourFindFunction("libcef.dll", "cef_register_scheme_handler_factory"));
    detour_reg = g_origRegisterScheme != nullptr;
  }

  Log(LogLevel::kInfo,
      std::string("CEF hook targets: iat_notify=") +
          (iat_notify ? "1" : "0") + " iat_sync=" + (iat_sync ? "1" : "0") +
          " iat_async=" + (iat_async ? "1" : "0") +
          " iat_register=" + (iat_reg ? "1" : "0") +
          " iat_initialize=" + (iat_initialize ? "1" : "0") +
          " detour_sync=" + (detour_sync ? "1" : "0") +
          " detour_async=" + (detour_async ? "1" : "0") +
          " detour_register=" + (detour_reg ? "1" : "0"));

  const bool want_register_detour =
      detour_reg && GetRuntimeConfig().resource_hijack;
  if (!iat_notify && !iat_sync && !iat_async && !iat_reg && !detour_sync &&
      !detour_async && !detour_reg) {
    Log(LogLevel::kError, "no usable CEF hook targets found");
    return false;
  }

  if (detour_sync || detour_async || want_register_detour) {
    LONG error = DetourTransactionBegin();
    if (error != NO_ERROR) {
      Log(LogLevel::kError, "DetourTransactionBegin failed");
      return false;
    }
    DetourUpdateThread(::GetCurrentThread());
    if (detour_sync) {
      DetourAttach(reinterpret_cast<PVOID*>(&g_origCreateSync), HookCreateSync);
    }
    if (detour_async) {
      DetourAttach(reinterpret_cast<PVOID*>(&g_origCreateAsync), HookCreateAsync);
    }
    if (want_register_detour) {
      DetourAttach(reinterpret_cast<PVOID*>(&g_origRegisterScheme),
                   HookRegisterScheme);
    }
    error = DetourTransactionCommit();
    if (error != NO_ERROR) {
      Log(LogLevel::kError,
          "DetourTransactionCommit failed: " + std::to_string(error));
      return false;
    }
  }

  g_hooksInstalled.store(true);
  Log(LogLevel::kInfo,
      std::string("CEF hooks installed: ") +
          (iat_notify || iat_sync || iat_async || iat_reg ? "IAT-first " : "") +
          (detour_sync || detour_async || want_register_detour ? "Detours"
                                                               : "no-detours"));
  return true;
}

}  // namespace ncmt
