#pragma once
// Shared read-only REAPER theme artwork cache, used on the UI thread.
#include "theme_zip.h"
#include <filesystem>
#include <cstddef>
#include <fstream>
#include <tuple>
#include <sstream>
#include <iterator>
#include <iomanip>
#include <set>
namespace ThemeArt {
namespace fs=std::filesystem;
using ThemeZip::Bytes;
static const char* (*activeTheme)()=nullptr;
static const char* (*resourcePath)()=nullptr;
static bool (*getLayout)(const char*,int,char*,int)=nullptr;
struct Image {
 int w=0,h=0,left=0,right=0,top=0,bottom=0;
 std::vector<uint32_t> pixels; // straight ARGB, marker frame removed
 uint32_t pixel(int x,int y)const{return pixels[(size_t)y*w+x];}
};
struct Render {
 HDC dc=nullptr;HBITMAP bitmap=nullptr;HGDIOBJ old=nullptr;
 ~Render(){if(dc&&old&&old!=HGDI_ERROR)SelectObject(dc,old);if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);}
};
static std::map<std::string,Image> images;
static std::map<std::string,std::string> layoutDirs;
using Raster=std::shared_ptr<const std::vector<uint32_t>>;
using RasterKey=std::tuple<std::string,int,int,DWORD>;
static std::map<RasterKey,std::unique_ptr<Render>> rendered;
static std::map<RasterKey,Raster> rasters;
static fs::path loaded,folder;
static std::string signature;
static ULONGLONG checked=0;
static const char* names[]={"meter_strip_v.png","meter_strip_v_rms.png","mcp_fxlist_norm.png","mcp_fxlist_byp.png","mcp_fxlist_off.png","mcp_fxlist_empty.png","mcp_fxlist_bg.png","mcp_sendlist_norm.png","mcp_sendlist_mute.png","mcp_sendlist_empty.png","mcp_sendlist_bg.png","mcp_sendlist_meter.png",
 "mcp_volthumb.png","mcp_master_volthumb.png","mcp_volbg.png","mcp_panthumb.png","mcp_panbg.png",
 "mcp_mute_on.png","mcp_mute_off.png","mcp_solo_on.png","mcp_solo_off.png",
 "mcp_recarm_on.png","mcp_recarm_off.png","mcp_monitor_on.png","mcp_monitor_off.png","mcp_monitor_auto.png",
 "mcp_fx_norm.png","mcp_fx_empty.png","mcp_fx_dis.png",
 "mcp_env.png","mcp_env_read.png","mcp_env_touch.png","mcp_env_write.png","mcp_env_latch.png","mcp_env_preview.png",
 "mcp_phase_norm.png","mcp_phase_inv.png","mcp_recarm_auto.png","mcp_recarm_auto_on.png","mcp_recarm_auto_norec.png"};
