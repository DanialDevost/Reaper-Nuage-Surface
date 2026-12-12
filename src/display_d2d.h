#pragma once
// Experimental ILP2 GPU compositor. All calls are owned by the existing
// window/UI thread. No REAPER API or audio-thread calls occur here.
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <map>
#include <array>
#include <cstdint>
#include <vector>
#include <algorithm>
#include <utility>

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
  // Device-independent paths are recorded on full rack paints only.
  struct Curve {
    ComPtr<ID2D1PathGeometry> stroke,area;
    D2D1_RECT_F clip{};
    COLORREF ink=0,fill=0;
    float weight=1.f;
  };
  std::vector<Curve> curves;
  ComPtr<ID2D1PathGeometry> makePath(const std::vector<D2D1_POINT_2F>& points,bool closed){
    ComPtr<ID2D1PathGeometry> geometry;
    if(!factory||points.size()<2||FAILED(factory->CreatePathGeometry(geometry.GetAddressOf())))return {};
    ComPtr<ID2D1GeometrySink> sink;
    if(FAILED(geometry->Open(sink.GetAddressOf())))return {};
    sink->SetFillMode(D2D1_FILL_MODE_ALTERNATE);
    sink->BeginFigure(points[0],closed?D2D1_FIGURE_BEGIN_FILLED:D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddLines(points.data()+1,UINT32(points.size()-1));
    sink->EndFigure(closed?D2D1_FIGURE_END_CLOSED:D2D1_FIGURE_END_OPEN);
    if(FAILED(sink->Close()))return {};
    return geometry;
  }
  unsigned long long rampRevision=~0ULL;
  int width=0,height=0;
  HWND window=nullptr;
  bool uploaded=false;
  static D2D1_PIXEL_FORMAT pixelFormat(){
    return D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE);
  }
  IDWriteTextFormat* format(int size,bool bold){
    const int key=size*2+(bold?1:0);
    auto it=formats.find(key);if(it!=formats.end())return it->second.Get();
    ComPtr<IDWriteTextFormat> f;
    if(!write||FAILED(write->CreateTextFormat(L"Segoe UI",nullptr,bold?DWRITE_FONT_WEIGHT_BOLD:DWRITE_FONT_WEIGHT_NORMAL,
          DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,float(size),L"en-us",f.GetAddressOf())))return nullptr;
    f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    auto* out=f.Get();formats.emplace(key,std::move(f));return out;
  }
public:
  void reset(){
    brush.Reset();ramp.Reset();frame.Reset();target.Reset();
    curves.clear();formats.clear();write.Reset();factory.Reset();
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
  void text(const wchar_t* s,UINT32 n,int x,int y,int w,int h,int size,COLORREF c,bool bold=false){
    if(w<1||h<1)return;
    auto* f=format(size,bold);if(!f)return;
    brush->SetColor(color(c));target->DrawText(s,n,f,bounds(x,y,w,h),brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
  }
  void clip(int x,int y,int w,int h){target->PushAxisAlignedClip(bounds(x,y,w,h),D2D1_ANTIALIAS_MODE_ALIASED);}
  void unclip(){target->PopAxisAlignedClip();}
  void clearCurves(){curves.clear();}
  bool addCurve(const std::vector<D2D1_POINT_2F>& points,D2D1_RECT_F clip,
                COLORREF ink,float weight,bool filled=false,COLORREF fillColor=0,float baseline=0.f){
    if(points.size()<2)return false;
    Curve c;
    c.stroke=makePath(points,false);
    if(!c.stroke)return false;
    if(filled){
      auto polygon=points;
      polygon.push_back(D2D1::Point2F(points.back().x,baseline));
      polygon.push_back(D2D1::Point2F(points.front().x,baseline));
      c.area=makePath(polygon,true);
      if(!c.area)return false;
    }
    c.clip=clip;c.ink=ink;c.fill=fillColor;c.weight=weight;
    curves.push_back(std::move(c));return true;
  }
  void drawCurves(){
    target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    for(const auto& c:curves){
      target->PushAxisAlignedClip(c.clip,D2D1_ANTIALIAS_MODE_ALIASED);
      if(c.area){brush->SetColor(color(c.fill));target->FillGeometry(c.area.Get(),brush.Get());}
      brush->SetColor(color(c.ink));
      target->DrawGeometry(c.stroke.Get(),brush.Get(),c.weight);
      target->PopAxisAlignedClip();
    }
    target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
  }
  template<class Overlay> bool present(Overlay draw){
    if(!target||!uploaded||!ramp)return false;
    target->BeginDraw();
    target->SetTransform(D2D1::Matrix3x2F::Identity());
    target->DrawBitmap(frame.Get(),bounds(0,0,width,height),1.f,D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    drawCurves();
    draw(*this);
    const HRESULT hr=target->EndDraw();
    return SUCCEEDED(hr);
  }
};
} // namespace NuageGPU
