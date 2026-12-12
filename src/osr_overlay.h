#pragma once
#include "cef_common.h"
#include <d3d11.h>
#include <dcomp.h>
#include <dxgi1_2.h>
#include <memory>
#include <wrl/client.h>

namespace ncmt {
class Surface {
  template<typename Interface> using Ptr = Microsoft::WRL::ComPtr<Interface>;
  struct Backdrop;
  std::unique_ptr<Backdrop> backdrop;
  Ptr<ID3D11Device> device;
  Ptr<ID3D11DeviceContext> context;
  Ptr<IDCompositionDevice> composition;
  Ptr<IDCompositionTarget> target;
  Ptr<IDCompositionVisual> visual;
  Ptr<IDXGISwapChain1> chain;
  Ptr<ID3D11Texture2D> frame;
  int width = 0, height = 0;
  std::vector<BYTE> popup;
  int popupWidth = 0, popupHeight = 0;
 public:
  Surface();
  ~Surface();
  POINT origin{};
  bool Create(HWND window);
  static bool ApplyBackdrop(HWND window);
  bool Paint(bool menu, const void* bytes, int columns, int rows);
  void HidePopup();
};
}
