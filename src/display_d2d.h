#pragma once
// Experimental ILP2 GPU compositor. All calls are owned by the existing
// window/UI thread. No REAPER API or audio-thread calls occur here.
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <map>
#include <array>
#include <cstdint>

namespace NuageGPU {
using Microsoft::WRL::ComPtr;
inline D2D1_COLOR_F color(COLORREF c){
  return D2D1::ColorF(GetRValue(c)/255.f,GetGValue(c)/255.f,GetBValue(c)/255.f);
}
inline D2D1_RECT_F bounds(int x,int y,int w,int h){
  return D2D1::RectF(float(x),float(y),float(x+w),float(y+h));
}
inline HBITMAP createFrame(HDC dc,int w,int h,void** bits){
  *bits=nullptr;
  BITMAPINFO info{};
  info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
  info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;
  info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
  info.bmiHeader.biCompression=BI_RGB;
  return CreateDIBSection(dc,&info,DIB_RGB_COLORS,bits,nullptr,0);
}
class Renderer {
  ComPtr<ID2D1Factory> factory;
  ComPtr<IDWriteFactory> write;
  ComPtr<ID2D1HwndRenderTarget> target;
  ComPtr<ID2D1Bitmap> frame,ramp;
  ComPtr<ID2D1SolidColorBrush> brush;
  std::map<int,ComPtr<IDWriteTextFormat>> formats;
  unsigned long long rampRevision=~0ULL;
  int width=0,height=0;
  HWND window=nullptr;
  bool uploaded=false;
  static D2D1_PIXEL_FORMAT pixelFormat(){
    return D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE);
  }
  IDWriteTextFormat* format(int size){
    auto it=formats.find(size);if(it!=formats.end())return it->second.Get();
    ComPtr<IDWriteTextFormat> f;
    if(!write||FAILED(write->CreateTextFormat(L"Segoe UI",nullptr,DWRITE_FONT_WEIGHT_NORMAL,
          DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,float(size),L"en-us",f.GetAddressOf())))return nullptr;
    f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    auto* out=f.Get();formats.emplace(size,std::move(f));return out;
  }
public:
  void reset(){
    brush.Reset();ramp.Reset();frame.Reset();target.Reset();
    formats.clear();write.Reset();factory.Reset();
    width=height=0;window=nullptr;uploaded=false;rampRevision=~0ULL;
  }
  bool prepare(HWND hwnd,int w,int h){
    if(target&&window==hwnd&&width==w&&height==h)return true;
    reset();
    if(w<1||h<1)return false;
    if(FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.GetAddressOf())))return false;
    if(FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(write.GetAddressOf())))){reset();return false;}
    const auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_HARDWARE,pixelFormat(),96.f,96.f);
    // Do not wait for a vblank on REAPER's UI thread.
    const auto hwndProps=D2D1::HwndRenderTargetProperties(hwnd,D2D1::SizeU(UINT32(w),UINT32(h)),
        D2D1_PRESENT_OPTIONS_IMMEDIATELY);
    if(FAILED(factory->CreateHwndRenderTarget(props,hwndProps,target.GetAddressOf()))||
       FAILED(target->CreateBitmap(D2D1::SizeU(UINT32(w),UINT32(h)),
         D2D1::BitmapProperties(pixelFormat(),96.f,96.f),frame.GetAddressOf()))||
       FAILED(target->CreateSolidColorBrush(D2D1::ColorF(0.f,0.f,0.f),brush.GetAddressOf()))){
      reset();return false;
    }
    target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    window=hwnd;width=w;height=h;
    return true;
  }
  bool upload(const void* bits,RECT dirty){
    if(!target||!frame||!bits)return false;
    if(!uploaded)dirty={0,0,width,height};
    dirty.left=std::clamp(dirty.left,0L,LONG(width));
    dirty.right=std::clamp(dirty.right,0L,LONG(width));
    dirty.top=std::clamp(dirty.top,0L,LONG(height));
    dirty.bottom=std::clamp(dirty.bottom,0L,LONG(height));
    if(dirty.right<=dirty.left||dirty.bottom<=dirty.top)return uploaded;
    // Flush batched GDI writes before accessing CreateDIBSection memory.
    if(!GdiFlush())return false;
    const auto area=D2D1::RectU(UINT32(dirty.left),UINT32(dirty.top),UINT32(dirty.right),UINT32(dirty.bottom));
    auto* p=static_cast<const unsigned char*>(bits)+(size_t(dirty.top)*width+dirty.left)*4;
    if(FAILED(frame->CopyFromMemory(&area,p,UINT32(width)*4)))return false;
    uploaded=true;return true;
  }
  bool setRamp(const std::array<DWORD,256>& pixels,unsigned long long revision){
    if(ramp&&rampRevision==revision)return true;
    ramp.Reset();
    if(!target||FAILED(target->CreateBitmap(D2D1::SizeU(1,256),pixels.data(),4,
          D2D1::BitmapProperties(pixelFormat(),96.f,96.f),ramp.GetAddressOf())))return false;
    rampRevision=revision;return true;
  }
  void fill(int x,int y,int w,int h,COLORREF c){
    if(w<1||h<1)return;
    brush->SetColor(color(c));target->FillRectangle(bounds(x,y,w,h),brush.Get());
  }
  void peak(int x,int bottom,int w,int fullH,int h){
    if(w<1||h<1||fullH<1)return;
    const float start=256.f*(1.f-float(h)/float(fullH));
    target->DrawBitmap(ramp.Get(),bounds(x,bottom-h,w,h),1.f,D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR,
      D2D1::RectF(0.f,start,1.f,256.f));
  }
  void text(const wchar_t* s,UINT32 n,int x,int y,int w,int h,int size,COLORREF c){
    if(w<1||h<1)return;
    auto* f=format(size);if(!f)return;
    brush->SetColor(color(c));target->DrawText(s,n,f,bounds(x,y,w,h),brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
  }
  void clip(int x,int y,int w,int h){target->PushAxisAlignedClip(bounds(x,y,w,h),D2D1_ANTIALIAS_MODE_ALIASED);}
  void unclip(){target->PopAxisAlignedClip();}
  template<class Overlay> bool present(Overlay draw){
    if(!target||!uploaded||!ramp)return false;
    target->BeginDraw();
    target->SetTransform(D2D1::Matrix3x2F::Identity());
    target->DrawBitmap(frame.Get(),bounds(0,0,width,height),1.f,D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    draw(*this);
    const HRESULT hr=target->EndDraw();
    return SUCCEEDED(hr);
  }
};
} // namespace NuageGPU
