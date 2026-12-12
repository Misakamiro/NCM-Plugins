#pragma once

namespace ncmt {

// Must be called very early (DllMain) in the browser process. It registers an
// Ldr DLL-load notification and patches cloudmusic.dll's libcef IAT as soon as
// that module loads, before the client can create its first browser.
void InstallIatHooksEarly();

bool InstallCefHooks();

}  // namespace ncmt
