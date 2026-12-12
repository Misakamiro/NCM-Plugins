#include "theme_watcher.h"
#include "log.h"
#include "native_glass.h"
#include "settings_server.h"
#include "string_util.h"
#include "theme_bridge.h"
#include "web_assets.h"

namespace ncmt::ThemeWatcher {
namespace {
using PostTask = int(CEF_CALLBACK*)(cef_thread_id_t, cef_task_t*);
PostTask postTask = nullptr;
std::atomic<bool> started{false}, dark{false}, pending{false}, changed{false};
struct Page {
  cef_browser_t* browser = nullptr;
  ULONGLONG epoch = 0, lastAttempt = 0, lastAck = 0;
  bool main = false;
  std::string state;
  ULONGLONG startupLogged = 0;
};
std::mutex pageMutex;
std::map<int, Page> pages;
ULONGLONG generation = 0;

bool ReadDark(const std::wstring& source) {
  DWORD value = 1;
  DWORD size = sizeof(value);
  const wchar_t* name =
      (source == L"system") ? L"SystemUsesLightTheme" : L"AppsUseLightTheme";
  LONG status = ::RegGetValueW(
      HKEY_CURRENT_USER,
      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
      name, RRF_RT_REG_DWORD, nullptr, &value, &size);
  if (status != ERROR_SUCCESS) {
    Log(LogLevel::kWarn,
        "RegGetValueW(" + Utf16ToUtf8(name) +
            ") failed, status=" + std::to_string(status) + ", assuming light");
    return false;
  }
  return value == 0;
}


std::string Id(int browserId, ULONGLONG epoch) {
  return " pid=" + std::to_string(GetCurrentProcessId()) + " browser=" +
      std::to_string(browserId) + " epoch=" + std::to_string(epoch) + " ";
}

bool IsMain(std::wstring url) {
  url.resize(std::min(url.size(), url.find_first_of(L"?#")));
  return ToLowerW(url) == L"orpheus://orpheus/pub/app.html";
}

void Inspect(cef_browser_t* browser, bool apply) {
  auto* frame = browser->get_main_frame(browser);
  if (!frame) return;
  struct FrameRelease {
    cef_frame_t* frame;
    ~FrameRelease() { frame->base.release(&frame->base); }
  } release{frame};
  if (!frame->is_valid(frame)) return;
  const auto url = TakeCefUserFree(frame->get_url(frame));
  const int browserId = browser->get_identifier(browser);
  const auto now = GetTickCount64();
  bool install = false;
  ULONGLONG epoch;
  {
    std::lock_guard<std::mutex> lock(pageMutex);
    auto found = pages.find(browserId);
    if (found == pages.end()) return;
    auto& page = found->second;
    if (!IsMain(url)) {
      if (page.main) {
        page = Page{page.browser, ++generation};
        Log(LogLevel::kInfo, "page" + Id(browserId, page.epoch) + "waiting");
      }
      if ((!page.startupLogged || now - page.startupLogged >= 30000) &&
          url.rfind(L"orpheus://native/start.html", 0) == 0) {
        page.startupLogged = now;
        Log(LogLevel::kInfo, "page" + Id(browserId, page.epoch) +
            (url.find(L"action=autorun") == std::wstring::npos ? "startup" : "autorun"));
      }
      return;
    }
    if (!page.main) {
      page.main = true;
      Log(LogLevel::kInfo, "page" + Id(browserId, page.epoch) + "mounting");
    }
    epoch = page.epoch;
    if (page.lastAck && now - page.lastAck > 90000) {
      page.lastAck = 0;
      page.state.clear();
      Log(LogLevel::kWarn, "page" + Id(browserId, epoch) + "timeout");
    }
    install = !page.lastAck && (!page.lastAttempt || now - page.lastAttempt >= 6000);
    if (install) page.lastAttempt = now;
  }
  const auto config = GetRuntimeConfig();
  if (install) {
    ExecuteJavaScript(frame, ThemeBridge::BuildBridgeScript(config, dark.load()), L"ncmt/theme.js");
    const auto script = WebAssets::BuildPluginUiScript(config, SettingsServer::Port(), SettingsServer::Token(), browserId, epoch);
    if (!script.empty()) ExecuteJavaScript(frame, script, L"ncmt/plugins.js");
  }
  if (apply) {
    const std::string script = "if(location.protocol==='orpheus:'&&location.host==='orpheus'&&location.pathname==='/pub/app.html'){const config=" +
        WebAssets::ConfigJson(config) + ";window.__ncmApplyConfig?.(config);window.__ncmtSync?.(config);window.__ncmApplySystemTheme?.('" + CurrentTheme() + "');}";
    ExecuteJavaScript(frame, script, L"ncmt/sync.js");
  }
}

struct Task {
  cef_task_t task{};
  std::atomic<int> refs{1};
  static Task* From(cef_base_ref_counted_t* base) { return reinterpret_cast<Task*>(base); }
  static void CEF_CALLBACK Add(cef_base_ref_counted_t* base) { ++From(base)->refs; }
  static int CEF_CALLBACK Release(cef_base_ref_counted_t* base) {
    if (--From(base)->refs) return 0;
    delete From(base);
    return 1;
  }
  static int CEF_CALLBACK One(cef_base_ref_counted_t* base) { return From(base)->refs == 1; }
  static int CEF_CALLBACK Any(cef_base_ref_counted_t* base) { return From(base)->refs > 0; }
  static void CEF_CALLBACK Run(cef_task_t*) {
    pending = false;
    const bool apply = changed.exchange(false);
    std::vector<cef_browser_t*> snapshot;
    {
      std::lock_guard<std::mutex> lock(pageMutex);
      for (auto& item : pages) {
        auto* browser = item.second.browser;
        browser->base.add_ref(&browser->base);
        snapshot.push_back(browser);
      }
    }
    for (auto* browser : snapshot) {
      Inspect(browser, apply);
      browser->base.release(&browser->base);
    }
  }
  Task() {
    task.base = {sizeof(cef_task_t), Add, Release, One, Any};
    task.execute = Run;
  }
};

void Schedule() {
  if (!started || !postTask) return;
  {
    std::lock_guard<std::mutex> lock(pageMutex);
    if (pages.empty() || pending.exchange(true)) return;
  }
  auto* work = new Task();
  if (!postTask(TID_UI, &work->task)) pending = false;
}

ULONGLONG ConfigStamp() {
  WIN32_FILE_ATTRIBUTE_DATA data{};
  GetFileAttributesExW(GetUserConfigPath().c_str(), GetFileExInfoStandard, &data);
  return (static_cast<ULONGLONG>(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
}
}

void ObserveBrowser(cef_browser_t* browser, bool navigating) {
  if (!browser) return;
  const int browserId = browser->get_identifier(browser);
  {
    std::lock_guard<std::mutex> lock(pageMutex);
    auto& page = pages[browserId];
    if (page.browser && !navigating) page.lastAttempt = 0;
    if (!page.browser || navigating) {
      if (!page.browser) browser->base.add_ref(&browser->base);
      page = Page{page.browser ? page.browser : browser, ++generation};
      Log(LogLevel::kInfo, "page" + Id(browserId, page.epoch) + "waiting");
    }
  }
  Schedule();
}

void ForgetBrowser(cef_browser_t* browser) {
  if (!browser) return;
  const int browserId = browser->get_identifier(browser);
  cef_browser_t* old = nullptr;
  {
    std::lock_guard<std::mutex> lock(pageMutex);
    auto found = pages.find(browserId);
    if (found == pages.end()) return;
    old = found->second.browser;
    Log(LogLevel::kInfo, "page" + Id(browserId, found->second.epoch) + "closed");
    pages.erase(found);
  }
  old->base.release(&old->base);
}

bool Acknowledge(int browserId, ULONGLONG epoch, const std::string& status) {
  if (status != "ready" && status != "amll-ready" && status != "amll-error" && status != "failed") return false;
  std::lock_guard<std::mutex> lock(pageMutex);
  auto found = pages.find(browserId);
  if (found == pages.end() || found->second.epoch != epoch || !found->second.main) return false;
  auto& page = found->second;
  if (page.state != status || !page.lastAck || GetTickCount64() - page.lastAck >= 20000)
    Log(LogLevel::kInfo, "page" + Id(browserId, epoch) + status);
  page.state = status;
  if (status == "ready" || status == "amll-ready") ConfirmGlass();
  page.lastAck = status == "failed" ? 0 : GetTickCount64();
  return true;
}

void Start(const Config& config) {
  dark = ReadDark(config.theme_source);
  postTask = reinterpret_cast<PostTask>(GetProcAddress(GetModuleHandleW(L"libcef.dll"), "cef_post_task"));
  if (!postTask) {
    Log(LogLevel::kError, "CEF UI scheduler unavailable");
    return;
  }
  started = true;
  std::thread([] {
    auto stamp = ConfigStamp();
    bool activeGlass = false;
    for (;;) {
      const bool nextGlass = GlassActive();
      if (activeGlass != nextGlass) {
        activeGlass = nextGlass;
        changed = true;
      }
      const auto latest = ConfigStamp();
      if (stamp != latest) {
        stamp = latest;
        UpdateConfig(LoadConfig());
      }
      const auto current = GetRuntimeConfig();
      const bool next = ReadDark(current.theme_source);
      if (dark.exchange(next) != next) {
        Log(LogLevel::kInfo, "system theme changed to " + CurrentTheme());
        changed = true;
      }
      Schedule();
      Sleep(current.poll_ms);
    }
  }).detach();
}

void UpdateConfig(const Config& config) {
  SetRuntimeConfig(config);
  dark = ReadDark(config.theme_source);
  changed = true;
  Schedule();
}
bool IsDark() { return started ? dark.load() : ReadDark(GetRuntimeConfig().theme_source); }
std::string CurrentTheme() { return IsDark() ? "dark" : "light"; }
}
