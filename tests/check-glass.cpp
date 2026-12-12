#include "../src/native_glass.cpp"
#include <cstdio>

using namespace ncmt;
static int browserRefs = 0;

static bool CheckCallbacks() {
  cef_browser_t browser{};
  browser.base.release = [](cef_base_ref_counted_t*) -> int { return --browserRefs == 0; };
  auto* handler = GetRenderer(nullptr);
  if (!handler->get_root_screen_rect) {
    printf("Missing root screen rect callback\n");
    handler->base.release(&handler->base);
    return false;
  }
  cef_rect_t bounds{};
  cef_screen_info_t screen{};
  int left = 0, top = 0;
  for (int iteration = 0; iteration < 1000; ++iteration) {
    ++browserRefs;
    handler->get_view_rect(handler, &browser, &bounds);
    ++browserRefs;
    handler->get_root_screen_rect(handler, &browser, &bounds);
    ++browserRefs;
    handler->get_screen_point(handler, &browser, 0, 0, &left, &top);
    ++browserRefs;
    handler->get_screen_info(handler, &browser, &screen);
    ++browserRefs;
    handler->on_paint(handler, &browser, PET_VIEW, 0, nullptr, nullptr, 1, 1);
    ++browserRefs;
    handler->on_popup_show(handler, &browser, 0);
    ++browserRefs;
    handler->on_popup_size(handler, &browser, &bounds);
    ++browserRefs;
    handler->on_ime_composition_range_changed(handler, &browser, nullptr, 0, nullptr);
  }
  handler->base.release(&handler->base);
  printf("CEF render callbacks: outstanding browser references = %d\n", browserRefs);
  return browserRefs == 0;
}

static bool CheckCreation(bool active, bool failFirst, bool optional) {
  cef_client_t client{};
  cef_dictionary_value_t extra{};
  cef_request_context_t context{};
  cef_window_info_t info{};
  cef_browser_settings_t settings{};
  static std::map<cef_base_ref_counted_t*,int> refs;
  refs.clear();
  for (auto* ref : {&client.base, &extra.base, &context.base}) {
    refs[ref] = ref == &client.base || optional ? 1 : 0;
    ref->add_ref = [](cef_base_ref_counted_t* base) { ++refs[base]; };
    ref->release = [](cef_base_ref_counted_t* base) -> int { return --refs[base] == 0; };
  }
  GlassRequest request(&info, &client, nullptr, &settings);
  if (active) {
    request.active = true;
    request.window = &request.view;
    request.settings = &request.preferences;
  }
  int calls = 0;
  bool valid = true;
  auto create = [&](auto* view, auto* current, auto*, auto* prefs, auto* metadata, auto* profile) {
    ++calls;
    const bool offscreen = active && calls == 1;
    valid &= view == (offscreen ? &request.view : &info) && prefs == (offscreen ? &request.preferences : &settings);
    valid &= current == &client && metadata == (optional ? &extra : nullptr) && profile == (optional ? &context : nullptr);
    for (auto& entry : refs) {
      if (!optional && entry.first != &client.base) continue;
      valid &= entry.second > 0;
      entry.first->release(entry.first);
    }
    return !(failFirst && calls == 1);
  };
  auto result = request.Create(create, &info, &client, nullptr, &settings, optional ? &extra : nullptr, optional ? &context : nullptr);
  for (auto& entry : refs) valid &= entry.second == 0;
  return valid && calls == (active && failFirst ? 2 : 1) && result == (active || !failFirst);
}

static bool CheckDrag() {
  static std::string calls;
  cef_browser_host_t mock{};
  mock.drag_target_drop = [](cef_browser_host_t*,const cef_mouse_event_t*) { calls += "drop "; };
  mock.drag_target_drag_leave = [](cef_browser_host_t*) { calls += "leave "; };
  mock.drag_source_ended_at = [](cef_browser_host_t*,int,int,cef_drag_operations_mask_t effect) {
    calls += effect == DRAG_OPERATION_COPY ? "copy " : "cancel ";
  };
  mock.drag_source_system_drag_ended = [](cef_browser_host_t*) { calls += "end"; };
  host = &mock;
  bool valid = true;
  for (bool drop : {true,false}) {
    calls.clear();
    drag = {true,{22,33,0},DRAG_OPERATION_EVERY,DRAG_OPERATION_COPY};
    EndDrag(drop);
    EndDrag(false);
    valid &= !drag.active && calls == (drop ? "drop copy end" : "leave cancel end");
  }
  host = nullptr;
  printf("Internal drag drop/cancel ordered exactly once: %s\n",valid ? "PASS" : "FAIL");
  return valid;
}

