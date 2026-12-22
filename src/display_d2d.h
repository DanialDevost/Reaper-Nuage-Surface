#pragma once
// Experimental ILP2 GPU compositor. All calls are owned by the existing
// window/UI thread. No REAPER API or audio-thread calls occur here.
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <map>
#include <tuple>
#include <memory>
#include <array>
#include <cstdint>
#include <vector>
#include <algorithm>
#include <utility>
#include <string>

namespace NuageGPU {
using Microsoft::WRL::ComPtr;
inline D2D1_COLOR_F color(COLORREF c){
  return D2D1::ColorF(GetRValue(c)/255.f,GetGValue(c)/255.f,GetBValue(c)/255.f);
}
inline D2D1_RECT_F bounds(int x,int y,int w,int h){
  return D2D1::RectF(float(x),float(y),float(x+w),float(y+h));
}
class Renderer {
  ComPtr<ID2D1Factory> factory;
  ComPtr<IDWriteFactory> write;
  ComPtr<ID2D1HwndRenderTarget> target;
  ComPtr<ID2D1Bitmap> ramp,dimRamp;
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
  enum class Kind {Fill,Line,Ellipse,Text,Curve,Round,Bitmap};
  struct Primitive {
    Kind kind=Kind::Fill;D2D1_RECT_F r{};COLORREF ink=0,face=0;
    float weight=0,radius=0;int font=0,align=0;bool bold=false,filled=false;std::wstring text;size_t curve=0;
    std::shared_ptr<const std::vector<uint32_t>> pixels;int bitmapW=0,bitmapH=0;D2D1_RECT_F bitmapClip{};
  };
  std::vector<Primitive> primitives;
  using Pixels=std::shared_ptr<const std::vector<uint32_t>>;
  struct Uploaded {Pixels pixels;ComPtr<ID2D1Bitmap> bitmap;};
  using BitmapKey=std::tuple<const std::vector<uint32_t>*,int,int>;
  using BitmapPool=std::map<BitmapKey,Uploaded>;
  BitmapPool liveBitmaps,staticBitmaps;
  ID2D1Bitmap* uploaded(ID2D1RenderTarget* rt,const Pixels& pixels,int w,int h,BitmapPool& pool){
    if(!rt||!pixels||w<1||h<1||pixels->size()!=(size_t)w*h)return nullptr;
    const BitmapKey key{pixels.get(),w,h};auto it=pool.find(key);
    if(it!=pool.end())return it->second.bitmap.Get();
    if(pool.size()>=128)pool.clear();
    Uploaded entry;entry.pixels=pixels;
    const auto fmt=D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED);
    if(FAILED(rt->CreateBitmap(D2D1::SizeU(UINT32(w),UINT32(h)),pixels->data(),UINT32(w*4),
       D2D1::BitmapProperties(fmt,96.f,96.f),entry.bitmap.GetAddressOf())))return nullptr;
    return pool.emplace(key,std::move(entry)).first->second.bitmap.Get();
  }
  ComPtr<ID2D1BitmapRenderTarget> staticTarget;
  ComPtr<ID2D1Bitmap> staticLayer;bool staticDirty=true,sceneFailed=false;float sceneX=1.f,sceneY=1.f;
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
  static D2D1_PIXEL_FORMAT pixelFormat(){
    return D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE);
  }
  IDWriteTextFormat* format(int size,bool bold,int align=0){
    const int key=size*6+(bold?3:0)+align;
    auto it=formats.find(key);if(it!=formats.end())return it->second.Get();
    ComPtr<IDWriteTextFormat> f;
    if(!write||FAILED(write->CreateTextFormat(L"Segoe UI",nullptr,bold?DWRITE_FONT_WEIGHT_BOLD:DWRITE_FONT_WEIGHT_NORMAL,
          DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,float(size),L"en-us",f.GetAddressOf())))return nullptr;
    f->SetTextAlignment(align==1?DWRITE_TEXT_ALIGNMENT_LEADING:align==2?DWRITE_TEXT_ALIGNMENT_TRAILING:DWRITE_TEXT_ALIGNMENT_CENTER);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    ComPtr<IDWriteInlineObject> sign;
    const DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
    if(SUCCEEDED(write->CreateEllipsisTrimmingSign(f.Get(),sign.GetAddressOf())))f->SetTrimming(&trimming,sign.Get());
    auto* out=f.Get();formats.emplace(key,std::move(f));return out;
  }
