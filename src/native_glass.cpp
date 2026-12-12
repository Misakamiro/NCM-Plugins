#include "native_glass.h"
#include "osr_overlay.h"
#include "config.h"
#include "log.h"
#include "string_util.h"
#include "include/capi/cef_render_handler_capi.h"
#include "include/capi/cef_drag_data_capi.h"
#include <commctrl.h>
#include <dwmapi.h>
#include <imm.h>
#include <windowsx.h>
#include <memory>

namespace ncmt {
namespace {
std::atomic<bool> allowed{false}, painted{false}, backdropReady{false}, confirmed{false};
bool presentationFailed = false;
ULONGLONG nextAlphaCheck = 0;
int lastAlphaState = -1;
HWND window = nullptr;
std::unique_ptr<Surface> surface;
cef_browser_host_t* host = nullptr;
int browserId = -1;
std::wstring marker;
cef_client_t* owner = nullptr;
decltype(cef_client_t::get_render_handler) previous = nullptr;
constexpr UINT_PTR kSubclass = 0x4e434d54;
struct WindowState {
  RECT bounds{}, client{}, monitor{}, work{};
  POINT origin{};
  UINT dpi = 96;
  bool maximized = false, suspended = false, awaitingFrame = false;

  bool Measure(HWND hwnd) {
    RECT next{};
    if (IsIconic(hwnd) || !GetClientRect(hwnd,&next) || next.right < 2 || next.bottom < 2) return false;
    MONITORINFO info{sizeof(info)};
    POINT point{};
    RECT outer{};
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&info) ||
        !ClientToScreen(hwnd,&point) || !GetWindowRect(hwnd,&outer)) return false;
    bounds = outer;
    client = next;
    origin = point;
    monitor = info.rcMonitor;
    work = info.rcWork;
    dpi = std::max(96u,GetDpiForWindow(hwnd));
    maximized = IsZoomed(hwnd) != FALSE;
    return true;
  }

  void RestorePosition(WINDOWPOS& position) const {
    if (!suspended || maximized || (position.flags & SWP_NOMOVE) || position.x || position.y ||
        IsRectEmpty(&bounds) || (!bounds.left && !bounds.top)) return;
    RECT saved = bounds;
    const auto display = MonitorFromRect(&saved,MONITOR_DEFAULTTONULL);
    MONITORINFO info{sizeof(info)};
    if (!display || !GetMonitorInfoW(display,&info) || !EqualRect(&info.rcMonitor,&monitor)) return;
    position.x = bounds.left;
    position.y = bounds.top;
  }
};
WindowState placement;
int Dip(int pixels) { return MulDiv(pixels,96,placement.dpi); }
int Pixel(int dip) { return MulDiv(dip,placement.dpi,96); }
cef_rect_t ScreenRect(const RECT& rect) {
  return {Dip(rect.left),Dip(rect.top),Dip(rect.right-rect.left),Dip(rect.bottom-rect.top)};
}

struct DragState {
  bool active = false;
  cef_mouse_event_t point{};
  cef_drag_operations_mask_t allowed = DRAG_OPERATION_NONE, effect = DRAG_OPERATION_NONE;
};
DragState drag;

void EndDrag(bool drop) {
  if (!drag.active) return;
  const auto ended = drag;
  drag = {};
  const auto effect = drop ? ended.effect : DRAG_OPERATION_NONE;
  if (effect != DRAG_OPERATION_NONE) host->drag_target_drop(host,&ended.point);
  else host->drag_target_drag_leave(host);
  host->drag_source_ended_at(host,ended.point.x,ended.point.y,effect);
  host->drag_source_system_drag_ended(host);
  if (GetCapture() == window) ReleaseCapture();
}

