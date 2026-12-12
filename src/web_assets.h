#pragma once

#include "config.h"

#include <string>

namespace ncmt {
namespace WebAssets {

std::string ConfigJson(const Config& config);

// Returns a self-contained script that injects the plugin page and receives the
// effective config. The actual UI is a plain JS/CSS pair under web/.
std::string BuildPluginUiScript(const Config& config, int port,
                                const std::string& token, int browserId,
                                unsigned long long generation);

}  // namespace WebAssets
}  // namespace ncmt
