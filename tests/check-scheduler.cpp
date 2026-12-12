#include "../src/theme_watcher.cpp"
#include <cassert>

static std::wstring address = L"orpheus://native/start.html?action=autorun";
static std::vector<std::string> scripts;
static cef_frame_t frame{};
static int frameRefs = 0;

namespace ncmt {
void Log(LogLevel, const std::string&) {}
void ConfirmGlass() {}
std::wstring TakeCefUserFree(cef_string_userfree_t) { return address; }
std::wstring ToLowerW(std::wstring text) { return text; }
bool ExecuteJavaScript(cef_frame_t*, const std::string& code, const wchar_t*) {
  scripts.push_back(code);
  return true;
}
Config GetRuntimeConfig() { return {}; }
Config LoadConfig() { return {}; }
void SetRuntimeConfig(const Config&) {}
bool GlassActive() { return false; }
std::wstring GetUserConfigPath() { return {}; }
std::string Utf16ToUtf8(const std::wstring&) { return {}; }
std::string ThemeBridge::BuildBridgeScript(const Config&, bool dark) { return dark ? "dark" : "light"; }
std::string WebAssets::BuildPluginUiScript(const Config&, int, const std::string&, int, unsigned long long) { return "plugins"; }
std::string WebAssets::ConfigJson(const Config&) { return {}; }
int SettingsServer::Port() { return 0; }
std::string SettingsServer::Token() { return {}; }
}

using namespace ncmt::ThemeWatcher;
static cef_task_t* retained = nullptr;
static bool accept = true;
static int browserRefs = 1;

static int CEF_CALLBACK Post(cef_thread_id_t thread, cef_task_t* task) {
  assert(thread == TID_UI && !retained);
  retained = task;
  task->base.add_ref(&task->base);
  if (accept) task->base.add_ref(&task->base);
  task->base.release(&task->base);
  return accept;
}

static void Drain() {
  auto* base = &retained->base;
  if (accept) {
    assert(!base->has_one_ref(base));
    retained->execute(retained);
    assert(!base->release(base));
  }
  assert(base->has_one_ref(base));
  assert(base->release(base));
  retained = nullptr;
}

int main() {
  cef_browser_t browser{};
  browser.get_identifier = [](cef_browser_t*) { return 12; };
  frame.is_valid = [](cef_frame_t*) { return 1; };
  frame.get_url = [](cef_frame_t*) -> cef_string_userfree_t { return nullptr; };
  frame.base.release = [](cef_base_ref_counted_t*) -> int { return --frameRefs == 0; };
  browser.get_main_frame = [](cef_browser_t*) { ++frameRefs; return &frame; };
  browser.base.add_ref = [](cef_base_ref_counted_t*) { ++browserRefs; };
  browser.base.release = [](cef_base_ref_counted_t*) -> int { return --browserRefs == 0; };
  postTask = Post;
  started = true;
  Schedule();
  assert(!retained && !pending);
  ObserveBrowser(&browser, false);
  Schedule();
  assert(retained && pending && browserRefs == 2);
  Drain();
  assert(!pending && browserRefs == 2 && frameRefs == 0 && scripts.empty());
  const auto startupEpoch = pages.at(12).epoch;
  assert(!Acknowledge(12, startupEpoch, "ready"));
  dark = true;
  changed = true;
  Schedule();
  Drain();
  assert(scripts.empty());
  address = L"orpheus://orpheus/pub/app.html?from=autorun#/home";
  Schedule();
  Drain();
  assert(scripts.size() == 2 && scripts[0] == "dark" && scripts[1] == "plugins");
  assert(Acknowledge(12, startupEpoch, "amll-ready"));
  Schedule();
  Drain();
  assert(scripts.size() == 2);
  dark = false;
  changed = true;
  Schedule();
  Drain();
  assert(scripts.size() == 3 && scripts.back().find("__ncmApplySystemTheme?.('light')") != std::string::npos);
  ObserveBrowser(&browser, true);
  assert(!Acknowledge(12, startupEpoch, "ready"));
  Drain();
  assert(scripts.size() == 5 && scripts[3] == "light" && scripts[4] == "plugins");
  assert(Acknowledge(12, pages.at(12).epoch, "ready"));
  assert(frameRefs == 0);
  puts("PASS autorun, delayed main frame, live theme sync, navigation and stale acknowledgements");
  accept = false;
  Schedule();
  assert(!pending && retained);
  Drain();
  accept = true;
  ObserveBrowser(&browser, true);
  ForgetBrowser(&browser);
  Drain();
  assert(!pending && browserRefs == 1 && pages.empty());
  puts("PASS CEF transfer, rejected post, coalescing and close before dispatch");
}