uint32_t Modifiers() {
  uint32_t flags = 0;
  if (GetKeyState(VK_SHIFT) < 0) flags |= EVENTFLAG_SHIFT_DOWN;
  if (GetKeyState(VK_CONTROL) < 0) flags |= EVENTFLAG_CONTROL_DOWN;
  if (GetKeyState(VK_MENU) < 0) flags |= EVENTFLAG_ALT_DOWN;
  if (GetKeyState(VK_LBUTTON) < 0) flags |= EVENTFLAG_LEFT_MOUSE_BUTTON;
  if (GetKeyState(VK_RBUTTON) < 0) flags |= EVENTFLAG_RIGHT_MOUSE_BUTTON;
  if (GetKeyState(VK_MBUTTON) < 0) flags |= EVENTFLAG_MIDDLE_MOUSE_BUTTON;
  return flags;
}

void Compose(HWND hwnd, DWORD kind) {
  HIMC input = ImmGetContext(hwnd);
  if (!input) return;
  const LONG size = ImmGetCompositionStringW(input, kind, nullptr, 0);
  if (size > 0) {
    std::wstring text(size / sizeof(wchar_t), L'\0');
    ImmGetCompositionStringW(input, kind, text.data(), size);
    cef_string_t value{reinterpret_cast<cef_char_t*>(text.data()),text.size(),nullptr};
    if (kind == GCS_RESULTSTR) host->ime_commit_text(host,&value,nullptr,0);
    else {
      const auto cursor = std::max<LONG>(0,ImmGetCompositionStringW(input,GCS_CURSORPOS,nullptr,0));
      cef_range_t selection{static_cast<int>(cursor),static_cast<int>(cursor)};
      host->ime_set_composition(host,&value,0,nullptr,nullptr,&selection);
    }
  }
  ImmReleaseContext(hwnd,input);
}

