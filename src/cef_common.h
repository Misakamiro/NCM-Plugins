// Common CEF 91 C-API includes and aliases for the slim theme follower.
//
// This project intentionally uses only the C API structs from the archived
// BetterNCM CEF 91 headers. No libcef import library is linked: every function
// we call goes through a Detours trampoline or a CEF vtable pointer, so the
// proxy DLL does not create an import dependency on libcef.dll.
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// The CEF headers carry their own extern "C" guards and the string header also
// pulls in the header-only C++ CefString wrappers, so do not wrap them in an
// outer extern "C" block.
#include "include/capi/cef_base_capi.h"
#include "include/capi/cef_browser_capi.h"
#include "include/capi/cef_callback_capi.h"
#include "include/capi/cef_client_capi.h"
#include "include/capi/cef_frame_capi.h"
#include "include/capi/cef_load_handler_capi.h"
#include "include/capi/cef_request_capi.h"
#include "include/capi/cef_resource_handler_capi.h"
#include "include/capi/cef_response_capi.h"
#include "include/capi/cef_scheme_capi.h"
#include "include/capi/cef_task_capi.h"
#include "include/internal/cef_string.h"

namespace ncmt {

using PFN_FreeCefString = void(CEF_CALLBACK*)(cef_string_userfree_t);

extern PFN_FreeCefString g_freeCefUserFree;

}  // namespace ncmt
