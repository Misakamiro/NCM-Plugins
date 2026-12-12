#include "osr_overlay.h"
#include "log.h"
#include <dwmapi.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <windows.ui.composition.interop.h>
#include <DispatcherQueue.h>

#pragma comment(lib, "windowsapp.lib")
#pragma comment(lib, "CoreMessaging.lib")

namespace ncmt {
namespace compositionUI = winrt::Windows::UI::Composition;
namespace dispatch = winrt::Windows::System;

struct Surface::Backdrop {
  HRESULT apartment = RoInitialize(RO_INIT_SINGLETHREADED);
  dispatch::DispatcherQueueController controller{nullptr};
  compositionUI::Compositor compositor{nullptr};
  compositionUI::Desktop::DesktopWindowTarget target{nullptr};
  HWND window = nullptr;

  bool Attach(HWND hwnd) {
    if (apartment == RPC_E_CHANGED_MODE) apartment = RoInitialize(RO_INIT_MULTITHREADED);
    winrt::check_hresult(apartment);
    if (!dispatch::DispatcherQueue::GetForCurrentThread()) {
      DispatcherQueueOptions options{sizeof(DispatcherQueueOptions),DQTYPE_THREAD_CURRENT,DQTAT_COM_NONE};
      winrt::check_hresult(CreateDispatcherQueueController(options,
          reinterpret_cast<ABI::Windows::System::IDispatcherQueueController**>(winrt::put_abi(controller))));
    }
    if (!ApplyBackdrop(hwnd)) return false;
    window = hwnd;
    compositor = compositionUI::Compositor();
    auto desktop = compositor.as<ABI::Windows::UI::Composition::Desktop::ICompositorDesktopInterop>();
    winrt::check_hresult(desktop->CreateDesktopWindowTarget(hwnd,FALSE,
        reinterpret_cast<ABI::Windows::UI::Composition::Desktop::IDesktopWindowTarget**>(winrt::put_abi(target))));
    auto background = compositor.CreateSpriteVisual();
    background.RelativeSizeAdjustment({1.f,1.f});
    background.Brush(compositor.CreateHostBackdropBrush());
    target.Root(background);
    return true;
  }

  ~Backdrop() {
    if (window && IsWindow(window)) {
      const BOOL disabled = FALSE;
      DwmSetWindowAttribute(window,DWMWA_USE_HOSTBACKDROPBRUSH,&disabled,sizeof(disabled));
    }
    try { if (target) target.Close(); } catch (const winrt::hresult_error&) {}
    target = nullptr;
    try { if (compositor) compositor.Close(); } catch (const winrt::hresult_error&) {}
    compositor = nullptr;
    try { if (controller) controller.ShutdownQueueAsync(); } catch (const winrt::hresult_error&) {}
    controller = nullptr;
    if (SUCCEEDED(apartment)) RoUninitialize();
  }
};

Surface::Surface() = default;
Surface::~Surface() = default;

bool Surface::Create(HWND window) {
  if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
      D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
      &device, nullptr, &context))) return false;
  Ptr<IDXGIDevice> dxgi;
  Ptr<IDXGIAdapter> adapter;
  Ptr<IDXGIFactory2> factory;
  if (FAILED(device.As(&dxgi)) || FAILED(dxgi->GetAdapter(&adapter)) ||
      FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) return false;
  DXGI_SWAP_CHAIN_DESC1 desc{};
  desc.Width = desc.Height = 1;
  desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  desc.BufferCount = 2;
  desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
  desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
  backdrop = std::make_unique<Backdrop>();
  try {
    if (!backdrop->Attach(window)) return false;
  } catch (const winrt::hresult_error& error) {
    Log(LogLevel::kWarn,"glass host backdrop creation failed: HRESULT=" + std::to_string(error.code().value));
    return false;
  }
  if (FAILED(factory->CreateSwapChainForComposition(device.Get(), &desc, nullptr, &chain)) ||
      FAILED(DCompositionCreateDevice(dxgi.Get(), IID_PPV_ARGS(&composition))) ||
      FAILED(composition->CreateTargetForHwnd(window, TRUE, &target)) ||
      FAILED(composition->CreateVisual(&visual)) || FAILED(visual->SetContent(chain.Get())) ||
      FAILED(target->SetRoot(visual.Get())) || FAILED(composition->Commit())) return false;
  return true;
}

bool Surface::ApplyBackdrop(HWND window) {
  const BOOL enabled = TRUE;
  return SUCCEEDED(DwmSetWindowAttribute(window,DWMWA_USE_HOSTBACKDROPBRUSH,&enabled,sizeof(enabled)));
}

bool Surface::Paint(bool menu, const void* bytes, int columns, int rows) {
  if (bytes && (columns < 1 || rows < 1 || columns > 16384 || rows > 16384)) return false;
  if (menu && bytes) {
    const auto* data = static_cast<const BYTE*>(bytes);
    popup.assign(data, data + static_cast<size_t>(columns) * rows * 4);
    popupWidth = columns;
    popupHeight = rows;
  } else if (bytes) {
    if (width != columns || height != rows) {
      D3D11_TEXTURE2D_DESC desc{};
      desc.Width = columns;
      desc.Height = rows;
      desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
      desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
      Ptr<ID3D11Texture2D> next;
      if (FAILED(device->CreateTexture2D(&desc, nullptr, &next)) ||
          FAILED(chain->ResizeBuffers(0, columns, rows, DXGI_FORMAT_UNKNOWN, 0))) return false;
      frame.Swap(next);
      width = columns;
      height = rows;
    }
    context->UpdateSubresource(frame.Get(), 0, nullptr, bytes, width * 4, 0);
  }
  if (!frame) return true;
  Ptr<ID3D11Texture2D> back;
  if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(&back)))) return false;
  context->CopyResource(back.Get(), frame.Get());
  if (!popup.empty()) {
    const int left = std::max<int>(0, origin.x), top = std::max<int>(0, origin.y);
    const int right = std::min<int>(width, origin.x + popupWidth), bottom = std::min<int>(height, origin.y + popupHeight);
    if (left < right && top < bottom) {
      const D3D11_BOX box{UINT(left),UINT(top),0,UINT(right),UINT(bottom),1};
      const auto offset = ((top - origin.y)*popupWidth + left - origin.x)*4;
      context->UpdateSubresource(back.Get(), 0, &box, popup.data()+offset, popupWidth*4, 0);
    }
  }
  return SUCCEEDED(chain->Present(0, 0));
}

void Surface::HidePopup() {
  popup.clear();
  Paint(false, nullptr, 0, 0);
}
}
