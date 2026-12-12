#pragma once
#include "cef_common.h"

namespace ncmt {
void CancelGlass();
struct GlassRequest {
  const cef_window_info_t* window;
  const cef_browser_settings_t* settings;
  cef_window_info_t view{};
  cef_browser_settings_t preferences{};
  bool active = false;
  GlassRequest(const cef_window_info_t* info, cef_client_t* client,
               const cef_string_t* url, const cef_browser_settings_t* original);

  template<typename Factory>
  auto Create(Factory create, const cef_window_info_t* info, cef_client_t* client,
              const cef_string_t* url, const cef_browser_settings_t* original,
              cef_dictionary_value_t* extra, cef_request_context_t* context) const {
    if (!active) return create(info, client, url, original, extra, context);
    cef_base_ref_counted_t* saved[] = {&client->base, extra ? &extra->base : nullptr,
                                      context ? &context->base : nullptr};
    for (auto* ref : saved) if (ref) ref->add_ref(ref);
    auto result = create(window, client, url, settings, extra, context);
    if (!result) {
      CancelGlass();
      return create(info, client, url, original, extra, context);
    }
    for (auto* ref : saved) if (ref) ref->release(ref);
    return result;
  }
};
bool EnableGlassRendering();
bool GlassActive();
void ConfirmGlass();
void CloseGlassBrowser(cef_browser_t* browser);
}
