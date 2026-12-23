#pragma once
// Local artwork only: read original archives or extracted trees, never embed them.
namespace ReaVoPadArt {
using Key=std::tuple<std::string,int,int>;
static std::vector<std::filesystem::path> roots;
static std::array<ThemeZip::Archive,4> archives;
static std::map<std::string,ThemeArt::Image> images;
static std::map<Key,ThemeArt::Raster> rasters;
static std::map<Key,std::unique_ptr<ThemeArt::Render>> renders;
static bool initialized=false;
static void clear(){renders.clear();rasters.clear();images.clear();archives={};roots.clear();initialized=false;}
static void initialize(){
 if(initialized)return;initialized=true;
 const char* resource=apiResourcePath?apiResourcePath():nullptr;
 const std::string fallback=resource?std::string(resource)+"\\ReaVo\\PadAssets":"";
 char configured[32768]{};GetPrivateProfileStringA("XynergiPad","AssetDirectory",fallback.c_str(),configured,sizeof(configured),windowSettingsPath().c_str());
 if(*configured)roots.push_back(std::filesystem::u8path(configured));
 wchar_t module[32768]{};const auto len=GetModuleFileNameW(g_dll,module,(DWORD)std::size(module));
 if(len&&len<std::size(module)){auto parent=std::filesystem::path(module).parent_path();roots.push_back(parent/L"ReaNuage_Assets");roots.push_back(parent);}
 const char* names[]={"Dream II.zip","MFX4.zip","Xynergi.zip","MFX4Layouts.zip"};
 for(int i=0;i<4;++i)for(const auto& root:roots)if(archives[i].parse(ThemeArt::read(root/names[i],16*1024*1024)))break;
}
static const ThemeArt::Image* get(const char* name){
 initialize();auto found=images.find(name);if(found!=images.end())return found->second.w?&found->second:nullptr;
 std::string full=name;const auto slash=full.find('/');if(slash==std::string::npos)return nullptr;
 const std::string prefix=full.substr(0,slash);
 const int i=prefix=="Dream II"?0:prefix=="MFX4"?1:prefix=="Xynergi"?2:prefix=="MFX4Layouts"?3:-1;
 if(i<0)return nullptr;
 auto bytes=archives[i].get(full);if(bytes.empty())bytes=archives[i].get(full.substr(slash+1));
 if(bytes.empty())for(const auto& root:roots){bytes=ThemeArt::read(root/std::filesystem::u8path(full),16*1024*1024);if(!bytes.empty())break;}
 auto im=ThemeArt::decode(bytes,false,false);const auto& saved=images.emplace(name,std::move(im)).first->second;
 return saved.w?&saved:nullptr;
}
static bool draw(HDC dc,const char* name,int x,int y,int w,int h){
 if(w<1||h<1)return false;const auto* im=get(name);if(!im)return false;
 Key k{name,w,h};auto it=rasters.find(k);
 if(it==rasters.end()){
  if(rasters.size()>=128){rasters.clear();renders.clear();}
  auto p=std::make_shared<std::vector<uint32_t>>(size_t(w)*h);
  for(int j=0;j<h;++j)for(int i=0;i<w;++i)(*p)[size_t(j)*w+i]=ThemeArt::premultiply(im->pixel(i*im->w/w,j*im->h/h));
  it=rasters.emplace(k,p).first;
 }
 if(g_gpuPaintPanel>=0){if(!g_gpuRecording)return true;return g_gpu[g_gpuPaintPanel].addBitmap(it->second,x,y,w,h,NuageGPU::bounds(x,y,w,h));}
 if(!dc)return false;
 auto cached=renders.find(k);if(cached==renders.end()){
  auto e=std::make_unique<ThemeArt::Render>();e->dc=CreateCompatibleDC(dc);if(!e->dc)return false;
  BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=w;bi.bmiHeader.biHeight=-h;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
  void* bits=nullptr;e->bitmap=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&bits,nullptr,0);if(!e->bitmap||!bits)return false;
  std::memcpy(bits,it->second->data(),it->second->size()*4);e->old=SelectObject(e->dc,e->bitmap);if(!e->old||e->old==HGDI_ERROR)return false;
  cached=renders.emplace(k,std::move(e)).first;
 }
 BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};return AlphaBlend(dc,x,y,w,h,cached->second->dc,0,0,w,h,blend)!=0;
}
// Raw layout definitions are loaded from the same private ZIPs as the bitmaps.
static std::string layoutText(const char* name){
 initialize();std::string full=name;
 const auto slash=full.find('/');if(slash==std::string::npos)return {};
 const int which=full.substr(0,slash)=="Xynergi"?2:full.substr(0,slash)=="MFX4Layouts"?3:-1;
 if(which<0)return {};
 auto bytes=archives[which].get(full);
 if(bytes.empty())bytes=archives[which].get(full.substr(slash+1));
 if(bytes.empty())for(const auto& root:roots){bytes=ThemeArt::read(root/std::filesystem::u8path(full),4*1024*1024);if(!bytes.empty())break;}
 return std::string(bytes.begin(),bytes.end());
}
static bool available(){for(const char* n:{"MFX4/Signal path background.bmp","MFX4/Fader Knob.bmp","Dream II/SoftKeyBackGround Off.BMP","Dream II/softkeybackground.bmp","Dream II/Marquee.bmp","MFX4/XYN - EQ.BMP","MFX4/XYN - AUX.bmp","MFX4/XYN - DYN.BMP","MFX4/XYN - PAN.BMP","MFX4/XYN - BLANK.bmp","MFX4/XYN - METERS.bmp","MFX4/Timecode background.bmp","MFX4/Range.bmp","MFX4/Info.bmp","MFX4/Help Background.bmp"})if(!get(n))return false;return true;}
}
