#include "web_assets.h"
#include "log.h"
#include "native_glass.h"
#include <windows.h>

extern "C" IMAGE_DOS_HEADER __ImageBase;
namespace ncmt::WebAssets {
static std::string Resource(int number) {
  auto module = reinterpret_cast<HMODULE>(&__ImageBase);
  auto info = FindResourceW(module, MAKEINTRESOURCEW(number), RT_RCDATA);
  if (!info) return {};
  auto* bytes = static_cast<const char*>(LockResource(LoadResource(module, info)));
  return bytes ? std::string(bytes, SizeofResource(module, info)) : std::string();
}

std::string ConfigJson(const Config& config) {
  const auto flag = [](bool value) { return value ? "true" : "false"; };
  return std::string("{enabled:") + flag(config.enabled) + ",respect:" + flag(config.respect_custom_themes) +
      ",source:'" + (config.theme_source == L"system" ? "system" : "apps") + "',amll:" + flag(config.amll_enabled) +
      ",glass:" + flag(config.glass_enabled) + ",glassOpacity:" + std::to_string(config.glass_opacity) +
      ",glassActive:" + flag(GlassActive()) + ",startup:" + flag(config.startup_apply) + "}";
}

std::string BuildPluginUiScript(const Config& config, int port, const std::string& token,
                                int browserId, unsigned long long generation) {
  static const auto ui = Resource(101);
  static const auto amll = Resource(102);
  if (!port || token.empty() || ui.empty() || amll.empty()) {
    Log(LogLevel::kError, "Missing embedded plugin resources or loopback service");
    return {};
  }
  return "(()=>{if(location.protocol!=='orpheus:'||location.hostname!=='orpheus'||location.pathname!=='/pub/app.html')return;"
         "const context={port:" + std::to_string(port) + ",token:'" + token + "',browser:" + std::to_string(browserId) +
         ",epoch:" + std::to_string(generation) + ",config:" + ConfigJson(config) + "};\n" + ui +
         "\nasync function runAMLL(plugin,betterncm,legacyNativeCmder,channel,fetch,findStore){\n" +
         (config.amll_enabled ? amll : std::string()) + "\n}\n})();";
}
}