LRESULT CALLBACK Input(HWND hwnd, UINT message, WPARAM key, LPARAM param, UINT_PTR, DWORD_PTR) {
  if (message == WM_NCDESTROY) {
    CancelGlass();
    return DefSubclassProc(hwnd,message,key,param);
  }
  if (!host || !surface) return DefSubclassProc(hwnd,message,key,param);
  if (message == WM_WINDOWPOSCHANGING && param && !IsZoomed(hwnd))
    placement.RestorePosition(*reinterpret_cast<WINDOWPOS*>(param));
  if (message == WM_CAPTURECHANGED || message == WM_CANCELMODE || message == WM_KILLFOCUS ||
      (message == WM_KEYDOWN && key == VK_ESCAPE)) EndDrag(false);
  if (message == WM_SIZE || message == WM_MOVE || message == WM_SHOWWINDOW || message == WM_DPICHANGED || message == WM_DISPLAYCHANGE) {
    const bool hiding = (message == WM_SIZE && key == SIZE_MINIMIZED) || (message == WM_SHOWWINDOW && !key);
    if (hiding && !placement.suspended) {
      placement.suspended = true;
      EndDrag(false);
      host->was_hidden(host,1);
    }
    const auto result = DefSubclassProc(hwnd,message,key,param);
    if (hiding || window != hwnd || !host || !surface || IsIconic(hwnd)) return result;
    const bool restoring = placement.suspended;
    if (restoring && message != WM_SIZE && message != WM_SHOWWINDOW) return result;
    if (restoring && message == WM_SIZE && !IsWindowVisible(hwnd)) return result;
    if (!placement.Measure(hwnd)) return result;
    if (restoring) {
      placement.suspended = false;
      placement.awaitingFrame = painted.load();
      surface->HidePopup();
      host->was_hidden(host,0);
    }
    if (restoring || message != WM_SIZE) host->notify_screen_info_changed(host);
    if (restoring || message == WM_SIZE || message == WM_DPICHANGED) host->was_resized(host);
    if (restoring) host->invalidate(host,PET_VIEW);
    return result;
  }
  if (message == WM_DWMCOMPOSITIONCHANGED || message == WM_THEMECHANGED) {
    const auto result = DefSubclassProc(hwnd,message,key,param);
    if (surface && window == hwnd) {
      backdropReady = Surface::ApplyBackdrop(hwnd);
      InvalidateRect(hwnd,nullptr,FALSE);
      Log(LogLevel::kInfo,backdropReady ? "glass desktop backdrop restored" : "glass desktop backdrop unavailable");
    }
    return result;
  }
  if (message == WM_ERASEBKGND) return 1;
  if (message == WM_PAINT) {
    PAINTSTRUCT paint{};
    BeginPaint(hwnd,&paint);
    EndPaint(hwnd,&paint);
    return 0;
  }
  if (message == WM_SETFOCUS || message == WM_KILLFOCUS) host->set_focus(host,message == WM_SETFOCUS);
  if (message == WM_CAPTURECHANGED) host->send_capture_lost_event(host);
  if (message == WM_IME_COMPOSITION) {
    if (param & GCS_RESULTSTR) Compose(hwnd,GCS_RESULTSTR);
    if (param & GCS_COMPSTR) Compose(hwnd,GCS_COMPSTR);
    return 0;
  }
  if (message == WM_IME_ENDCOMPOSITION) host->ime_cancel_composition(host);
  if (message == WM_KEYDOWN || message == WM_KEYUP || message == WM_CHAR) {
    cef_key_event_t event{};
    event.type = message == WM_CHAR ? KEYEVENT_CHAR : message == WM_KEYDOWN ? KEYEVENT_RAWKEYDOWN : KEYEVENT_KEYUP;
    event.modifiers = Modifiers();
    event.windows_key_code = static_cast<int>(key);
    event.native_key_code = static_cast<int>(param);
    host->send_key_event(host,&event);
    return 0;
  }
  if ((message >= WM_MOUSEFIRST && message <= WM_MBUTTONDBLCLK) || message == WM_MOUSELEAVE ||
      message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL) {
    POINT point{GET_X_LPARAM(param),GET_Y_LPARAM(param)};
    const bool wheel = message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL;
    if (wheel) ScreenToClient(hwnd,&point);
    cef_mouse_event_t event{Dip(point.x),Dip(point.y),Modifiers()};
    if (drag.active && !wheel) {
      if (message != WM_MOUSELEAVE) drag.point = event;
      if (message == WM_MOUSELEAVE || !PtInRect(&placement.client,point)) EndDrag(false);
      else if (message == WM_LBUTTONUP) EndDrag(true);
      else if (message == WM_MOUSEMOVE && !(key & MK_LBUTTON)) EndDrag(false);
      else if (message == WM_MOUSEMOVE) host->drag_target_drag_over(host,&event,drag.allowed);
      return 0;
    }
    if (wheel) {
      int amount = GET_WHEEL_DELTA_WPARAM(key);
      host->send_mouse_wheel_event(host,&event,message == WM_MOUSEHWHEEL ? -amount : 0,message == WM_MOUSEWHEEL ? amount : 0);
    } else if (message == WM_MOUSEMOVE || message == WM_MOUSELEAVE) {
      if (message == WM_MOUSEMOVE) {
        TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};
        TrackMouseEvent(&track);
      }
      host->send_mouse_move_event(host,&event,message == WM_MOUSELEAVE);
    } else {
      const bool up = message == WM_LBUTTONUP || message == WM_RBUTTONUP || message == WM_MBUTTONUP;
      const bool twice = message == WM_LBUTTONDBLCLK || message == WM_RBUTTONDBLCLK || message == WM_MBUTTONDBLCLK;
      const auto button = message >= WM_MBUTTONDOWN ? MBT_MIDDLE : message >= WM_RBUTTONDOWN ? MBT_RIGHT : MBT_LEFT;
      if (!up) { SetFocus(hwnd); SetCapture(hwnd); }
      host->send_mouse_click_event(host,&event,button,up,twice ? 2 : 1);
      if (up && GetCapture() == hwnd) ReleaseCapture();
    }
    return 0;
  }
  return DefSubclassProc(hwnd,message,key,param);
}

