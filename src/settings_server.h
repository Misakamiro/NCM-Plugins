#pragma once

#include <string>

namespace ncmt {
namespace SettingsServer {

// Starts a loopback-only settings endpoint. Safe to call more than once.
void Start();

bool Available();
int Port();
std::string Token();

}  // namespace SettingsServer
}  // namespace ncmt