static void clear(){rendered.clear();rasters.clear();images.clear();layoutDirs.clear();loaded.clear();folder.clear();signature.clear();checked=0;}
static std::string lower(std::string s){for(char& c:s)c=(char)std::tolower((unsigned char)c);return s;}
static fs::path utf8(const char* s){return s?fs::u8path(s):fs::path{};}
static std::string key(const fs::path& p){return p.u8string();}
static Bytes read(const fs::path& p,size_t limit=128*1024*1024){try{std::error_code ec;auto n=fs::file_size(p,ec);if(ec||!n||n>limit)return {};std::ifstream f(p,std::ios::binary);Bytes b((size_t)n);if(!f.read((char*)b.data(),(std::streamsize)b.size()))return {};return b;}catch(...){return {};}}
static std::string stamp(const fs::path& p){std::error_code ec;auto t=fs::last_write_time(p,ec);if(ec)return "-";auto n=fs::file_size(p,ec);return std::to_string(t.time_since_epoch().count())+":"+std::to_string(ec?0:n);}
static std::string resourceDir(const Bytes& b){
 std::istringstream text(std::string(b.begin(),b.end()));std::string line;
 while(std::getline(text,line)){if(line.rfind("ui_img=",0)!=0)continue;line.erase(0,7);if(!line.empty()&&line.back()=='\r')line.pop_back();
 std::replace(line.begin(),line.end(),'\\','/');while(!line.empty()&&line.back()=='/')line.pop_back();return line;}return {};
}
static bool marker(uint32_t p){return (p&0xffffffu)==0xff00ffu||(p&0xffffffu)==0xffff00u;}
static Image decode(const Bytes& bytes,bool markers,bool slot,bool button=false,bool thumb=false){
 Image out;if(bytes.empty()||bytes.size()>16*1024*1024)return out;
 HGLOBAL mem=GlobalAlloc(GMEM_MOVEABLE,bytes.size());if(!mem)return out;
 void* dst=GlobalLock(mem);if(!dst){GlobalFree(mem);return out;}std::memcpy(dst,bytes.data(),bytes.size());GlobalUnlock(mem);
 IStream* stream=nullptr;if(FAILED(CreateStreamOnHGlobal(mem,TRUE,&stream))){GlobalFree(mem);return out;}
 {Gdiplus::Bitmap bmp(stream);int w=(int)bmp.GetWidth(),h=(int)bmp.GetHeight();
 if(bmp.GetLastStatus()==Gdiplus::Ok&&w>0&&h>0&&w<=4096&&h<=4096&&(size_t)w*h<=4*1024*1024){
 std::vector<uint32_t> src((size_t)w*h);Gdiplus::Rect r(0,0,w,h);Gdiplus::BitmapData data{};
 if(bmp.LockBits(&r,Gdiplus::ImageLockModeRead,PixelFormat32bppARGB,&data)==Gdiplus::Ok){
 for(int y=0;y<h;++y)std::memcpy(src.data()+(size_t)y*w,(const char*)data.Scan0+(ptrdiff_t)y*data.Stride,(size_t)w*4);bmp.UnlockBits(&data);
 // Extended mixer slot images have three *vertical* interaction frames.
 // Some themes add a single marker border around the entire stack.
 const bool framed=markers&&w>2&&h>2&&marker(src.front())&&marker(src.back());
 const int edge=framed?1:0;int iw=w-2*edge,ih=h-2*edge;
 int left=0,right=0,top=0,bottom=0;
 if(framed){for(int x=1;x<w-1&&marker(src[x]);++x)++left;for(int x=w-2;x>0&&marker(src[(size_t)(h-1)*w+x]);--x)++right;
 for(int y=1;y<h-1&&marker(src[(size_t)y*w]);++y)++top;for(int y=h-2;y>0&&marker(src[(size_t)y*w+w-1]);--y)++bottom;}
 if(slot)ih=std::max(1,ih/3);
 // MCP buttons are horizontal normal/hover/pressed strips; the volume
 // thumb is a single image with alignment-marker padding, NOT three frames.
 if(button&&iw>=3&&iw%3==0)iw/=3;
 // Remove transparent padding from the single normal frame, not from the entire strip.
 // Native MCP geometry already supplies the slot margins.
 int x0=0,y0=0,x1=iw,y1=ih;
 if(slot||thumb){
   int l=iw,r=-1,t=ih,b=-1;
   for(int y=0;y<ih;++y)for(int x=0;x<iw;++x){auto p=src[(size_t)(y+edge)*w+x+edge];if((p>>24)&&!marker(p)){l=std::min(l,x);r=std::max(r,x);t=std::min(t,y);b=std::max(b,y);}}
   if(r>=l&&b>=t){x0=l;y0=t;x1=r+1;y1=b+1;}
 }
 out.w=x1-x0;out.h=y1-y0;
 out.left=std::clamp(left-x0,0,std::max(0,out.w-1));out.right=std::clamp(right-(iw-x1),0,std::max(0,out.w-1-out.left));
 out.top=std::clamp(top-y0,0,std::max(0,out.h-1));out.bottom=std::clamp(bottom-(ih-y1),0,std::max(0,out.h-1-out.top));
 if(slot||button){if(out.w>2){out.left=std::max(1,out.left);out.right=std::max(1,out.right);}if(out.h>2){out.top=std::max(1,out.top);out.bottom=std::max(1,out.bottom);}}
 out.pixels.resize((size_t)out.w*out.h);for(int y=0;y<out.h;++y)for(int x=0;x<out.w;++x){auto p=src[(size_t)(y+edge+y0)*w+x+edge+x0];out.pixels[(size_t)y*out.w+x]=markers&&marker(p)?0:p;}
 }}}
 stream->Release();return out;
}
static bool slotName(const std::string& name){return name.find("list_")!=std::string::npos&&name.find("_bg.png")==std::string::npos&&name.find("_meter.png")==std::string::npos;}
static bool buttonName(const std::string& n){
 return n.find("mcp_mute_")==0||n.find("mcp_solo_")==0||n.find("mcp_recarm_")==0||
  n.find("mcp_monitor_")==0||n.find("mcp_env")==0||n.find("mcp_phase_")==0||n=="mcp_fx_norm.png"||n=="mcp_fx_empty.png"||n=="mcp_fx_dis.png";
}
static bool thumbName(const std::string& n){return n.find("volthumb.png")!=std::string::npos||n=="mcp_panthumb.png";}
static Image decodeAsset(const Bytes& b,const std::string& n){return decode(b,n.find("meter_strip")!=0,slotName(n),buttonName(n),thumbName(n));}
// Layout declarations map host MCP layout names to their artwork subdirectory.
static std::set<std::string> parseLayouts(const Bytes& bytes){
 std::set<std::string> dirs;
 std::istringstream text(std::string(bytes.begin(),bytes.end()));std::string line;
 while(std::getline(text,line)){
  std::istringstream row(line);std::string command,name,dir;
  if(!(row>>command)||lower(command)!="layout"||!(row>>std::quoted(name)>>std::quoted(dir))||name.empty()||dir.empty())continue;
  std::replace(dir.begin(),dir.end(),'\\','/');if(dir.find("..")!=std::string::npos||fs::u8path(dir).is_absolute())continue;
  layoutDirs[name]=dir;dirs.insert(dir);
 }
 return dirs;
}
static fs::path themePath(){
 auto p=utf8(activeTheme?activeTheme():nullptr);if(p.empty())return {};
 std::vector<fs::path> paths{p};
 if(resourcePath&&resourcePath()){auto root=utf8(resourcePath())/"ColorThemes";if(p.is_relative())paths.push_back(root/p);paths.push_back(root/p.filename());}
 std::error_code ec;
 for(auto q:paths){if(fs::is_regular_file(q,ec))return q;
  auto ext=lower(q.extension().u8string());
  if(ext==".reapertheme")q+=L"Zip";else if(ext==".reaperthemezip")q.replace_extension(L".ReaperTheme");else q+=L".ReaperThemeZip";
  if(fs::is_regular_file(q,ec))return q;
 }
 return p;
}
// Derive a label-free face from the actual theme button edges. Custom mixer
// commands do not have native REAPER images, so retain the theme bevel.
static void makeFace(const std::string& prefix){
 auto it=images.find(prefix+"mcp_mute_off.png");
 if(it==images.end())return;
 const auto& im=it->second;if(im.w<8||im.h<3)return;
 Image blank;blank.w=7;blank.h=im.h;blank.left=3;blank.right=3;blank.top=im.top;blank.bottom=im.bottom;
 blank.pixels.resize((size_t)blank.w*blank.h);
 for(int y=0;y<blank.h;++y)for(int x=0;x<blank.w;++x){
  const int sx=x<3?x:x==3?3:im.w-7+x;
  blank.pixels[(size_t)y*blank.w+x]=im.pixel(sx,y);
 }
 images.emplace(prefix+"@button_face",std::move(blank));
}
template<class Reader> static void loadLayoutAssets(Reader reader){
 auto dirs=parseLayouts(reader("rtconfig.txt"));
 auto load=[&](const std::string& prefix){for(auto name:names){auto im=decodeAsset(reader(prefix+name),name);if(im.w)images.emplace(prefix+name,std::move(im));}makeFace(prefix);};
 load("");for(auto& dir:dirs)load(dir+"/");
}
static bool refresh(){
 const auto now=GetTickCount64();if(checked&&now-checked<(folder.empty()?1000:5000))return false;checked=now;
 if(!activeTheme)return false;
 try{
  fs::path p=themePath();if(p.empty()){if(signature.empty())return false;clear();return true;}
  const bool zip=lower(p.extension().u8string())==".reaperthemezip";
  auto unpackedSignature=[&](std::string& sig,const fs::path& f){
   if(f.empty())return;sig+=":"+stamp(f/"rtconfig.txt");
   for(auto name:names)sig+=":"+stamp(f/name);
   std::set<std::string> dirs;for(auto& l:layoutDirs)dirs.insert(l.second);
   for(auto& dir:dirs)sig+=":"+stamp(f/fs::u8path(dir));
   for(auto& entry:images)if(entry.first.find('/')!=std::string::npos&&entry.first.find("@button_face")==std::string::npos)sig+=":"+stamp(f/fs::u8path(entry.first));
  };
  std::string sig=key(p)+":"+stamp(p);if(!zip&&p==loaded)unpackedSignature(sig,folder);
  if(sig==signature)return false;
  images.clear();rendered.clear();rasters.clear();layoutDirs.clear();loaded=p;folder.clear();
  if(zip){ThemeZip::Archive a;if(a.parse(read(p))){
   std::string member;int candidates=0;for(auto& e:a.entries){if(e.first.find('/')!=std::string::npos||lower(fs::u8path(e.first).extension().u8string())!=".reapertheme")continue;
    if(lower(fs::u8path(e.first).stem().u8string())==lower(p.stem().u8string())){member=e.first;candidates=1;break;}++candidates;member=e.first;}
   if(candidates!=1)member.clear();
   auto dir=resourceDir(a.get(member,2*1024*1024));
   if(dir.empty()||a.entries.find(dir+"/rtconfig.txt")==a.entries.end()){
    for(auto& e:a.entries){auto n=e.first;const std::string suffix="/rtconfig.txt";if(n.size()>suffix.size()&&n.compare(n.size()-suffix.size(),suffix.size(),suffix)==0){dir=n.substr(0,n.size()-suffix.size());break;}}
   }
   if(!dir.empty())loadLayoutAssets([&](const std::string& n){return a.get(dir+"/"+n);});
  }}
  else {auto dir=resourceDir(read(p,2*1024*1024));if(!dir.empty()){folder=p.parent_path()/fs::u8path(dir);loadLayoutAssets([&](const std::string& n){return read(folder/fs::u8path(n),16*1024*1024);});}
    sig=key(p)+":"+stamp(p);unpackedSignature(sig,folder);
  }
  signature=std::move(sig);return true;
 }catch(...){images.clear();rendered.clear();rasters.clear();layoutDirs.clear();return true;}
}
static std::string resolve(const std::string& layout,const char* asset){
 auto it=layoutDirs.find(layout);if(it!=layoutDirs.end()){auto k=it->second+"/"+asset;if(images.count(k))return k;}
 return asset;
}
static std::string defaultMCPLayout(){char b[1024]{};return getLayout&&getLayout("mcp",-1,b,sizeof(b))?b:"";}
static const Image* get(const char* name){auto it=images.find(name);return it==images.end()?nullptr:&it->second;}
// Map destination coordinate to source, keeping marker-delimited borders fixed.
static int mapAxis(int v,int dst,int src,int a,int b){
 a=std::min(a,src-1);b=std::min(b,src-1-a);
 if(a+b>=dst){a=std::min(a,dst/2);b=std::min(b,dst-1-a);}
 if(v<a)return v;if(v>=dst-b)return src-(dst-v);
 return a+(v-a)*std::max(1,src-a-b)/std::max(1,dst-a-b);
}
static uint32_t tint(uint32_t p,COLORREF color){
 if(color==CLR_INVALID)return p;
 // Preserve lightness variation and alpha, recolour around the slot hue.
 int r=(p>>16)&255,g=(p>>8)&255,b=p&255;
 int v=(r*54+g*183+b*19)/256;
 auto channel=[&](int c){return std::clamp(c+(v-95)/2,0,255);};
 return (p&0xff000000u)|(uint32_t(channel(GetRValue(color)))<<16)|(uint32_t(channel(GetGValue(color)))<<8)|uint32_t(channel(GetBValue(color)));
}
static uint32_t premultiply(uint32_t p){unsigned a=p>>24;return (a<<24)|((((p>>16)&255)*a/255)<<16)|((((p>>8)&255)*a/255)<<8)|((p&255)*a/255);}
static Raster raster(const char* name,int w,int h,COLORREF color=CLR_INVALID){
 const auto* im=get(name);if(!im||w<=0||h<=0||w>4096||h>4096||(size_t)w*h>4*1024*1024)return {};
 const auto k=std::make_tuple(std::string(name),w,h,(DWORD)color);
 auto found=rasters.find(k);if(found!=rasters.end())return found->second;
 if(rasters.size()>=256)rasters.clear();
 auto p=std::make_shared<std::vector<uint32_t>>((size_t)w*h);
 for(int j=0;j<h;++j)for(int i=0;i<w;++i)(*p)[(size_t)j*w+i]=premultiply(tint(im->pixel(mapAxis(i,w,im->w,im->left,im->right),mapAxis(j,h,im->h,im->top,im->bottom)),color));
 rasters.emplace(k,p);return p;
}
static bool draw(HDC dc,const char* name,int x,int y,int w,int h,COLORREF color=CLR_INVALID){
 if(!dc)return false;const auto k=std::make_tuple(std::string(name),w,h,(DWORD)color);auto it=rendered.find(k);
 if(it==rendered.end()){
 auto p=raster(name,w,h,color);if(!p)return false;
 if(rendered.size()>=256)rendered.clear();auto entry=std::make_unique<Render>();entry->dc=CreateCompatibleDC(dc);if(!entry->dc)return false;
 BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
 void* bits=nullptr;entry->bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);if(!entry->bitmap||!bits)return false;
 std::memcpy(bits,p->data(),p->size()*4);
 entry->old=SelectObject(entry->dc,entry->bitmap);if(!entry->old||entry->old==HGDI_ERROR)return false;it=rendered.emplace(k,std::move(entry)).first;
 }
 BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};return AlphaBlend(dc,x,y,w,h,it->second->dc,0,0,w,h,blend)!=0;
}
// REAPER vertical meter strip has eight horizontal slices (dim/lit pairs).
static bool meterPixel(int x,int y,int w,int h,bool lit,uint32_t fallback,uint32_t& result){
 auto* im=get("meter_strip_v.png");if(!im||im->w<8||im->w%8||im->h<1)return false;
 // Short stock strips describe flat states; use the native palette's dB ramp for lit pixels.
 if(lit&&im->h<16)return false;
 const int sw=im->w/8,sx=(lit?sw:0)+std::min(sw-1,x*sw/std::max(1,w));
 int sy=h>1?y*(im->h-1)/(h-1):0;
 if(lit&&im->h>=64&&h>1){const uint32_t first=im->pixel(sw+sw/2,0);int split=1;while(split<im->h/4&&im->pixel(sw+sw/2,split)==first)++split;
 if(split>1&&split<im->h/4){const double t=double(y)/(h-1),zero=3./63.;sy=t<zero?int(t/zero*split):split+int((t-zero)/(1.-zero)*(im->h-1-split));}}
 uint32_t p=im->pixel(sx,sy),a=p>>24;
 if(!a){result=fallback;return true;}
 auto blend=[&](int shift){return ((((p>>shift)&255)*a+((fallback>>shift)&255)*(255-a))/255)<<shift;};
 result=blend(16)|blend(8)|blend(0);return true;
}
}