public:
  void reset(){
    liveBitmaps.clear();staticBitmaps.clear();staticLayer.Reset();staticTarget.Reset();primitives.clear();staticDirty=true;sceneFailed=false;sceneX=sceneY=1.f;
    brush.Reset();ramp.Reset();dimRamp.Reset();target.Reset();
    curves.clear();formats.clear();write.Reset();factory.Reset();
    width=height=0;window=nullptr;rampRevision=~0ULL;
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
       FAILED(target->CreateSolidColorBrush(D2D1::ColorF(0.f,0.f,0.f),brush.GetAddressOf()))){
      reset();return false;
    }
    target->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
    target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    window=hwnd;width=w;height=h;
    return true;
  }
  bool setRamp(const std::array<DWORD,256>& pixels,unsigned long long revision,const std::array<DWORD,256>* dim=nullptr){
    if(ramp&&rampRevision==revision)return true;
    ramp.Reset();dimRamp.Reset();
    if(!target||FAILED(target->CreateBitmap(D2D1::SizeU(1,256),pixels.data(),4,
          D2D1::BitmapProperties(pixelFormat(),96.f,96.f),ramp.GetAddressOf())))return false;
    if(dim&&FAILED(target->CreateBitmap(D2D1::SizeU(1,256),dim->data(),4,D2D1::BitmapProperties(pixelFormat(),96.f,96.f),dimRamp.GetAddressOf())))return false;
    rampRevision=revision;return true;
  }
  void fill(int x,int y,int w,int h,COLORREF c){
    if(w<1||h<1)return;
    brush->SetColor(color(c));target->FillRectangle(bounds(x,y,w,h),brush.Get());
  }
  bool dim(int x,int bottom,int w,int fullH){if(!dimRamp||w<1||fullH<1)return false;target->DrawBitmap(dimRamp.Get(),bounds(x,bottom-fullH,w,fullH),1.f,D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);return true;}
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
  // Live fader/indicator artwork is uploaded once per renderer and raster
  // size, then repositioned at meter rate without allocations or image I/O.
  bool liveBitmap(const Pixels& pixels,int x,int y,int w,int h){
    auto* bm=uploaded(target.Get(),pixels,w,h,liveBitmaps);if(!bm)return false;
    target->DrawBitmap(bm,bounds(x,y,w,h),1.f,D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);return true;
  }
  // A one-pixel LED strip texture, cropped from the bottom without
  // rescaling its rows. The same texture serves every lane width.
  bool liveMeterBitmap(const Pixels& pixels,int x,int y,int w,int fullH,int h){
    if(w<1||fullH<1||h<1||h>fullH)return false;
    auto* bm=uploaded(target.Get(),pixels,1,fullH,liveBitmaps);if(!bm)return false;
    const int start=fullH-h;
    target->DrawBitmap(bm,bounds(x,y+start,w,h),1.f,D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR,
      D2D1::RectF(0.f,float(start),1.f,float(fullH)));return true;
  }
  void clip(int x,int y,int w,int h){target->PushAxisAlignedClip(bounds(x,y,w,h),D2D1_ANTIALIAS_MODE_ALIASED);}
  void unclip(){target->PopAxisAlignedClip();}
  void clearCurves(){curves.clear();primitives.clear();staticDirty=true;sceneFailed=false;staticLayer.Reset();}
  void setSceneScale(float x,float y){sceneX=x;sceneY=y;}
  void liveScale(float x,float y){target->SetTransform(D2D1::Matrix3x2F::Scale(x,y));}
  bool addBitmap(std::shared_ptr<const std::vector<uint32_t>> pixels,int x,int y,int w,int h,D2D1_RECT_F clip){
    if(!pixels||w<1||h<1)return false;
    Primitive p;p.kind=Kind::Bitmap;p.r=bounds(x,y,w,h);p.pixels=std::move(pixels);p.bitmapW=w;p.bitmapH=h;p.bitmapClip=clip;
    primitives.push_back(std::move(p));staticDirty=true;return true;
  }
  void addFill(int x,int y,int w,int h,COLORREF c){
    if(w<1||h<1)return;
    Primitive p;p.kind=Kind::Fill;p.r=bounds(x,y,w,h);p.ink=c;primitives.push_back(std::move(p));staticDirty=true;
  }
  void addLine(float x1,float y1,float x2,float y2,COLORREF c,float weight=1.f){
    Primitive p;p.kind=Kind::Line;p.r=D2D1::RectF(x1,y1,x2,y2);p.ink=c;p.weight=weight;primitives.push_back(std::move(p));staticDirty=true;
  }
  void addEllipse(float cx,float cy,float radius,COLORREF face,COLORREF edge=0,float weight=0.f){
    if(radius<=0.f)return;
    Primitive p;p.kind=Kind::Ellipse;p.r=D2D1::RectF(cx,cy,radius,radius);p.face=face;p.ink=edge;p.weight=weight;primitives.push_back(std::move(p));staticDirty=true;
  }
  void addRound(int x,int y,int w,int h,float radius,COLORREF edge,COLORREF face=0,bool filled=false){
    if(w<3||h<3)return;
    Primitive p;p.kind=Kind::Round;p.r=bounds(x,y,w,h);p.ink=edge;p.face=face;p.filled=filled;p.radius=radius;
    primitives.push_back(std::move(p));staticDirty=true;
  }
  void triangle(int x,int y,int w,int radius,COLORREF c){
    if(w<1||radius<1)return;
    for(int dy=-radius;dy<=radius;++dy){
      const int distance=dy<0?-dy:dy;
      const int start=x+(distance*(w-1)+radius-1)/radius;
      fill(start,y+dy,x+w-start,1,c);
    }
  }
  void addText(const std::string& text,int x,int y,int w,int h,int font,COLORREF ink,int align=0,bool bold=false){
    if(w<1||h<1||font<1||text.empty())return;
    const int n=MultiByteToWideChar(CP_ACP,0,text.data(),int(text.size()),nullptr,0);if(n<1)return;
    Primitive p;p.kind=Kind::Text;p.r=bounds(x,y,w,h);p.ink=ink;p.font=font;p.align=align;p.bold=bold;
    p.text.resize(n);MultiByteToWideChar(CP_ACP,0,text.data(),int(text.size()),p.text.data(),n);
    primitives.push_back(std::move(p));staticDirty=true;
  }
  bool addCurve(const std::vector<D2D1_POINT_2F>& points,D2D1_RECT_F clip,
                COLORREF ink,float weight,bool filled=false,COLORREF fillColor=0,float baseline=0.f){
    if(points.size()<2)return false;
    Curve c;
    c.stroke=makePath(points,false);
    if(!c.stroke){sceneFailed=true;return true;}
    if(filled){
      auto polygon=points;
      polygon.push_back(D2D1::Point2F(points.back().x,baseline));
      polygon.push_back(D2D1::Point2F(points.front().x,baseline));
      c.area=makePath(polygon,true);
      if(!c.area){sceneFailed=true;return true;}
    }
    c.clip=clip;c.ink=ink;c.fill=fillColor;c.weight=weight;
    Primitive p;p.kind=Kind::Curve;p.curve=curves.size();curves.push_back(std::move(c));primitives.push_back(std::move(p));staticDirty=true;return true;
  }
  void drawStatic(ID2D1RenderTarget* rt,ID2D1SolidColorBrush* b){
    rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    for(const auto& p:primitives){
      b->SetColor(color(p.ink));
      switch(p.kind){
      case Kind::Bitmap:{
        auto* bitmap=uploaded(rt,p.pixels,p.bitmapW,p.bitmapH,rt==target.Get()?liveBitmaps:staticBitmaps);
        if(!bitmap){sceneFailed=true;break;}
        rt->PushAxisAlignedClip(p.bitmapClip,D2D1_ANTIALIAS_MODE_ALIASED);
        rt->DrawBitmap(bitmap,p.r,1.f,D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        rt->PopAxisAlignedClip();break;
      }
      case Kind::Curve:{
        const auto& c=curves[p.curve];rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        rt->PushAxisAlignedClip(c.clip,D2D1_ANTIALIAS_MODE_ALIASED);
        if(c.area){b->SetColor(color(c.fill));rt->FillGeometry(c.area.Get(),b);}
        b->SetColor(color(c.ink));rt->DrawGeometry(c.stroke.Get(),b,c.weight);rt->PopAxisAlignedClip();break;
      }
      case Kind::Round:{
        rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        const auto rr=D2D1::RoundedRect(D2D1::RectF(p.r.left+.5f,p.r.top+.5f,p.r.right-.5f,p.r.bottom-.5f),p.radius,p.radius);
        if(p.filled){b->SetColor(color(p.face));rt->FillRoundedRectangle(rr,b);}
        b->SetColor(color(p.ink));rt->DrawRoundedRectangle(rr,b,1.f);break;
      }
      case Kind::Fill:rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);rt->FillRectangle(p.r,b);break;
      case Kind::Line:rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);rt->DrawLine(D2D1::Point2F(p.r.left,p.r.top),D2D1::Point2F(p.r.right,p.r.bottom),b,p.weight);break;
      case Kind::Ellipse:{
        rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        const auto e=D2D1::Ellipse(D2D1::Point2F(p.r.left,p.r.top),p.r.right,p.r.bottom);
        b->SetColor(color(p.face));rt->FillEllipse(e,b);
        if(p.weight>0.f){b->SetColor(color(p.ink));rt->DrawEllipse(e,b,p.weight);}break;
      }
      case Kind::Text:{auto* f=format(p.font,p.bold,p.align);if(f)rt->DrawText(p.text.c_str(),UINT32(p.text.size()),f,p.r,b,D2D1_DRAW_TEXT_OPTIONS_CLIP);else sceneFailed=true;break;}
      }
    }
    rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
  }
  bool updateStatic(){
    if(!staticDirty&&staticLayer)return true;
    staticLayer.Reset();
    if(!staticTarget){
      const auto size=D2D1::SizeF(float(width),float(height));
      const auto pixels=D2D1::SizeU(UINT32(width),UINT32(height));
      const auto fmt=D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED);
      if(FAILED(target->CreateCompatibleRenderTarget(&size,&pixels,&fmt,D2D1_COMPATIBLE_RENDER_TARGET_OPTIONS_NONE,staticTarget.GetAddressOf())))return false;
    }
    ComPtr<ID2D1SolidColorBrush> b;
    if(FAILED(staticTarget->CreateSolidColorBrush(D2D1::ColorF(0.f,0.f,0.f),b.GetAddressOf())))return false;
    staticTarget->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    staticTarget->BeginDraw();staticTarget->Clear(D2D1::ColorF(0.f,0.f,0.f,0.f));
    staticTarget->SetTransform(D2D1::Matrix3x2F::Scale(sceneX,sceneY));drawStatic(staticTarget.Get(),b.Get());
    if(FAILED(staticTarget->EndDraw())||FAILED(staticTarget->GetBitmap(staticLayer.GetAddressOf()))){staticLayer.Reset();staticBitmaps.clear();staticTarget.Reset();return false;}
    staticDirty=false;return true;
  }
  template<class Overlay> bool present(Overlay draw){
    if(!target||!ramp||sceneFailed)return false;
    const bool cached=updateStatic();
    target->BeginDraw();
    target->SetTransform(D2D1::Matrix3x2F::Identity());
    target->Clear(D2D1::ColorF(0.f,0.f,0.f));
    if(cached)target->DrawBitmap(staticLayer.Get(),bounds(0,0,width,height),1.f,D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    else{target->SetTransform(D2D1::Matrix3x2F::Scale(sceneX,sceneY));drawStatic(target.Get(),brush.Get());target->SetTransform(D2D1::Matrix3x2F::Identity());}
    draw(*this);
    const HRESULT hr=target->EndDraw();
    return SUCCEEDED(hr)&&!sceneFailed;
  }
};
} // namespace NuageGPU