bool MarkPending() {
  HANDLE file = CreateFileW(marker.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
  if (file == INVALID_HANDLE_VALUE) return false;
  CloseHandle(file);
  return true;
}

int AlphaState(const void* pixels, int width, int height) {
  const auto* data = static_cast<const BYTE*>(pixels);
  int translucent = 0, opaque = 0;
  for (int row = 1; row < 16; row += 2) {
    for (int column = 1; column < 16; column += 2) {
      const auto alpha = data[((row * height / 16) * width + column * width / 16) * 4 + 3];
      if (alpha == 255) ++opaque;
      else if (alpha) ++translucent;
    }
  }
  return translucent >= 4 ? 1 : opaque == 64 ? 2 : 0;
}

struct BrowserRelease {
  cef_browser_t* browser;
  ~BrowserRelease() { browser->base.release(&browser->base); }
};

struct Renderer {
  cef_render_handler_t handler{};
  std::atomic<int> refs{1};
  static Renderer* From(cef_base_ref_counted_t* base) { return reinterpret_cast<Renderer*>(base); }
  static void CEF_CALLBACK Add(cef_base_ref_counted_t* base) { ++From(base)->refs; }
  static int CEF_CALLBACK Release(cef_base_ref_counted_t* base) { return --From(base)->refs == 0; }
  static int CEF_CALLBACK One(cef_base_ref_counted_t* base) { return From(base)->refs == 1; }
  static int CEF_CALLBACK Any(cef_base_ref_counted_t* base) { return From(base)->refs > 0; }
  static int CEF_CALLBACK Root(cef_render_handler_t*,cef_browser_t* browser,cef_rect_t* rect) {
    BrowserRelease release{browser};
    if (IsRectEmpty(&placement.bounds)) return 0;
    *rect = ScreenRect(placement.bounds);
    return 1;
  }
  static void CEF_CALLBACK Bounds(cef_render_handler_t*,cef_browser_t* browser,cef_rect_t* rect) {
    BrowserRelease release{browser};
    if (!host && window) placement.Measure(window);
    *rect = {Dip(placement.origin.x),Dip(placement.origin.y),std::max(1,Dip(placement.client.right)),std::max(1,Dip(placement.client.bottom))};
  }
  static int CEF_CALLBACK Screen(cef_render_handler_t*,cef_browser_t* browser,int column,int row,int* left,int* top) {
    BrowserRelease release{browser};
    if (IsRectEmpty(&placement.client)) return 0;
    *left = placement.origin.x + Pixel(column);
    *top = placement.origin.y + Pixel(row);
    return 1;
  }
  static int CEF_CALLBACK Info(cef_render_handler_t*,cef_browser_t* browser,cef_screen_info_t* info) {
    BrowserRelease release{browser};
    if (IsRectEmpty(&placement.monitor)) return 0;
    info->device_scale_factor = placement.dpi/96.f;
    info->rect = ScreenRect(placement.monitor);
    info->available_rect = ScreenRect(placement.work);
    return 1;
  }
  static int CEF_CALLBACK StartDrag(cef_render_handler_t*,cef_browser_t* browser,cef_drag_data_t* data,
                                    cef_drag_operations_mask_t allowedOps,int,int) {
    BrowserRelease release{browser};
    if (!data) return 0;
    POINT point{};
    const bool valid = host && !drag.active && !placement.suspended && GetCapture()==window &&
      browser->get_identifier(browser)==browserId && GetKeyState(VK_LBUTTON)<0 && GetCursorPos(&point) &&
      ScreenToClient(window,&point) && PtInRect(&placement.client,point);
    auto* payload = valid ? data->clone(data) : nullptr;
    data->base.release(&data->base);
    if (!payload) return 0;
    payload->reset_file_contents(payload);
    drag = {true,{Dip(point.x),Dip(point.y),Modifiers()},allowedOps,DRAG_OPERATION_NONE};
    host->drag_target_drag_enter(host,payload,&drag.point,allowedOps);
    host->drag_target_drag_over(host,&drag.point,allowedOps);
    return 1;
  }
  static void CEF_CALLBACK DragCursor(cef_render_handler_t*,cef_browser_t* browser,cef_drag_operations_mask_t operation) {
    BrowserRelease release{browser};
    if (drag.active && browser->get_identifier(browser)==browserId) drag.effect = operation;
  }
  static void CEF_CALLBACK Show(cef_render_handler_t*,cef_browser_t* browser,int visible) {
    BrowserRelease release{browser};
    if (!visible && surface) surface->HidePopup();
  }
  static void CEF_CALLBACK Position(cef_render_handler_t*,cef_browser_t* browser,const cef_rect_t* rect) {
    BrowserRelease release{browser};
    if (surface) surface->origin = {Pixel(rect->x),Pixel(rect->y)};
  }
  static void CEF_CALLBACK Caret(cef_render_handler_t*,cef_browser_t* browser,const cef_range_t*,size_t count,const cef_rect_t* rects) {
    BrowserRelease release{browser};
    if (!count) return;
    HIMC input = ImmGetContext(window);
    if (!input) return;
    CANDIDATEFORM form{};
    form.dwStyle = CFS_CANDIDATEPOS;
    form.ptCurrentPos = {Pixel(rects[0].x),Pixel(rects[0].y + rects[0].height)};
    ImmSetCandidateWindow(input,&form);
    ImmReleaseContext(window,input);
  }
  static void CEF_CALLBACK Draw(cef_render_handler_t*,cef_browser_t* browser,cef_paint_element_type_t type,
                                size_t,const cef_rect_t*,const void* pixels,int width,int height) {
    BrowserRelease release{browser};
    if (!window || !surface || !pixels) return;
    if (!host) {
      browserId = browser->get_identifier(browser);
      host = browser->get_host(browser);
    }
    if (browserId != browser->get_identifier(browser)) return;
    if (painted && (placement.suspended || IsIconic(window))) return;
    if (placement.awaitingFrame) {
      if (type != PET_VIEW || abs(width-placement.client.right)>2 || abs(height-placement.client.bottom)>2) return;
      placement.awaitingFrame = false;
    }
    if (!surface->Paint(type == PET_POPUP,pixels,width,height)) {
      if (!presentationFailed) Log(LogLevel::kError,"glass presentation failed; retrying on next frame");
      presentationFailed = true;
      if (type == PET_VIEW) {
        painted = false;
        if (confirmed.exchange(false) && !MarkPending()) Log(LogLevel::kWarn,"glass recovery marker unavailable");
      }
      return;
    }
    if (type != PET_VIEW) return;
    presentationFailed = false;
    if (!painted.exchange(true)) {
      InvalidateRect(window,nullptr,FALSE);
      Log(LogLevel::kInfo,"glass frame presented " + std::to_string(width) + "x" + std::to_string(height));
    }
    const auto now = GetTickCount64();
    if (now >= nextAlphaCheck) {
      nextAlphaCheck = now + 1000;
      const int state = AlphaState(pixels,width,height);
      if (state != lastAlphaState) {
        lastAlphaState = state;
        Log(LogLevel::kInfo,std::string("glass sampled view alpha: ") +
            (state == 1 ? "translucent" : state == 2 ? "opaque" : "undetermined"));
      }
    }
  }
  Renderer() {
    handler.base = {sizeof(handler),Add,Release,One,Any};
    handler.get_root_screen_rect = Root;
    handler.get_view_rect = Bounds;
    handler.start_dragging = StartDrag;
    handler.update_drag_cursor = DragCursor;
    handler.get_screen_point = Screen;
    handler.get_screen_info = Info;
    handler.on_paint = Draw;
    handler.on_popup_show = Show;
    handler.on_popup_size = Position;
    handler.on_ime_composition_range_changed = Caret;
  }
};

cef_render_handler_t* CEF_CALLBACK GetRenderer(cef_client_t*) {
  static Renderer renderer;
  Renderer::Add(&renderer.handler.base);
  return &renderer.handler;
}
}

