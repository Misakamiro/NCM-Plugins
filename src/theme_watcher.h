#pragma once

#include "cef_common.h"
#include "config.h"

#include <string>

namespace ncmt {
namespace ThemeWatcher {

void Start(const Config& config);
void UpdateConfig(const Config& config);
bool IsDark();
std::string CurrentTheme();  // "dark" or "light"
void ObserveBrowser(cef_browser_t* browser, bool navigating);
void ForgetBrowser(cef_browser_t* browser);
bool Acknowledge(int browserId, unsigned long long generation, const std::string& status);

}  // namespace ThemeWatcher
}  // namespace ncmt
