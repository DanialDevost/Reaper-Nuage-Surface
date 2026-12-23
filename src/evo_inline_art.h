#pragma once
// ReaEVO optional user-supplied ILP2 artwork. Never embedded in the DLL.
// ThemeZip validates the archive and CRCs; no extraction or mutation.
namespace EvoArt {
using Raster=ThemeArt::Raster;
using Key=std::tuple<std::string,int,int,int,int>;
static std::map<std::string,ThemeArt::Image> images;
static std::map<Key,Raster> rasterCache;
static std::map<Key,std::unique_ptr<ThemeArt::Render>> gdiCache;
static ThemeZip::Archive zip;
static std::filesystem::path dir;
static bool initialized=false,zipReady=false;
static void clear(){
 gdiCache.clear();rasterCache.clear();images.clear();zip={};dir.clear();initialized=zipReady=false;
}
static void initialize(HINSTANCE module){
 if(initialized)return;initialized=true;
 wchar_t path[32768]{};auto n=GetModuleFileNameW(module,path,(DWORD)std::size(path));
 if(!n||n>=std::size(path))return;
 auto parent=std::filesystem::path(path).parent_path();dir=parent/L"ReaNuage_Assets";
 for(const auto& p:{dir/L"ILP2 Graphics.zip",parent/L"ILP2 Graphics.zip"}){
  if(zip.parse(ThemeArt::read(p,16*1024*1024))){zipReady=true;break;}
 }
 OutputDebugStringA(zipReady?"[ReaEVO] ILP2 artwork archive loaded.\n":"[ReaEVO] Looking for unpacked ILP2 artwork; missing assets fall back to procedural graphics.\n");
}
static const ThemeArt::Image* get(const char* name){
 auto it=images.find(name);if(it!=images.end())return it->second.w>0?&it->second:nullptr;
 ThemeZip::Bytes bytes;
 if(zipReady){bytes=zip.get(std::string("ILP2 Graphics/")+name);if(bytes.empty())bytes=zip.get(name);}
 if(bytes.empty())bytes=ThemeArt::read(dir/std::filesystem::u8path(name),16*1024*1024);
 if(bytes.empty())bytes=ThemeArt::read(dir/L"ILP2 Graphics"/std::filesystem::u8path(name),16*1024*1024);
 auto image=ThemeArt::decode(bytes,false,false);
 const auto found=images.emplace(name,std::move(image)).first;
 return found->second.w>0?&found->second:nullptr;
}
// 72 divisions over the full circular turn, quantized to limit texture churn.
// The original sprite's indicator rotates with its face; mask away its square
// matte while preserving the original rim, shading and selected state.
static Raster raster(const char* name,int w,int h,int step=-1,int cropH=0){
 const auto* im=get(name);if(!im||w<1||h<1||w>2048||h>2048||(size_t)w*h>1024*1024)return {};
 const Key k{name,w,h,step,cropH};auto old=rasterCache.find(k);if(old!=rasterCache.end())return old->second;
 if(rasterCache.size()>=192){rasterCache.clear();gdiCache.clear();}
 auto pixels=std::make_shared<std::vector<uint32_t>>((size_t)w*h);
 const int sh=cropH>0?std::min(cropH,im->h):im->h;
 const double angle=(step<0?0.:(step-36)*6.2831853071795864769/72.);
 const double cs=std::cos(angle),sn=std::sin(angle);
 for(int y=0;y<h;++y)for(int x=0;x<w;++x){
  double u=(x+.5)/w-.5,v=(y+.5)/h-.5,alpha=1.;
  if(step>=0){const double r=std::sqrt(u*u+v*v);alpha=std::clamp((.5-r)*std::min(w,h),0.,1.);const double a=u*cs+v*sn;v=-u*sn+v*cs;u=a;}
  const double sx=std::clamp((u+.5)*im->w-.5,0.,double(im->w-1)),sy=std::clamp((v+.5)*sh-.5,0.,double(sh-1));
  const int x0=(int)sx,y0=(int)sy,x1=std::min(x0+1,im->w-1),y1=std::min(y0+1,sh-1);
  const double fx=sx-x0,fy=sy-y0;
  const uint32_t a=im->pixel(x0,y0),b=im->pixel(x1,y0),c=im->pixel(x0,y1),d=im->pixel(x1,y1);
  auto channel=[&](int shift){const double top=((a>>shift)&255)*(1.-fx)+((b>>shift)&255)*fx,bot=((c>>shift)&255)*(1.-fx)+((d>>shift)&255)*fx;return (unsigned)std::lround(top*(1.-fy)+bot*fy);};
  const unsigned opacity=(unsigned)std::lround(channel(24)*alpha);
  const uint32_t p=(opacity<<24)|(channel(16)<<16)|(channel(8)<<8)|channel(0);
  (*pixels)[(size_t)y*w+x]=ThemeArt::premultiply(p);
 }
 rasterCache.emplace(k,pixels);return pixels;
}
static bool draw(HDC dc,const char* name,int x,int y,int w,int h,int step=-1,int cropH=0){
 if(!dc)return false;
 const Key k{name,w,h,step,cropH};
 auto found=gdiCache.find(k);
 if(found==gdiCache.end()){
  auto p=raster(name,w,h,step,cropH);if(!p)return false;
  if(gdiCache.size()>=192)gdiCache.clear();
  auto e=std::make_unique<ThemeArt::Render>();e->dc=CreateCompatibleDC(dc);if(!e->dc)return false;
  BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
  void* bits=nullptr;e->bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);if(!e->bitmap||!bits)return false;
  std::memcpy(bits,p->data(),p->size()*4);e->old=SelectObject(e->dc,e->bitmap);if(!e->old||e->old==HGDI_ERROR)return false;
  found=gdiCache.emplace(k,std::move(e)).first;
 }
 BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};return AlphaBlend(dc,x,y,w,h,found->second->dc,0,0,w,h,blend)!=0;
}
}