bool EnableGlassRendering() {
  const auto config = LoadConfig();
  if (!config.glass_enabled || config.probe_only) return false;
  marker = GetUserConfigPath() + L".glass-pending";
  if (FileExistsW(marker)) {
    auto safe = config;
    safe.glass_enabled = false;
    if (SaveUserConfig(safe)) DeleteFileW(marker.c_str());
    SetRuntimeConfig(safe);
    Log(LogLevel::kWarn,"glass startup was incomplete; disabled");
    return false;
  }
  DWORD transparency = 0, bytes = sizeof(transparency);
  RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
               L"EnableTransparency",RRF_RT_REG_DWORD,nullptr,&transparency,&bytes);
  allowed = transparency != 0;
  Log(LogLevel::kInfo, allowed ? "glass requested; awaiting main browser" : "glass unavailable: Windows transparency disabled");
  return allowed.load();
}

GlassRequest::GlassRequest(const cef_window_info_t* info, cef_client_t* client, const cef_string_t* url,
                           const cef_browser_settings_t* original) : window(info),settings(original) {
  if (!allowed || surface || !info || !client || !original || !info->parent_window || info->windowless_rendering_enabled) return;
  const auto address = ToLowerW(CefStringToWString(url));
  if (address.rfind(L"orpheus://native/start.html",0) != 0 && address.rfind(L"orpheus://orpheus/pub/app.html",0) != 0) return;
  auto root = GetAncestor(info->parent_window,GA_ROOT);
  wchar_t name[80]{};
  GetClassNameW(root,name,80);
  if (wcscmp(name,L"OrpheusBrowserHost") || GetWindowThreadProcessId(root,nullptr) != GetCurrentThreadId()) {
    Log(LogLevel::kWarn, "glass skipped: host=" + Utf16ToUtf8(name) +
        " same-thread=" + std::to_string(GetWindowThreadProcessId(root,nullptr) == GetCurrentThreadId()));
    return;
  }
  if (!MarkPending()) {
    Log(LogLevel::kWarn, "glass pending marker unavailable: " + std::to_string(GetLastError()));
    return;
  }
  auto candidate = std::make_unique<Surface>();
  if (!SetWindowSubclass(root,Input,kSubclass,0) || !candidate->Create(root)) {
    RemoveWindowSubclass(root,Input,kSubclass);
    DeleteFileW(marker.c_str());
    Log(LogLevel::kWarn,"glass unavailable; keeping native window");
    return;
  }
  surface = std::move(candidate);
  backdropReady = true;
  ncmt::window = root;
  placement.Measure(root);
  owner = client;
  owner->base.add_ref(&owner->base);
  previous = client->get_render_handler;
  client->get_render_handler = GetRenderer;
  view = *info;
  view.windowless_rendering_enabled = 1;
  view.shared_texture_enabled = 0;
  view.external_begin_frame_enabled = 0;
  view.parent_window = root;
  preferences = *original;
  preferences.background_color = 0;
  preferences.windowless_frame_rate = 60;
  settings = &preferences;
  window = &view;
  active = true;
  Log(LogLevel::kInfo, "glass main browser selected; host backdrop brush attached");
}

bool GlassActive() { return painted.load() && backdropReady.load(); }
void ConfirmGlass() {
  if (painted && !confirmed.exchange(true)) DeleteFileW(marker.c_str());
}
void CancelGlass() {
  drag = {};
  placement = {};
  if (owner) {
    if (owner->get_render_handler == GetRenderer) owner->get_render_handler = previous;
    owner->base.release(&owner->base);
    owner = nullptr;
  }
  if (window) RemoveWindowSubclass(window,Input,kSubclass);
  window = nullptr;
  surface.reset();
  if (host) host->base.release(&host->base);
  host = nullptr;
  browserId = -1;
  painted = false;
  backdropReady = false;
  confirmed = false;
  presentationFailed = false;
  nextAlphaCheck = 0;
  lastAlphaState = -1;
}
void CloseGlassBrowser(cef_browser_t* browser) {
  if (browser && browserId == browser->get_identifier(browser)) CancelGlass();
}
}