static bool CheckRestore() {
  HWND fixture = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,L"STATIC",L"NCMT restore test",
      WS_POPUP | WS_MINIMIZEBOX | WS_MAXIMIZEBOX,142,108,412,286,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
  if (!fixture) return false;
  static int hiddenCount, shownCount, invalidations;
  cef_browser_host_t mock{};
  mock.was_hidden = [](cef_browser_host_t*,int hidden) { if (hidden) ++hiddenCount; else ++shownCount; };
  mock.notify_screen_info_changed = [](cef_browser_host_t*) {};
  mock.was_resized = [](cef_browser_host_t*) {};
  mock.invalidate = [](cef_browser_host_t*,cef_paint_element_type_t) { ++invalidations; };
  mock.set_focus = [](cef_browser_host_t*,int) {};
  mock.send_capture_lost_event = [](cef_browser_host_t*) {};
  mock.send_mouse_move_event = [](cef_browser_host_t*,const cef_mouse_event_t*,int) {};
  mock.send_key_event = [](cef_browser_host_t*,const cef_key_event_t*) {};
  mock.drag_target_drag_leave = [](cef_browser_host_t*) {};
  mock.drag_source_ended_at = [](cef_browser_host_t*,int,int,cef_drag_operations_mask_t) {};
  mock.drag_source_system_drag_ended = [](cef_browser_host_t*) {};
  cef_browser_t browser{};
  browser.base.release = [](cef_base_ref_counted_t*) -> int { return --browserRefs == 0; };
  browser.get_identifier = [](cef_browser_t*) { return 77; };
  surface = std::make_unique<Surface>();
  bool valid = surface->Create(fixture);
  ShowWindow(fixture,SW_SHOWNOACTIVATE);
  window = fixture;
  host = &mock;
  browserId = 77;
  valid &= placement.Measure(fixture) && SetWindowSubclass(fixture,Input,kSubclass,0);
  const std::vector<uint32_t> pixels(412*286,0xff505050u);
  if (valid) painted = valid = surface->Paint(false,pixels.data(),412,286);
  for (const UINT message : {WM_CAPTURECHANGED,WM_CANCELMODE,WM_KILLFOCUS,WM_KEYDOWN,WM_MOUSELEAVE}) {
    drag.active = true;
    SendMessageW(fixture,message,message == WM_KEYDOWN ? VK_ESCAPE : 0,0);
    valid &= !drag.active;
  }
  int restored = 0;
  for (int index=0; valid && index<20; ++index) {
    SetWindowPos(fixture,nullptr,124+index*6,98+index*4,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER);
    RECT before{}, after{};
    GetWindowRect(fixture,&before);
    drag.active = true;
    if (index%5 == 4) ShowWindow(fixture,SW_HIDE);
    else ShowWindow(fixture,SW_SHOWMINNOACTIVE);
    valid &= !drag.active && placement.suspended && EqualRect(&before,&placement.bounds);
    WINDOWPOS jump{fixture,nullptr,0,0,412,286,SWP_NOACTIVATE};
    placement.RestorePosition(jump);
    valid &= jump.x==before.left && jump.y==before.top;
    ShowWindow(fixture,SW_SHOWNOACTIVATE);
    GetWindowRect(fixture,&after);
    valid &= !placement.suspended && placement.awaitingFrame && EqualRect(&before,&after);
    ++browserRefs;
    Renderer::Draw(nullptr,&browser,PET_VIEW,0,nullptr,pixels.data(),1,1);
    valid &= placement.awaitingFrame;
    ++browserRefs;
    Renderer::Draw(nullptr,&browser,PET_VIEW,0,nullptr,pixels.data(),412,286);
    valid &= !placement.awaitingFrame && painted && !browserRefs;
    if (valid) ++restored;
  }
  valid &= hiddenCount == 20 && shownCount == 20 && invalidations == 20;
  placement.suspended = placement.maximized = true;
  WINDOWPOS maximize{fixture,nullptr,0,0,1000,800,0};
  placement.RestorePosition(maximize);
  valid &= !maximize.x && !maximize.y;
  for (UINT dpi : {96u,120u,144u,192u}) {
    placement.dpi = dpi;
    const auto rect = ScreenRect({-1920,0,0,1080});
    valid &= Pixel(rect.x)==-1920 && Pixel(rect.width)==1920 && Pixel(rect.height)==1080;
  }
  printf("Window restore: %d/20, hidden=%d, shown=%d, invalidate=%d; position, stale frames, drag, DPI: %s\n",
         restored,hiddenCount,shownCount,invalidations,valid ? "PASS" : "FAIL");
  host = nullptr;
  CancelGlass();
  DestroyWindow(fixture);
  return valid;
}

