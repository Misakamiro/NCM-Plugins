#pragma once

#include "config.h"

#include <string>

namespace ncmt {
namespace ThemeBridge {

bool IsTargetResource(const std::wstring& url);
bool IsHtmlResource(const std::wstring& url);
bool IsBundleResource(const std::wstring& url);

std::string BuildInitialSnippet(const Config& config, bool dark);
std::string BuildBridgeScript(const Config& config, bool dark);
std::string BuildUiScript(const Config& config, int port,
                          const std::string& token, bool dark);

// Returns true when |body| was modified. |action| receives a short log tag.
bool ProcessResource(const std::wstring& url, const std::wstring& body,
                     const Config& config, bool dark, std::wstring* out,
                     std::string* action);

}  // namespace ThemeBridge
}  // namespace ncmt