static bool CheckComposition() {
  HWND fixture = CreateWindowExW(0, L"STATIC", L"NCMT surface test", WS_POPUP,
      0, 0, 1057, 752, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
  if (!fixture) return false;
  const LONG_PTR initialStyle = GetWindowLongPtrW(fixture,GWL_EXSTYLE);
  bool result = false;
  {
    Surface composition;
    std::vector<uint32_t> pixels(1057 * 752, 0x80604020u);
    result = composition.Create(fixture);
    result = result && composition.Paint(false, pixels.data(), 1057, 752);
    if (result) {
      const BOOL none = FALSE;
      result = SUCCEEDED(DwmSetWindowAttribute(fixture,DWMWA_USE_HOSTBACKDROPBRUSH,&none,sizeof(none))) &&
          Surface::ApplyBackdrop(fixture);
    }
    if (result) {
      composition.origin = {-4, 740};
      result = composition.Paint(true, pixels.data(), 22, 25);
      composition.HidePopup();
      result = result && composition.Paint(false, pixels.data(), 813, 611) &&
          composition.Paint(false, pixels.data(), 1057, 752);
    }
  }
  result = result && initialStyle == GetWindowLongPtrW(fixture,GWL_EXSTYLE);
  printf("Hidden surface: attach, reapply, resize/popup, original style=%s\n",result ? "PASS" : "FAIL");
  DestroyWindow(fixture);
  return result;
}

static void FlushFrames() {
  auto deadline = GetTickCount64() + 500;
  while (GetTickCount64() < deadline) {
    MSG message{};
    while (PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&message);
    DwmFlush();
    Sleep(10);
  }
}

static LRESULT CALLBACK FixtureProc(HWND fixture, UINT message, WPARAM key, LPARAM param) {
  if (message != WM_PAINT) return DefWindowProcW(fixture,message,key,param);
  PAINTSTRUCT paint{};
  const auto context = BeginPaint(fixture,&paint);
  const auto color = static_cast<COLORREF>(GetWindowLongPtrW(fixture,GWLP_USERDATA));
  if (color == CLR_INVALID) {
    RECT bounds{};
    GetClientRect(fixture,&bounds);
    for (int left = 0; left < bounds.right; left += 6)
      PatBlt(context,left,0,6,bounds.bottom,left % 12 ? WHITENESS : BLACKNESS);
  } else {
    const auto brush = CreateSolidBrush(color);
    FillRect(context,&paint.rcPaint,brush);
    DeleteObject(brush);
  }
  EndPaint(fixture,&paint);
  return 0;
}

static bool CheckLiveBackdrop() {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  const auto instance = GetModuleHandleW(nullptr);
  WNDCLASSW fixtureClass{};
  fixtureClass.hInstance = instance;
  fixtureClass.lpszClassName = L"NCMTBackdropFixture";
  fixtureClass.lpfnWndProc = FixtureProc;
  if (!RegisterClassW(&fixtureClass)) return false;
  const HWND rear = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST,fixtureClass.lpszClassName,L"NCMT color control",
      WS_POPUP,40,40,500,360,nullptr,nullptr,instance,nullptr);
  const HWND front = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST,fixtureClass.lpszClassName,L"NCMT live glass test",
      WS_OVERLAPPEDWINDOW,90,80,400,260,rear,nullptr,instance,nullptr);
  bool result = false;
  if (rear && front) {
    Surface composition;
    RECT area{};
    GetClientRect(front,&area);
    const int width = area.right, height = area.bottom;
    std::vector<uint32_t> pixels(width * height,0x31050606u);
    for (int row = 0; row < height; ++row)
      std::fill_n(pixels.begin() + row * width + width * 2 / 3, width / 3,0xff505050u);
    const bool created = composition.Create(front);
    if (!created) puts("Live glass creation failed");
    ShowWindow(rear,SW_SHOWNOACTIVATE);
    ShowWindow(front,SW_SHOWNOACTIVATE);
    if (created && composition.Paint(false,pixels.data(),width,height)) {
      InvalidateRect(front,nullptr,TRUE);
      POINT glass{width/3,height/2}, control{width*5/6,height/2};
      ClientToScreen(front,&glass);
      ClientToScreen(front,&control);
      auto sample = [&](COLORREF color, COLORREF& tinted, COLORREF& solid) {
        SetWindowLongPtrW(rear,GWLP_USERDATA,color);
        RedrawWindow(rear,nullptr,nullptr,RDW_INVALIDATE | RDW_UPDATENOW);
        FlushFrames();
        const POINT reference{66,180};
        HWND below = GetWindow(front,GW_HWNDNEXT);
        while (below && !IsWindowVisible(below)) below = GetWindow(below,GW_HWNDNEXT);
        if (WindowFromPoint(glass) != front || WindowFromPoint(control) != front ||
            WindowFromPoint(reference) != rear || below != rear) {
          printf("Visible: glass=%d control=%d reference=%d adjacent=%d\n",WindowFromPoint(glass)==front,
              WindowFromPoint(control)==front,WindowFromPoint(reference)==rear,below==rear);
          return false;
        }
        const POINT second{glass.x+6,glass.y}, other{reference.x+6,reference.y};
        if (WindowFromPoint(second) != front || WindowFromPoint(other) != rear) return false;
        const auto display = GetDC(nullptr);
        const auto observed = GetPixel(display,reference.x,reference.y);
        tinted = GetPixel(display,glass.x,glass.y);
        solid = GetPixel(display,control.x,control.y);
        const auto neighbor = GetPixel(display,second.x,second.y);
        const auto stripe = GetPixel(display,other.x,other.y);
        ReleaseDC(nullptr,display);
        if (color == CLR_INVALID) {
          const int input = std::abs(int(GetGValue(observed))-GetGValue(stripe));
          const int output = std::abs(int(GetGValue(tinted))-GetGValue(neighbor));
          printf("Six-pixel stripes: rear contrast=%d, through glass=%d (%06lx/%06lx)\n",input,output,tinted,neighbor);
          return input > 240 && output < 40 && GetGValue(tinted)>50 && GetGValue(tinted)<200;
        }
        return observed == color && tinted != CLR_INVALID && solid != CLR_INVALID;
      };
      FlushFrames();
      COLORREF red{}, blue{}, repeated{}, solid{}, after{}, last{}, blurred{}, fixed{};
      if (sample(RGB(255,0,0),red,solid) && sample(RGB(0,0,255),blue,after) && sample(RGB(255,0,0),repeated,last)) {
        printf("Live glass: active=%d red/blue/red=%06lx/%06lx/%06lx, solid=%06lx/%06lx/%06lx (BGR)\n",
            GetForegroundWindow()==front,red,blue,repeated,solid,after,last);
        result = GetRValue(red) > GetRValue(blue)+8 && GetBValue(blue) > GetBValue(red)+8 &&
            GetRValue(repeated) > GetRValue(blue)+8 && GetBValue(blue) > GetBValue(repeated)+8 &&
            solid == after && solid == last && std::abs(int(GetGValue(solid))-80) < 6 &&
            sample(CLR_INVALID,blurred,fixed) && fixed == solid;
      } else puts("Live glass: test windows obscured or sampling unavailable");
    }
  }
  if (front) DestroyWindow(front);
  if (rear) DestroyWindow(rear);
  UnregisterClassW(fixtureClass.lpszClassName,instance);
  return result;
}

int main(int argc, char** argv) {
  const bool clean = CheckCallbacks();
  const uint32_t samples[] = {0,0xbf604020u,0xff604020u};
  for (int index = 0; index < 3; ++index) if (AlphaState(&samples[index],1,1) != index) return 4;
  puts("View alpha: transparent, translucent, opaque PASS");
  for (bool active : {false, true}) for (bool fail : {false, true}) for (bool optional : {false, true})
    if (!CheckCreation(active, fail, optional)) return 3;
  puts("CEF creation: retained arguments and native fallback PASS");
  if (!CheckDrag()) return 6;
  if (argc == 2 && std::string(argv[1]) == "--surface" && !CheckComposition()) return 2;
  if (argc == 2 && std::string(argv[1]) == "--live" && !CheckRestore()) return 7;
  if (argc == 2 && std::string(argv[1]) == "--live" && !CheckLiveBackdrop()) return 5;
  return clean ? 0 : 1;
}
