// ReaNuage Surface v0.1 for REAPER (Windows x64), derived from EVO
// No third-party Fairlight assets are embedded. Original graphics are drawn with GDI.
#include "reavo_deck_server.h"
#include <windows.h>
#include <objidl.h>
#include <oleauto.h>
#include <olectl.h>
#include <gdiplus.h>
#include <memory>
#pragma comment(lib, "gdiplus.lib")
#include <cmath>
#include <complex>
#include <array>
#include <cstdlib>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <cctype>
#include <vector>
#include <map>
#include <sstream>
#include <iomanip>
#include <limits>
#include "strip_xml.h"
#include "display_d2d.h"
#include "reaper_plugin.h"
#include "evo_inline_layout.h"
#include "evo_channel_layout.h"
#include "evo_selectors.h"
#include "evo_master_bank.h"
#include "theme_art.h"
#include "evo_inline_art.h"

static reaper_plugin_info_t* g_host = nullptr;
static HINSTANCE g_dll = nullptr;
// EVO artwork is intentionally distributed separately from the compiled extension.
// Install files in UserPlugins/ReaNuage_Assets/ beside this DLL.
static ULONG_PTR g_gdiplusToken = 0;
static std::unique_ptr<Gdiplus::Bitmap> g_panStrip;
static std::unique_ptr<Gdiplus::Bitmap> g_meterBackground;
static std::unique_ptr<Gdiplus::Bitmap> g_blueKnob;
static std::unique_ptr<Gdiplus::Bitmap> g_yellowKnob;
static std::unique_ptr<Gdiplus::Bitmap> g_filterKnob;
static std::unique_ptr<Gdiplus::Bitmap> g_auxKnob;
static std::unique_ptr<Gdiplus::Bitmap> g_panGraphBackground;
static std::unique_ptr<Gdiplus::Bitmap> g_eqGraphBackground;
static std::unique_ptr<Gdiplus::Bitmap> g_panDot;
static void clearArtCache();
static std::string assetDirectory() {
  char path[MAX_PATH]{};
  GetModuleFileNameA(g_dll,path,MAX_PATH);
  std::string out(path);
  size_t pos=out.find_last_of("\\/");
  return (pos==std::string::npos ? "" : out.substr(0,pos+1))+"ReaNuage_Assets\\";
}
static std::unique_ptr<Gdiplus::Bitmap> loadArtwork(const char* file){
  std::string name=assetDirectory()+file;
  int n=MultiByteToWideChar(CP_ACP,0,name.c_str(),-1,nullptr,0);
  if(n<=0)return {};
  std::wstring wide((size_t)n,L'\0');
  MultiByteToWideChar(CP_ACP,0,name.c_str(),-1,&wide[0],n);
  auto bmp=std::make_unique<Gdiplus::Bitmap>(wide.c_str());
  if(bmp->GetLastStatus()!=Gdiplus::Ok)return {};
  return bmp;
}
static void loadArtwork(){
  clearArtCache();
  g_panStrip=loadArtwork("Pan Std Page1_1.png");
  g_meterBackground=loadArtwork("Meter Display Background.bmp");
  g_blueKnob=loadArtwork("KnobBlue.bmp");
  g_yellowKnob=loadArtwork("KnobYellow.bmp");
  g_filterKnob=loadArtwork("KnobYellow2.bmp");
  g_auxKnob=loadArtwork("KnobGreen.bmp");
  g_panGraphBackground=loadArtwork("ILP2 Pan background small.bmp");
  g_eqGraphBackground=loadArtwork("ILP2 EQ background small.bmp");
  g_panDot=loadArtwork("PanDot.bmp");
  // Report exact expected files so a missing install never looks like a
  // rendering failure. The current procedural graph is only a fallback.
  auto logPanAsset=[](const char* file,bool loaded){
    const std::string path=assetDirectory()+file;
    const std::string message=std::string("[ReaNuage] ")+(loaded?"Loaded: ":"MISSING/INVALID: ")+path+"\\n";
    OutputDebugStringA(message.c_str());
  };
  logPanAsset("Pan background small.bmp",g_panGraphBackground!=nullptr);
  logPanAsset("PanDot.bmp",g_panDot!=nullptr);
  logPanAsset("ILP2 EQ background small.bmp",g_eqGraphBackground!=nullptr);
  logPanAsset("KnobGreen.bmp",g_auxKnob!=nullptr);
  OutputDebugStringA(g_panStrip?"[ReaNuage] EVO panel artwork loaded\\n":"[ReaNuage] EVO panel artwork missing, using fallback graphics\\n");
}
// Raster artwork is expensive to scale with GDI+ on every meter refresh.
// Pre-render each source/destination pair once and use fast BitBlt thereafter.
struct ArtCacheEntry {
  Gdiplus::Bitmap* source=nullptr;
  int xsrc=0,ysrc=0,wsrc=0,hsrc=0,w=0,h=0;
  HBITMAP bitmap=nullptr;
};
static std::vector<ArtCacheEntry> g_artCache;
static void clearArtCache(){
  for(auto &entry:g_artCache)if(entry.bitmap)DeleteObject(entry.bitmap);
  g_artCache.clear();
}
static void cachedArt(HDC dc,Gdiplus::Bitmap* bitmap,int x,int y,int w,int h,
                      int sx,int sy,int sw,int sh){
  if(!bitmap||w<=0||h<=0||sw<=0||sh<=0)return;
  HBITMAP cached=nullptr;
  for(const auto &v:g_artCache){
    if(v.source==bitmap&&v.w==w&&v.h==h&&v.xsrc==sx&&v.ysrc==sy
       &&v.wsrc==sw&&v.hsrc==sh){cached=v.bitmap;break;}
  }
  if(!cached){
    HDC mem=CreateCompatibleDC(dc);
    HBITMAP bmp=CreateCompatibleBitmap(dc,w,h);
    if(!mem||!bmp){if(bmp)DeleteObject(bmp);if(mem)DeleteDC(mem);return;}
    auto old=SelectObject(mem,bmp);
    {
      Gdiplus::Graphics graphics(mem);
      graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
      graphics.DrawImage(bitmap,Gdiplus::Rect(0,0,w,h),sx,sy,sw,sh,Gdiplus::UnitPixel);
    }
    SelectObject(mem,old);
    DeleteDC(mem);
    g_artCache.push_back({bitmap,sx,sy,sw,sh,w,h,bmp});
    cached=bmp;
  }
  HDC temp=CreateCompatibleDC(dc);
  if(!temp)return;
  auto old=SelectObject(temp,cached);
  BitBlt(dc,x,y,w,h,temp,0,0,SRCCOPY);
  SelectObject(temp,old);DeleteDC(temp);
}
static void blitArt(HDC dc,Gdiplus::Bitmap* bitmap,int x,int y,int w,int h){
  if(bitmap)cachedArt(dc,bitmap,x,y,w,h,0,0,(int)bitmap->GetWidth(),
                      (int)bitmap->GetHeight());
}
static void blitArtCrop(HDC dc,Gdiplus::Bitmap* bitmap,int x,int y,int w,int h,
                        int sx,int sy,int sw,int sh){
  cachedArt(dc,bitmap,x,y,w,h,sx,sy,sw,sh);
}

// Pan Dot.bmp may be a classic color-key sprite or a modern alpha BMP.
// Draw with its original transparency, and treat the corner colour as a
// transparent key only when the image has no alpha channel and the four
// corners match. A tiny GDI+ sprite draw avoids caching 16 large frames.
static void drawPanDot(HDC dc,int centerX,int centerY,int diameter){
  if(!g_panDot||diameter<1)return;
  const int sourceW=(int)g_panDot->GetWidth();
  const int sourceH=(int)g_panDot->GetHeight();
  if(sourceW<1||sourceH<1)return;
  const double factor=(double)diameter/std::max(sourceW,sourceH);
  const int dstW=std::max(1,(int)std::lround(sourceW*factor));
  const int dstH=std::max(1,(int)std::lround(sourceH*factor));
  Gdiplus::Graphics graphics(dc);
  graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
  graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
  Gdiplus::ImageAttributes attributes;
  bool useKey=false;
  const Gdiplus::PixelFormat format=g_panDot->GetPixelFormat();
  if(!Gdiplus::IsAlphaPixelFormat(format)){
    Gdiplus::Color tl,tr,bl,br;
    if(g_panDot->GetPixel(0,0,&tl)==Gdiplus::Ok &&
       g_panDot->GetPixel(sourceW-1,0,&tr)==Gdiplus::Ok &&
       g_panDot->GetPixel(0,sourceH-1,&bl)==Gdiplus::Ok &&
       g_panDot->GetPixel(sourceW-1,sourceH-1,&br)==Gdiplus::Ok &&
       tl.GetValue()==tr.GetValue() && tl.GetValue()==bl.GetValue() &&
       tl.GetValue()==br.GetValue()){
      attributes.SetColorKey(tl,tl,Gdiplus::ColorAdjustTypeBitmap);
      useKey=true;
    }
  }
  graphics.DrawImage(g_panDot.get(),
    Gdiplus::Rect(centerX-dstW/2,centerY-dstH/2,dstW,dstH),
    0,0,sourceW,sourceH,Gdiplus::UnitPixel,
    useKey?&attributes:nullptr);
}
static HWND g_windows[2]{};
static HBITMAP g_frameBuffers[2]{};
static NuageGPU::Renderer g_gpu[3];
static bool g_gpuActive[3]{},g_gpuFailed[3]{};
static bool g_gpuRecording=false;
static int g_gpuPaintPanel=-1;
static std::string windowSettingsPath();
static bool gpuRequested(){
  static const bool enabled=[](){
    char value[32]{};
    GetPrivateProfileStringA("Display","Engine","Direct2D",value,sizeof(value),windowSettingsPath().c_str());
    return lstrcmpiA(value,"Direct2D")==0;
  }();
  return enabled;
}
struct GPUPaintScope {
  int prior;bool recording;
  explicit GPUPaintScope(int p,bool full=false):prior(g_gpuPaintPanel),recording(g_gpuRecording){g_gpuPaintPanel=g_gpuActive[p]?p:-1;g_gpuRecording=full&&g_gpuPaintPanel>=0;}
  ~GPUPaintScope(){g_gpuPaintPanel=prior;g_gpuRecording=recording;}
};
static void gpuDirty(HWND hwnd,int x,int y,int w,int h){
  if(!hwnd||w<=0||h<=0)return;
  RECT r{x,y,x+w,y+h};InvalidateRect(hwnd,&r,FALSE);
}
static void failGPU(int panel){
  g_gpu[panel].reset();g_gpuActive[panel]=false;g_gpuFailed[panel]=true;
  OutputDebugStringA("[ReaNuage] Direct2D failed; display reverted to GDI for this session.\n");
}
static HDC g_frameDCs[2]{};
static HGDIOBJ g_frameOld[2]{};
static int g_frameW[2]{},g_frameH[2]{};
static DWORD g_lastFullPaint[2]{},g_lastControlPaint[2]{};
// Diagnostic switches are session-only. Defaults preserve normal operation.
static bool g_perfDisplay=true,g_perfMap=true,g_perfFeedback=true;
enum PerfBucket {PerfRun,PerfInput,PerfMixer,PerfChunk,PerfSelection,PerfFeedback,PerfFull,PerfLive,PerfBlit,PerfCount};
struct PerfStat {long long ticks=0,max=0;unsigned long long calls=0;};
static PerfStat g_perf[PerfCount]{};
struct MeterPerf {unsigned long long peakQueries=0,cacheHits=0,silentSkips=0,grDraws=0,grSkips=0,grQueries=0,grCacheHits=0,grBinds=0,grIdleSkips=0;unsigned long long meterTicks[3]{};};
static MeterPerf g_meterPerf{};
static long long perfNow(){LARGE_INTEGER t{};QueryPerformanceCounter(&t);return t.QuadPart;}
struct PerfScope {
  PerfBucket bucket;long long start;
  explicit PerfScope(PerfBucket b):bucket(b),start(perfNow()){}
  ~PerfScope(){const auto d=perfNow()-start;auto& p=g_perf[bucket];p.ticks+=d;p.max=std::max(p.max,d);++p.calls;}
};
static bool g_livePaintPending[2]{};
static void releaseFrameBuffer(int panel){
  if(panel<0||panel>=2)return;
  g_gpu[panel].reset();g_gpuActive[panel]=false;
  if(g_frameDCs[panel]){
    if(g_frameOld[panel])SelectObject(g_frameDCs[panel],g_frameOld[panel]);
    DeleteDC(g_frameDCs[panel]);g_frameDCs[panel]=nullptr;
    g_frameOld[panel]=nullptr;
  }
  if(g_frameBuffers[panel]){DeleteObject(g_frameBuffers[panel]);g_frameBuffers[panel]=nullptr;}
  g_frameW[panel]=g_frameH[panel]=0;
  g_lastFullPaint[panel]=g_lastControlPaint[panel]=0;g_livePaintPending[panel]=false;
}
static int g_bank = 0;  // zero-based first strip in common 16-channel bank
static bool g_channelBankMode=true;
static unsigned g_channelTypes=0;
static bool g_channelAllVisible=false;
static int g_channelAgent=0;
static ReaProject* g_channelViewProject=nullptr;
using ChannelVisibility=std::vector<std::pair<std::string,bool>>;
static ChannelVisibility g_agentVisibility;
struct ChannelReturnView {int agent,bank;ChannelVisibility visibility;};
static std::vector<ChannelReturnView> g_channelHistory;
static constexpr int ExpandOp=86,ExpandAgent=5;
static void forgetChannelAgents(){
 g_channelAgent=0;g_agentVisibility.clear();g_channelHistory.clear();
}
static void (*channelViewAdjustWindows)(bool)=nullptr;
static double (*channelViewPlayPos)(ReaProject*)=nullptr;
static int (*channelViewInstrument)(MediaTrack*)=nullptr;
static MediaItem_Take* (*channelViewActiveTake)(MediaItem*)=nullptr;
static bool (*channelViewTakeIsMIDI)(MediaItem_Take*)=nullptr;
static PCM_source* (*channelViewTakeSource)(MediaItem_Take*)=nullptr;
static int (*channelViewSourceChannels)(PCM_source*)=nullptr;
static void (*channelViewLoop)(ReaProject*,bool,bool,double*,double*,bool)=nullptr;
static void* g_surfaceControlContext=nullptr;
static void (*g_surfaceControl)(void*,int)=nullptr;
enum NuageRack {RackRouting,RackPre,RackInserts,RackEQ,RackStrip,RackSends,RackCues,RackVCA,RackCount};
struct UnitFocus {bool active=false;int rack=-1,page=0;MediaTrack* track=nullptr;std::string guid;bool eqQ[4]{},eqType[4]{};};
static UnitFocus g_unitFocus[2];
namespace PluginEdit { static bool active(int);static int count(int);static int current(int);static void setPage(int,int);static void close(int,bool);static int target(int);static void choose(int); }
static bool unitFocused(int unit){return unit>=0&&unit<2&&g_unitFocus[unit].active;}
static int g_focusOwner=-1;
static bool g_channelSettings=false;
static bool g_flip=false;
static int g_openRack=-1; // shared across both aligned MixConsole banks
static bool g_stripMode=false;
static int g_stripPage=0;
static int g_evoDynPage=0;
static int g_evoDynFamily=0; // Comp, Lim, Gate; each owns four inline pages
static int evoDynRole(int page){static constexpr int roles[]={1,4,0};return roles[std::clamp(page,0,2)];}
static bool g_routingMode=false,g_rackPreviewMode=false,g_insertMode=false,g_vcaMode=false;
static int g_insertPage=0,g_vcaPage=0;
static int g_previewRack=RackPre;
static int g_routingPage=0;
static const char* g_rackNames[RackCount]={"Path","Filters","Inserts","EQ","Dynamics","Aux 1-8","Aux 9-12","VCA"};
static int rackSlots(int rack){return rack==RackRouting?9:rack==RackPre?6:rack==RackEQ?4:rack==RackStrip?6:rack==RackSends||rack==RackInserts?8:rack==RackCues||rack==RackVCA?4:1;}
// Shared rack geometry stays aligned with the physical eight-channel banks.
static constexpr int NuageRackTop=10;
static constexpr int NuageMixNameY=370;
static constexpr int NuageStereoMixNameY=433;
static constexpr int NuageNameSectionH=30;
static constexpr int NuageSurroundPanSize=72,NuageStereoPanSize=25;
static constexpr int NuageRackUnfoldMS=170;
static int g_mixerSplitOffset=0; // Shared design-coordinate preference for both banks.
static int g_mixSplitY[2]{},g_mixMeterY[2]{};
static DWORD g_rackUnfoldStart=0;
static bool g_rackUnfoldFinished[2]{true,true};
static constexpr int NuageEQGraphH=60;
static constexpr int NuageEQFieldH=17;
static constexpr int NuageEQBandH=4*NuageEQFieldH;
static_assert(NuageRackTop+20+NuageEQGraphH+4*NuageEQBandH<=NuageMixNameY-5,"Expanded EQ must fit above meter section");
static_assert(NuageSurroundPanSize<88,"Keep the surround plot compact");
// Use identical design coordinates for painting and mouse hit-testing.
static int stripRowHeight(int slot){return 20+(g_stripMode&&slot==g_stripPage?130:0);}
static int rackRowTop(int rack,int slot){
  int y=0;for(int i=0;i<slot;++i)y+=rack==RackStrip?stripRowHeight(i):rack==RackEQ?NuageEQBandH:rack==RackCues?40:21;return y;
}
static int rackRowHeight(int rack,int slot){return rack==RackStrip?stripRowHeight(slot):rack==RackEQ?NuageEQBandH:rack==RackCues?40:21;}
static int rackContentHeight(int rack){return rackRowTop(rack,rackSlots(rack))+(rack==RackEQ?NuageEQGraphH:0);}
// Expanded EQ occupies the existing upper zone, never the meter/pan zone.
static bool rackHeaderVisible(int rack){if(g_openRack==RackEQ)return rack==RackEQ;if(g_openRack==RackStrip&&g_stripMode)return rack<=RackStrip;return true;}
static double rackUnfoldFraction(DWORD now=GetTickCount()){
  if(!g_rackUnfoldStart||g_openRack<0)return 1.;
  const double t=std::clamp(double(DWORD(now-g_rackUnfoldStart))/NuageRackUnfoldMS,0.,1.);
  const double remaining=1.-t;return 1.-remaining*remaining*remaining;
}
static int rackRevealHeight(int rack,double fraction){
  return (int)std::lround(rackContentHeight(rack)*fraction);
}
static int rackHeaderTop(int rack,double fraction=1.){
  if(g_openRack==RackEQ&&rack==RackEQ)return NuageRackTop;
  return NuageRackTop+rack*20+(g_openRack>=0&&g_openRack<rack?rackRevealHeight(g_openRack,fraction):0);
}
static int defaultMixNameY(bool compactStereo){return compactStereo?NuageStereoMixNameY:NuageMixNameY;}
static int minMixNameY(){
  int bottom=NuageRackTop;
  for(int r=0;r<RackCount;++r)if(rackHeaderVisible(r))
    bottom=std::max(bottom,rackHeaderTop(r)+(g_openRack==r?20+rackContentHeight(r):18));
  return std::max(180,bottom+6);
}
static int maxMixNameY(bool compactStereo){
  // Keep at least 80 design pixels for the actual peak meters, even at
  // maximum rack height. The encoder area and nameplate height stay fixed.
  return 690-25-NuageNameSectionH-30-(compactStereo?NuageStereoPanSize:NuageSurroundPanSize)-12-80;
}
static int mixNameY(bool compactStereo){
  return std::clamp(defaultMixNameY(compactStereo)+g_mixerSplitOffset,minMixNameY(),maxMixNameY(compactStereo));
}
static int rackHit(int y,int height){
  if(height<1)return -1;
  auto Y=[height](int p){return (int)std::lround(p*height/768.0);};
  for(int r=0;r<RackCount;++r){
    if(!rackHeaderVisible(r))continue;
    const int top=rackHeaderTop(r);
    if(y>=Y(top)&&y<Y(top+18))return r;
  }
  return -1;
}
static void redrawNuageRacks(){for(HWND w:g_windows)if(w)InvalidateRect(w,nullptr,FALSE);}
static void openNuageRack(int rack){
  if(g_openRack!=rack){
    g_rackUnfoldStart=rack>=0?GetTickCount():0;
    for(bool& done:g_rackUnfoldFinished)done=rack<0;
  }
  g_openRack=rack;redrawNuageRacks();
}
static int g_panPage = 0;          // Nuage surround pages 1..8 plus immersive elevation
static bool g_panMode = true;     // The initial MCU encoder assignment
static bool g_eqMode = false;     // MCU EQ assignment, also owns filters graph
static bool g_filterMode = false; // Nuage Pre knobset
static int g_prePage=0;
static bool g_auxMode=false;     // MCU Aux sends 1..8
static bool g_cueMode=false;
static int g_auxPage=0;         // 8 send pages or 4 cue pages
static int g_eqPage = 0;         // 0..7: Gain, Frequency/Q per band
static bool g_inlineEQQ[2][8][4]{};
static bool isAltHeld();
static int inlineEQBand(){return g_eqPage%4;}
static bool inlineEQFreqPage(){return isAltHeld();}
static int inlineEQField(int,int){return isAltHeld()?1:0;}
static const char* eqFieldSuffix(int field){static const char* s[]={"Gain","Frequency","Type","Q"};return s[field];}
static const char* eqFieldLabel(int field){static const char* s[]={"GAIN","FREQ","TYPE","Q"};return s[field];}
static bool g_altHeld[3]{},g_altUsed[3]{},g_shiftHeld[3]{},g_ctrlHeld[3]{};
// Sample keyboard modifiers once per surface Run, rather than querying
// Windows for every encoder cell, graph, or motor feedback value.
struct KeyboardModifiers {bool shift=false,ctrl=false,alt=false;};
static KeyboardModifiers g_keyboardMods{};
static bool updateKeyboardModifiers(){
  const KeyboardModifiers next{
    (GetAsyncKeyState(VK_SHIFT)&0x8000)!=0,
    (GetAsyncKeyState(VK_CONTROL)&0x8000)!=0,
    (GetAsyncKeyState(VK_MENU)&0x8000)!=0};
  const bool changed=next.shift!=g_keyboardMods.shift||next.ctrl!=g_keyboardMods.ctrl||next.alt!=g_keyboardMods.alt;
  g_keyboardMods=next;return changed;
}
static bool isShiftHeld(){return g_keyboardMods.shift||g_shiftHeld[0]||g_shiftHeld[1]||g_shiftHeld[2];}
static bool isCtrlHeld(){return g_keyboardMods.ctrl||g_ctrlHeld[0]||g_ctrlHeld[1]||g_ctrlHeld[2];}
static bool selectionShift(){return isShiftHeld();}
static bool selectionCtrl(){return isCtrlHeld();}
static DWORD g_altStart[3]{};
static bool g_altLatched=false;
static constexpr DWORD AltTapMs=250;
// Keep MCU-only physical ALT for latch detection. Both momentary sources
// participate in assignments, banking and fader unity reset.
static bool isAltPhysical(){return g_altHeld[0]||g_altHeld[1]||g_altHeld[2];}
static bool isAltMomentary(){return isAltPhysical()||g_keyboardMods.alt;}
static bool isAltHeld(){return g_altLatched||isAltMomentary();}
static void markAltUsed(){for(int i=0;i<3;++i)if(g_altHeld[i])g_altUsed[i]=true;}
// One canonical page/selector description drives direct access and MIDI LEDs.
struct KnobsetInfo {int* page;int count,selector;};
// Remember the physical selector used to enter the current assignment.
// PRE and DYN have two possible entry chords; do not force their LEDs
// onto a different button when ALT is released.
static int g_assignmentSelector=0x2A;
// Shared physical and touchscreen assignment path.
static void assignSurfaceRack(int rack,int selector,int source=-1,int dynFamily=0){
  const int editor=PluginEdit::target(source);
  if(editor>=0)PluginEdit::close(editor,true);
  g_routingMode=rack==RackRouting;g_vcaMode=rack==RackVCA;
  g_insertMode=rack==RackInserts;g_stripMode=rack==RackStrip;
  g_auxMode=rack==RackSends||rack==RackCues;g_cueMode=rack==RackCues;
  g_filterMode=rack==RackPre;g_eqMode=rack==RackEQ;g_panMode=rack<0;
  g_rackPreviewMode=false;
  g_assignmentSelector=selector;
  if(rack==RackRouting)g_routingPage=0;
  else if(rack==RackVCA)g_vcaPage=0;
  else if(rack==RackInserts)g_insertPage=0;
  else if(rack==RackStrip){g_evoDynFamily=std::clamp(dynFamily,0,2);g_stripPage=evoDynRole(g_evoDynFamily);g_evoDynPage=0;}
  else if(g_auxMode)g_auxPage=0;
  else if(rack==RackPre)g_prePage=0;
  else if(rack==RackEQ){g_eqPage=0;std::memset(g_inlineEQQ,0,sizeof(g_inlineEQQ));}
  else g_panPage=0;
  for(int u=0;u<2;++u)if(unitFocused(u)){auto& f=g_unitFocus[u];f.rack=rack;f.page=rack==RackCues?1:0;if(rack==RackEQ){std::memset(f.eqQ,0,sizeof(f.eqQ));std::memset(f.eqType,0,sizeof(f.eqType));}}
  openNuageRack(rack);
}
static int currentInlineRack(){
  return g_routingMode?RackRouting:g_vcaMode?RackVCA:g_insertMode?RackInserts:g_stripMode?RackStrip:g_auxMode?(g_cueMode?RackCues:RackSends):g_filterMode?RackPre:g_eqMode?RackEQ:-1;
}
static EvoSelectors::Mode evoActiveMode(int unit=-1){
  using M=EvoSelectors::Mode;
  if(PluginEdit::active(unit))return M::Plugin;
  const int rack=unitFocused(unit)?g_unitFocus[unit].rack:currentInlineRack();
  switch(rack){
    case -1:return M::Pan;
    case RackRouting:return M::Path;
    case RackEQ:return M::EQ;
    case RackPre:return M::Filters;
    case RackSends:return M::Aux;
    case RackCues:return M::AuxB;
    case RackInserts:return M::Plugin;
    case RackStrip:return g_evoDynFamily==0?M::Comp:g_evoDynFamily==1?M::Lim:M::Gate;
    default:return M::Other;
  }
}
static KnobsetInfo activeKnobset(int unit=-1){
  if(unitFocused(unit)){
    auto& f=g_unitFocus[unit];const int r=f.rack;
    const int sel=r==RackRouting||r==RackPre?0x28:r==RackVCA||r==RackStrip?0x2D:r==RackInserts?0x2B:r==RackSends||r==RackCues?0x29:r==RackEQ?0x2C:0x2A;
    const int count=r==RackInserts||r==RackSends||r==RackCues?2:1;
    return {&f.page,count,sel};
  }
  if(g_routingMode)return {&g_routingPage,2,0x28};
  if(g_vcaMode)return {&g_vcaPage,4,0x2D};
  if(g_insertMode)return {&g_insertPage,16,0x2B};
  if(g_stripMode)return {&g_evoDynPage,g_evoDynFamily==1?2:4,0x2D};
  if(g_auxMode)return {&g_auxPage,6,0x29};
  if(g_filterMode)return {&g_prePage,3,0x28};
  if(g_eqMode)return {&g_eqPage,4,0x2C};
  if(g_panMode)return {&g_panPage,4,0x2A};
  return {nullptr,0,-1};
}
// Page commands, like knobset selectors, are surface-global. Inline and
// focused layouts have different page counts, so validate them separately.
static bool selectKnobsetAbsolutePage(int page,int source=-1){
  const int editor=PluginEdit::target(source);
  if(editor>=0){PluginEdit::setPage(editor,page);return true;}
  bool handled=false;
  auto select=[&](KnobsetInfo k){
    if(k.page&&page>=0&&page<k.count){*k.page=page;handled=true;}
  };
  select(activeKnobset());
  for(int u=0;u<2;++u)if(unitFocused(u))select(activeKnobset(u));
  if(handled)redrawNuageRacks();
  return handled;
}
static bool selectKnobsetPage(int key,int source=-1){return selectKnobsetAbsolutePage(key+(isShiftHeld()?8:0),source);}
static bool stepKnobsetPage(int delta,int source=-1){
  const int editor=PluginEdit::target(source);
  if(editor>=0){PluginEdit::setPage(editor,PluginEdit::current(editor)+delta);return true;}
  bool handled=false;
  auto step=[&](KnobsetInfo k){
    if(k.page&&k.count>0){*k.page=std::clamp(*k.page+delta,0,k.count-1);handled=true;}
  };
  step(activeKnobset());
  for(int u=0;u<2;++u)if(unitFocused(u))step(activeKnobset(u));
  if(handled)redrawNuageRacks();
  return handled;
}
static void pressEvoMode(EvoSelectors::Mode mode,int source){
  using M=EvoSelectors::Mode;
  if(mode==M::Other)return;
  const int editor=PluginEdit::target(source);
  if(mode==M::Plugin&&editor>=0){
    PluginEdit::setPage(editor,EvoSelectors::wrapPage(PluginEdit::current(editor),PluginEdit::count(editor),isAltHeld()));
    redrawNuageRacks();return;
  }
  if(editor<0&&mode==evoActiveMode()){
    auto cycle=[&](KnobsetInfo k){if(k.page)*k.page=EvoSelectors::wrapPage(*k.page,k.count,isAltHeld());};
    cycle(activeKnobset());
    for(int u=0;u<2;++u)if(unitFocused(u))cycle(activeKnobset(u));
    redrawNuageRacks();return;
  }
  int rack=-1,selector=0x2A,family=0;
  switch(mode){
    case M::Path:rack=RackRouting;selector=0x28;break;
    case M::EQ:rack=RackEQ;selector=0x2C;break;
    case M::Filters:rack=RackPre;selector=0x28;break;
    case M::Aux:rack=RackSends;selector=0x29;break;
    case M::AuxB:rack=RackCues;selector=0x29;break;
    case M::Comp:case M::Lim:case M::Gate:
      rack=RackStrip;selector=0x2D;family=mode==M::Comp?0:mode==M::Lim?1:2;break;
    case M::Plugin:rack=RackInserts;selector=0x2B;break;
    default:break;
  }
  if(mode!=M::Plugin)for(int u=0;u<2;++u)if(PluginEdit::active(u))PluginEdit::close(u,true);
  assignSurfaceRack(rack,selector,source,family);
}
static int knobsetLED(int note,int unit){
  if(note>=0x28&&note<=0x2D)return 0;
  const int editor=PluginEdit::target(unit);
  if(editor>=0&&(PluginEdit::active(unit)||unit<0||note==0x30||note==0x31||(note>=0x36&&note<=0x3D))){
    const int page=PluginEdit::current(editor),count=PluginEdit::count(editor);
    if(note==0x33||note==0x2B)return 127;
    if(note==0x30)return page>0?127:0;
    if(note==0x31)return page+1<count?127:0;
    if(note>=0x36&&note<=0x3D)return page%8==note-0x36?127:0;
    return 0;
  }
  if(note==0x32)return g_flip?127:0;
  if(note==0x33)return unitFocused(unit)?127:0;
  const auto k=activeKnobset(unit);
  if(note==0x30||note==0x31){
    const auto canStep=[&](KnobsetInfo info){
      return info.page&&(note==0x30?*info.page>0:*info.page+1<info.count);
    };
    // Each QCon shows its own page bounds. Transport controls the shared
    // paging commands, so advertise a step if either active map can move.
    if(unit<0)return (canStep(k)||(unitFocused(g_focusOwner)&&canStep(activeKnobset(g_focusOwner))))?127:0;
    return canStep(k)?127:0;
  }
  if(note>=0x36&&note<=0x3D&&k.page){
    // F1..F8 represent pages 1..8 and Shift+F1..F8 represent 9..16.
    // Always light the corresponding physical button at full brightness.
    return (*k.page%8)==note-0x36?127:0;
  }
  return 0;
}


using CountTracks_t = int (*)(ReaProject*);
using GetTrack_t = MediaTrack* (*)(ReaProject*, int);
using GetTrackName_t = bool (*)(MediaTrack*, char*, int);
using GetTrackColor_t = int (*)(MediaTrack*);
using GetMasterTrack_t = MediaTrack* (*)(ReaProject*);
using GetTrackNumSends_t = int (*)(MediaTrack*,int);
using GetTrackSendInfo_Value_t = double (*)(MediaTrack*,int,int,const char*);
using SetTrackSendInfo_Value_t = bool (*)(MediaTrack*,int,int,const char*,double);
using GetSetTrackSendInfo_t = void* (*)(MediaTrack*,int,int,const char*,void*);
using ProjectConfigOffset_t = int (*)(const char*,int*);
using ProjectConfigAddress_t = void* (*)(ReaProject*,int);
using GetConfigVar_t = void* (*)(const char*,int*);
using GetParentTrack_t = MediaTrack* (*)(MediaTrack*);
using GetTrackStateChunk_t = bool (*)(MediaTrack*,char*,int,bool);
using GetTrackUIPeak_t = double (*)(MediaTrack*, int);
using GetMediaTrackInfo_Value_t = double (*)(MediaTrack*, const char*);
using GetSelectedTrack_t = MediaTrack* (*)(ReaProject*, int);
using TrackFX_GetCount_t = int (*)(MediaTrack*);
using TrackFX_GetNumParams_t = int (*)(MediaTrack*, int);
using TrackFX_GetFXName_t = bool (*)(MediaTrack*,int,char*,int);
using SetTrackSelected_t = void (*)(MediaTrack*,bool);
using SetOnlyTrackSelected_t = void (*)(MediaTrack*);
using TrackFX_GetParamName_t = bool (*)(MediaTrack*, int, int, char*, int);
using TrackFX_GetParamNormalized_t = double (*)(MediaTrack*, int, int);
using TrackFX_GetFormattedParamValue_t = bool (*)(MediaTrack*, int, int, char*, int);

static CountTracks_t apiCountTracks{};
static GetTrack_t apiGetTrack{};
static GetTrackName_t apiGetTrackName{};
static GetTrackColor_t apiGetTrackColor{};
using GetInputChannelName_t=const char* (*)(int);
static GetInputChannelName_t apiInputChannelName{};
static int (*apiNumAudioInputs)()=nullptr;
static int (*apiCreateSend)(MediaTrack*,MediaTrack*)=nullptr;
static bool (*apiRemoveSend)(MediaTrack*,int,int)=nullptr;
static bool (*apiValidatePtr2)(ReaProject*,void*,const char*)=nullptr;
static void (*apiUndoBegin)(ReaProject*)=nullptr;
static void (*apiUndoEnd)(ReaProject*,const char*,int)=nullptr;
static int (*apiProjectChangeCount)(ReaProject*)=nullptr;
static GUID* (*apiFXGUID)(MediaTrack*,int)=nullptr;
using GetThemeColor_t=int (*)(const char*,int);
static GetThemeColor_t apiThemeColor{};
static GetMasterTrack_t apiGetMasterTrack{};
static int (*apiMasterVisibility)()=nullptr;
static GetTrackNumSends_t apiSendCount{};
static GetTrackSendInfo_Value_t apiSendValue{};
static SetTrackSendInfo_Value_t apiSetSendValue{};
static bool (*apiSendUIRead)(MediaTrack*,int,double*,double*)=nullptr;
static bool (*apiSendUIMute)(MediaTrack*,int,bool*)=nullptr;
static bool (*apiToggleSendUIMute)(MediaTrack*,int)=nullptr;
static bool (*apiSendUIVol)(MediaTrack*,int,double,int)=nullptr;
static bool (*apiSendUIPan)(MediaTrack*,int,double,int)=nullptr;
static GetSetTrackSendInfo_t apiGetSetSendInfo{};
static ProjectConfigOffset_t apiProjectConfigOffset{};
static ProjectConfigAddress_t apiProjectConfigAddress{};
static GetConfigVar_t apiGetConfigVar{};
static GetParentTrack_t apiGetParentTrack{};
static GetTrackStateChunk_t apiGetTrackStateChunk{};
static GetTrackUIPeak_t apiGetTrackUIPeak{};
static GetMediaTrackInfo_Value_t apiGetVal{};
static SetOnlyTrackSelected_t apiSetOnlySelected{};
static bool (*apiTrackUIVolPan)(MediaTrack*,double*,double*)=nullptr;
static bool (*apiTrackUIPan)(MediaTrack*,double*,double*,int*)=nullptr;
static double (*apiSetTrackUIPan)(MediaTrack*,double,bool,bool,int)=nullptr;
static double (*apiSetTrackUIWidth)(MediaTrack*,double,bool,bool,int)=nullptr;
static double surfaceVolume(MediaTrack* tr){
 if(!tr)return 1.;
 double vol=1.,pan=0.;
 if(apiTrackUIVolPan&&apiTrackUIVolPan(tr,&vol,&pan))return vol;
 return apiGetVal?apiGetVal(tr,"D_VOL"):1.;
}
static GetSelectedTrack_t apiGetSelectedTrack{};
static TrackFX_GetCount_t apiFXCount{};
static TrackFX_GetNumParams_t apiFXNumParams{};
static TrackFX_GetFXName_t apiFXGetName{};
static unsigned int (*apiGroupLow)(MediaTrack*,const char*,unsigned int,unsigned int)=nullptr;
static unsigned int (*apiGroupHigh)(MediaTrack*,const char*,unsigned int,unsigned int)=nullptr;
static bool (*apiProjectString)(ReaProject*,const char*,char*,bool)=nullptr;
static bool (*apiTrackString)(MediaTrack*,const char*,char*,bool)=nullptr;
static bool (*apiFXGetEnabled)(MediaTrack*,int)=nullptr;
static void (*apiFXSetEnabled)(MediaTrack*,int,bool)=nullptr;
static bool (*apiFXGetOpen)(MediaTrack*,int)=nullptr;
static void (*apiFXShow)(MediaTrack*,int,int)=nullptr;
static bool (*apiFXSetConfig)(MediaTrack*,int,const char*,const char*)=nullptr;
static bool (*apiEnumFX)(int,const char**,const char**)=nullptr;
static int (*apiFXAdd)(MediaTrack*,const char*,bool,int)=nullptr;
static bool (*apiFXDelete)(MediaTrack*,int)=nullptr;
static void (*apiFXCopy)(MediaTrack*,int,MediaTrack*,int,bool)=nullptr;
using TrackFX_GetNamedConfigParm_t=bool (*)(MediaTrack*,int,const char*,char*,int);
using TrackFX_GetIOSize_t=int (*)(MediaTrack*,int,int*,int*);
static TrackFX_GetNamedConfigParm_t apiFXNamedConfig{};
static TrackFX_GetIOSize_t apiFXIOSize{};
static SetTrackSelected_t apiSetTrackSelected{};
static TrackFX_GetParamName_t apiFXName{};
static TrackFX_GetParamNormalized_t nativeFXNormalized{};
static TrackFX_GetFormattedParamValue_t nativeFXFormatted{};
static TrackFX_GetParamNormalized_t apiFXNormalized{};
static TrackFX_GetFormattedParamValue_t apiFXFormatted{};
static TrackEnvelope* (*fxReadEnvelope)(MediaTrack*,int,int,bool)=nullptr;
static int (*fxEnvelopeUIState)(TrackEnvelope*)=nullptr;
static int (*fxEnvelopeEvaluate)(TrackEnvelope*,double,double,int,double*,double*,double*,double*)=nullptr;
static double (*fxPlayPosition)()=nullptr;
static double (*fxCursorPosition)()=nullptr;
static int (*fxPlayState)()=nullptr;
static bool (*fxFormatNormalized)(MediaTrack*,int,int,double,char*,int)=nullptr;
static int (*fxEnvelopeScale)(TrackEnvelope*)=nullptr;
static double (*fxScaleFromEnvelope)(int,double)=nullptr;
static bool (*fxEnvelopeString)(TrackEnvelope*,const char*,char*,bool)=nullptr;
static int (*fxGlobalMode)()=nullptr;
namespace AutomationPanel { static int currentMode(); }
static double (*fxNativeRaw)(MediaTrack*,int,int,double*,double*)=nullptr;
static bool fxAutomationValue(MediaTrack* tr,int fx,int param,double& value){
 if(!tr||fx<0||param<0||!fxReadEnvelope||!fxEnvelopeUIState||!fxEnvelopeEvaluate||!fxPlayState)return false;
 if(AutomationPanel::currentMode()==5)return false;
 TrackEnvelope* env=fxReadEnvelope(tr,fx,param,false);if(!env)return false;
 const int state=fxEnvelopeUIState(env);
 // Live write/preview and modulation are better represented by the actual
 // plugin parameter. Evaluate only when REAPER reports envelope readback.
 if(!(state&1)||(state&2))return false;
 if(fxEnvelopeString){char active[16]{};if(fxEnvelopeString(env,"ACTIVE",active,false)&&active[0]=='0')return false;}
 const int playing=fxPlayState();double time=0.;
 if(playing&1){if(!fxPlayPosition)return false;time=fxPlayPosition();}
 else {if(!fxCursorPosition)return false;time=fxCursorPosition();}
 double raw=0.;fxEnvelopeEvaluate(env,time,0.,0,&raw,nullptr,nullptr,nullptr);
 if(fxEnvelopeScale&&fxScaleFromEnvelope)raw=fxScaleFromEnvelope(fxEnvelopeScale(env),raw);
 // VST parameters use normalized bounds. For native parameters with
 // non-unit ranges, convert their envelope-domain value to normalized.
 double lo=0.,hi=1.;if(fxNativeRaw)fxNativeRaw(tr,fx,param,&lo,&hi);
 if(!std::isfinite(raw)||!std::isfinite(lo)||!std::isfinite(hi)||hi<=lo)return false;
 value=std::clamp((raw-lo)/(hi-lo),0.,1.);return true;
}
static bool surfaceReaEQ(MediaTrack* tr,int fx);
static int reaConfig(MediaTrack* tr,int fx,const char* key,int band);
static bool (*reaGetEQParam)(MediaTrack*,int,int,int*,int*,int*,double*)=nullptr;
static int reaActualType(MediaTrack* tr,int fx,int band){
 int type=-1,ordinal=-1,param=-1;double val=0.;
 if(reaGetEQParam&&reaGetEQParam(tr,fx,band*3,&type,&ordinal,&param,&val))return type;
 switch(reaConfig(tr,fx,"BANDTYPE",band)){
 case 0:return 1;case 8:return 2;case 1:return 4;case 4:return 0;case 3:return 5;default:return -1;
 }
}
static constexpr int reaEnableBase=100000,reaTypeBase=100010,reaPhase=100020,reaGlobal=100021,reaTrim=100022;
static double reaGainToNorm(double db){double a=std::pow(10.,db/20.);return a<=1?a/2:(a+2)/6;}
static double reaNormToDB(double n){return 20*std::log10(std::max(1e-12,n<=.5?n*2:n*6-2));}
static bool reaGainParam(int p){return p>=0&&p<12&&p%3==1;}
static bool reaVirtual(int p){return p>=reaEnableBase&&p<=reaTrim;}
static double reaVirtualRead(MediaTrack* tr,int fx,int p);
static bool reaSurfaceWrite(MediaTrack* tr,int fx,int p,double v);
static double effectiveFXNormalized(MediaTrack* tr,int fx,int p){
 if(surfaceReaEQ(tr,fx)){
  if(reaVirtual(p))return reaVirtualRead(tr,fx,p);
  if(reaGainParam(p))return std::clamp((reaNormToDB(nativeFXNormalized(tr,fx,p))+24.)/48.,0.,1.);
 }
 double v=0.;if(fxAutomationValue(tr,fx,p,v))return v;
 return nativeFXNormalized?nativeFXNormalized(tr,fx,p):0.;
}
static bool effectiveFXFormatted(MediaTrack* tr,int fx,int p,char* buf,int size){
 if(surfaceReaEQ(tr,fx)){
  if(reaGainParam(p)){std::snprintf(buf,size,"%+.1f dB",reaNormToDB(nativeFXNormalized(tr,fx,p)));return true;}
  if(p>=reaTypeBase&&p<reaTypeBase+4){const char* names[]={"Bell","Shelf","Pass"};std::snprintf(buf,size,"%s",names[std::clamp((int)std::lround(reaVirtualRead(tr,fx,p)*2),0,2)]);return true;}
  if(reaVirtual(p)){std::snprintf(buf,size,"%s",reaVirtualRead(tr,fx,p)>.5?"ON":"OFF");return true;}
 }
 double v=0.;if(fxFormatNormalized&&fxAutomationValue(tr,fx,p,v)&&fxFormatNormalized(tr,fx,p,v,buf,size))return true;
 return nativeFXFormatted&&nativeFXFormatted(tr,fx,p,buf,size);
}
static double effectiveFXRaw(MediaTrack* tr,int fx,int p,double* lo,double* hi){
 double mn=0.,mx=1.;double raw=fxNativeRaw?fxNativeRaw(tr,fx,p,&mn,&mx):0.;
 if(lo)*lo=mn;if(hi)*hi=mx;
 double v=0.;if(fxAutomationValue(tr,fx,p,v))return mn+v*(mx-mn);
 return raw;
}

// Each QCon has an independent MCU MIDI input and output port.
using GetNumMIDIInputs_t = int (*)();
using GetNumMIDIOutputs_t = int (*)();
using GetMIDIInputName_t = bool (*)(int,char*,int);
using GetMIDIOutputName_t = bool (*)(int,char*,int);
static GetNumMIDIInputs_t apiMIDIInputs{};
static GetNumMIDIOutputs_t apiMIDIOutputs{};
static GetMIDIInputName_t apiMIDIInputName{};
static GetMIDIOutputName_t apiMIDIOutputName{};
using CreateMIDIInput_t = midi_Input* (*)(int);
using CreateMIDIOutput_t = midi_Output* (*)(int,bool,int*);
using CSurf_OnVolumeChange_t = double (*)(MediaTrack*,double,bool);
using CSurf_OnMuteChange_t = bool (*)(MediaTrack*,int);
using CSurf_OnSoloChange_t = bool (*)(MediaTrack*,int);
using CSurf_OnSelectedChange_t = bool (*)(MediaTrack*,int);
using GetTrackAutomationMode_t = int (*)(MediaTrack*);
using SetTrackAutomationMode_t = void (*)(MediaTrack*,int);
using DB2SLIDER_t = double (*)(double);
using SLIDER2DB_t = double (*)(double);
using DB2VAL_t = double (*)(double);
using VAL2DB_t = double (*)(double);
using CSurf_OnPanChange_t = double (*)(MediaTrack*,double,bool);
using SetMediaTrackInfo_Value_t = bool (*)(MediaTrack*,const char*,double);
using TrackFX_SetParamNormalized_t = bool (*)(MediaTrack*,int,int,double);
static CSurf_OnPanChange_t apiPanChange{};
static SetMediaTrackInfo_Value_t apiSetVal{};
static TrackFX_SetParamNormalized_t apiFXSetNormalized{};
using CSurf_OnPlay_t = void (*)();
using CSurf_OnStop_t = void (*)();
using CSurf_OnRecord_t = void (*)();
using CSurf_OnRewFwd_t = void (*)(int,int);
using CSurf_ScrubAmt_t = void (*)(double);
using GetSetRepeat_t = int (*)(int);
using GetPlayState_t = int (*)();
static CSurf_OnPlay_t apiPlay{};
static CSurf_OnStop_t apiStop{};
static CSurf_OnRecord_t apiRecord{};
static CSurf_OnRewFwd_t apiRewFwd{};
static CSurf_ScrubAmt_t apiScrubAmt{};
static GetSetRepeat_t apiRepeat{};
static GetPlayState_t apiPlayState{};
static double (*apiJogCursor)(ReaProject*)=nullptr;
static void (*apiJogLocate)(ReaProject*,double,bool,bool)=nullptr;
static void (*apiJogArrange)(ReaProject*,bool,int,int,double*,double*)=nullptr;
static double (*apiJogZoom)()=nullptr;
static int (*apiJogToggle)(int)=nullptr;
static void (*apiJogCommand)(int,int)=nullptr;
static KbdSectionInfo* (*apiTransportSection)(int)=nullptr;
static int (*apiTransportEnumAction)(KbdSectionInfo*,int,const char**)=nullptr;
namespace CRClick {static bool available();static bool on();static bool toggle();}
enum TransportExtra {ExtraPre,ExtraPost,ExtraPunchIn,ExtraPunchOut,ExtraSync,ExtraClick,ExtraCount};
static const int extraTransportNotes[ExtraCount]={0x54,0x55,0x57,0x58,0x5A,0x59};
static int g_preRollRecord=41819,g_postRoll=0,g_autoPunch=0,g_normalRecord=0,g_externalSync=0;
static void resolveExtraTransportActions(){
  g_autoPunch=g_normalRecord=g_externalSync=g_postRoll=0;
  if(!apiTransportSection||!apiTransportEnumAction)return;
  auto* section=apiTransportSection(0);if(!section)return;
  for(int i=0;i<50000;++i){
    const char* name=nullptr;const int id=apiTransportEnumAction(section,i,&name);
    if(id<=0)break;if(!name)continue;
    if(!std::strcmp(name,"Record: Set record mode to time selection auto-punch"))g_autoPunch=id;
    else if(!std::strcmp(name,"Record: Set record mode to normal"))g_normalRecord=id;
    else if(!std::strcmp(name,"Toggle external timecode synchronization"))g_externalSync=id;
    else if(!std::strcmp(name,"Pre-roll: Toggle pre-roll on record"))g_preRollRecord=id;
    else if(!std::strcmp(name,"Post-roll: Toggle post-roll on record")||!std::strcmp(name,"Post-roll: Toggle post-roll on recording"))g_postRoll=id;
  }
}
static int extraTransportAction(int extra){
  switch(extra){
    case ExtraPre:return g_preRollRecord;
    case ExtraPost:return g_postRoll;
    case ExtraPunchIn:case ExtraPunchOut:return g_autoPunch;
    case ExtraSync:return g_externalSync;
    case ExtraClick:return 0; // Dedicated CLICK track, not REAPER metronome.
    default:return 0;
  }
}
static bool extraTransportAvailable(int extra){
  if(extra==ExtraClick)return CRClick::available();
  const int id=extraTransportAction(extra);
  return apiJogCommand&&apiJogToggle&&id>0&&apiJogToggle(id)>=0&&
    ((extra!=ExtraPunchIn&&extra!=ExtraPunchOut)||g_normalRecord>0);
}
static bool extraTransportOn(int extra){if(extra==ExtraClick)return CRClick::on();return extraTransportAvailable(extra)&&apiJogToggle(extraTransportAction(extra))==1;}
static void toggleExtraTransport(int extra){
  if(!extraTransportAvailable(extra))return;
  if(extra==ExtraClick){CRClick::toggle();return;}
  // Changing recording modes during a pass is not a punch gesture.
  if((extra==ExtraPunchIn||extra==ExtraPunchOut)){
    if(apiPlayState&&(apiPlayState()&4))return;
    apiJogCommand(extraTransportOn(extra)?g_normalRecord:g_autoPunch,0);
  }else apiJogCommand(extraTransportAction(extra),0);
}
static bool handleExtraTransportNote(int note,bool down){
  for(int i=0;i<ExtraCount;++i)if(extraTransportNotes[i]==note){if(down)toggleExtraTransport(i);return true;}
  return false;
}
static void (*apiJogRefresh)(int)=nullptr;
static void (*apiJogUpdateArrange)()=nullptr;
static void (*apiJogRefreshToolbar)(int)=nullptr;
static bool g_stationaryCursor=true;
static int g_stationaryAction=0;
static bool g_stationaryHook=false,g_stationaryToggleHook=false,g_stationaryAccel=false;
static gaccel_register_t g_stationaryRegistration{};
// Shared wheel state, independent of the surface instance or display.
enum class WheelMode { Jog, Zoom, Scroll, Shuttle, Move, Volume, Select, FadeIn, FadeOut, TrimHead, TrimTail, ObjectSelect, RangeSelect, AutoSelect, Split };
static WheelMode g_wheelMode=WheelMode::Jog;
static unsigned g_wheelRevision=0;
static ReaProject* (*apiWheelProject)(int,char*,int)=nullptr;
static int (*wheelSelectedCount)(ReaProject*)=nullptr;
static MediaItem* (*wheelSelectedItem)(ReaProject*,int)=nullptr;
static int (*wheelTrackItemCount)(MediaTrack*)=nullptr;
static MediaItem* (*wheelTrackItem)(MediaTrack*,int)=nullptr;
static double (*wheelItemValue)(MediaItem*,const char*)=nullptr;
static bool (*wheelSetItemValue)(MediaItem*,const char*,double)=nullptr;
static void (*wheelSetItemSelected)(MediaItem*,bool)=nullptr;
static MediaItem* (*wheelSplitItem)(MediaItem*,double)=nullptr;
static bool (*wheelNudge)(ReaProject*,int,int,int,double,bool,int)=nullptr;
static double (*wheelSnap)(ReaProject*,double)=nullptr;
static void* (*wheelTrackInfo)(MediaTrack*,const char*,void*)=nullptr;
static MediaTrack* (*wheelItemTrack)(MediaItem*)=nullptr;
static bool (*wheelMoveToTrack)(MediaItem*,MediaTrack*)=nullptr;
static bool g_wheelRangeTool=false,g_wheelAutoSelect=false,g_wheelRangeActive=false;
static ReaProject* g_rangeProject=nullptr;
static double g_rangeAnchor=0.0;
struct WheelRangeTrack {MediaTrack* track;std::string guid;std::string original;};
static std::vector<WheelRangeTrack> g_rangeTracks;
static bool g_wheelInternal=false;
static ReaProject* g_wheelUndoProject=nullptr;
static WheelMode g_wheelUndoMode=WheelMode::Jog;
static ULONGLONG g_wheelUndoAt=0;
#include "reavo_edge_edit.h"
static ReaVoEdgeEdit::Choice g_editEdgeChoice=ReaVoEdgeEdit::Choice::Clip;
struct EdgeItem {MediaItem* item=nullptr;std::string guid;};
static ReaProject* g_edgeProject=nullptr;
static WheelMode g_edgeMode=WheelMode::Jog;
static std::vector<EdgeItem> g_edgeTargets;
static std::vector<MediaItem*> g_edgeOriginalSelection;
static bool (*wheelItemString)(MediaItem*,const char*,char*,bool)=nullptr;
static void refreshWheelActions();
static const char* edgeEditStatus(){
 if(g_edgeProject){
  switch(g_edgeMode){case WheelMode::FadeIn:return "FADE HEAD";case WheelMode::FadeOut:return "FADE TAIL";
   case WheelMode::TrimHead:return "TRIM HEAD";case WheelMode::TrimTail:return "TRIM TAIL";default:break;}
 }
 return g_editEdgeChoice==ReaVoEdgeEdit::Choice::Head?"HEAD":g_editEdgeChoice==ReaVoEdgeEdit::Choice::Tail?"TAIL":"";
}
static const char* wheelEditName(WheelMode m){
  switch(m){case WheelMode::Move:return "ReaNuage: Move items";case WheelMode::Volume:return "ReaNuage: Item gain";
    case WheelMode::FadeIn:return "ReaNuage: Fade in";case WheelMode::FadeOut:return "ReaNuage: Fade out";
    case WheelMode::TrimHead:return "ReaNuage: Trim head";case WheelMode::TrimTail:return "ReaNuage: Trim tail";
    case WheelMode::Split:return "ReaNuage: Split items";default:return "ReaNuage: Wheel edit";}
}
static ReaProject* wheelProject(){return apiWheelProject?apiWheelProject(-1,nullptr,0):nullptr;}
// Phase 1: native Control Room discovery only. Never change signal routing,
// levels, mutes, FX, envelopes or native track visibility during discovery.
#include "evo_cr_layout.h"
namespace CRNative {
static constexpr const char* roleKey="P_EXT:ReaNuage_CR_Role";
struct RoleSpec{const char* name;const char* role;const char* parent;};
static const RoleSpec specs[]={
  {"Control Room","ROOT",""},
  {"Sources","SOURCES","ROOT"},
  {"Mix Sources","MIX_SOURCES","SOURCES"},
  {"Mix Source 01","MIX_SOURCE_1","MIX_SOURCES"},
  {"Mix Source 02","MIX_SOURCE_2","MIX_SOURCES"},
  {"Mix Source 03","MIX_SOURCE_3","MIX_SOURCES"},
  {"Mix Source 04","MIX_SOURCE_4","MIX_SOURCES"},
  {"Mix Source 05","MIX_SOURCE_5","MIX_SOURCES"},
  {"Mix Source 06","MIX_SOURCE_6","MIX_SOURCES"},
  {"Mix Source 07","MIX_SOURCE_7","MIX_SOURCES"},
  {"Mix Source 08","MIX_SOURCE_8","MIX_SOURCES"},
  {"Cues","CUES","SOURCES"},
  {"Cue 01","CUE_1","CUES"},
  {"Cue 02","CUE_2","CUES"},
  {"Cue 03","CUE_3","CUES"},
  {"Cue 04","CUE_4","CUES"},
  {"Ext Sources","EXT_SOURCES","SOURCES"},
  {"Ext PC","EXT_PC","EXT_SOURCES"},
  {"Aux","EXT_AUX","EXT_SOURCES"},
  {"","EXT_3","EXT_SOURCES"},
  {"","EXT_4","EXT_SOURCES"},
  {"","EXT_5","EXT_SOURCES"},
  {"","EXT_6","EXT_SOURCES"},
  {"Talkback","TALKBACK","ROOT"},
  {"Destinations","DESTINATIONS","ROOT"},
  {"Main","MAIN","DESTINATIONS"},
  {"Outputs","OUTPUTS","ROOT"},
  {"Monitors","MONITORS","OUTPUTS"},
  {"PMC 7.1.4","MONITOR_A","MONITORS"},
  {"AR 7.1","MONITOR_B","MONITORS"},
  {"NS10 2.0","MONITOR_C","MONITORS"},
  {"YSM6 2.0","MONITOR_D","MONITORS"},
  {"Phones","PHONES","OUTPUTS"},
  {"Studio 01","STUDIO_1","OUTPUTS"},
  {"Studio 02","STUDIO_2","OUTPUTS"},
  {"Studio 03","STUDIO_3","OUTPUTS"},
  {"Studio 04","STUDIO_4","OUTPUTS"}
};
static constexpr int roleCount=sizeof(specs)/sizeof(specs[0]);
static std::string readRole(MediaTrack* t){char b[256]{};return t&&apiTrackString&&apiTrackString(t,roleKey,b,false)?b:"";}
static std::string name(MediaTrack* t){char b[512]{};if(t&&apiGetTrackName&&apiGetTrackName(t,b,sizeof(b)))return b;return {};}
static bool root(MediaTrack* t){
 if(!t||!apiGetVal||apiGetVal(t,"I_FOLDERDEPTH")<=0)return false;
 const auto tag=readRole(t);
 return tag=="ROOT"||(_stricmp(name(t).c_str(),"Control Room")==0);
}
// Snapshot the actual track hierarchy once per project-state change.
static EvoCRLayout::Layout evoLayout;
static ReaProject* evoProject=nullptr;
static int evoChange=-1,evoTrackCount=-1;
static std::vector<MediaTrack*> evoTracks;
static std::map<MediaTrack*,int> evoIndices;
static void scanEvo(bool force=false){
 auto* p=wheelProject();
 if(!apiCountTracks||!apiGetTrack||!apiGetVal){evoLayout={};evoTracks.clear();evoIndices.clear();return;}
 int count=apiCountTracks(p),change=apiProjectChangeCount?apiProjectChangeCount(p):-1;
 if(!force&&p==evoProject&&count==evoTrackCount&&change>=0&&change==evoChange)return;
 evoProject=p;evoTrackCount=count;evoChange=change;evoTracks.clear();evoIndices.clear();
 std::vector<EvoCRLayout::Track> data;
 for(int i=0;i<count;++i){
  auto* t=apiGetTrack(p,i);evoTracks.push_back(t);if(t)evoIndices[t]=i;
  char raw[512]{};std::string label;
  if(t&&apiTrackString&&apiTrackString(t,"P_NAME",raw,false))label=raw;
  if(label.empty())label=name(t);
  data.push_back({label,t?(int)apiGetVal(t,"I_FOLDERDEPTH"):0});
 }
 evoLayout=EvoCRLayout::discover(data);
}
static bool protectedTrack(MediaTrack* t){
 if(!t)return false;
 // Protect recognized roots, their descendants and orphaned tagged tracks.
 // An orphan is reported rather than silently exposed to mixing operations.
 scanEvo();auto index=evoIndices.find(t);
 if(index!=evoIndices.end()&&evoLayout.excluded[index->second])return true;
 if(!readRole(t).empty())return true;
 for(auto* p=t;p;p=apiGetParentTrack?apiGetParentTrack(p):nullptr)if(root(p))return true;
 return false;
}
static std::vector<MediaTrack*> mixTracks(ReaProject* p=nullptr){
 std::vector<MediaTrack*> out;if(!apiCountTracks||!apiGetTrack)return out;
 for(int i=0,n=apiCountTracks(p);i<n;++i){auto* t=apiGetTrack(p,i);if(t&&!protectedTrack(t))out.push_back(t);}
 return out;
}
static const RoleSpec* spec(const std::string& role){
 for(const auto& x:specs)if(role==x.role)return &x;return nullptr;
}
static ReaProject* lastProject=nullptr;
static int lastChange=-1;
static std::string report="No Control Room scanned.";
static bool scanning=false,nativePresent=false,nativeValid=false,evoTemplate=false;
static std::map<std::string,MediaTrack*> resolved;
static const char* extRoles[]={"EXT_PC","EXT_AUX","EXT_3","EXT_4","EXT_5","EXT_6"};
static bool externalRole(const std::string& role){for(auto* x:extRoles)if(role==x)return true;return false;}
static void discover(bool force=false){
 auto* p=wheelProject();if(scanning)return;
 if(!apiCountTracks||!apiGetTrack||!apiGetVal){nativePresent=nativeValid=evoTemplate=false;resolved.clear();lastProject=nullptr;return;}
 const int change=apiProjectChangeCount?apiProjectChangeCount(p):-1;
 if(!force&&p==lastProject&&change>=0&&change==lastChange)return;
 scanning=true;lastProject=p;nativePresent=nativeValid=evoTemplate=false;resolved.clear();
 std::vector<MediaTrack*> roots,all;
 for(int i=0,n=apiCountTracks(p);i<n;++i){auto* t=apiGetTrack(p,i);if(t){all.push_back(t);if(root(t))roots.push_back(t);}}
 // Prefer the structural EVO signature, even when the output section is
 // incomplete. Never fall back to legacy role tagging for an EVO project.
 scanEvo(force);
 if(evoLayout.recognized){
  evoTemplate=nativePresent=true;nativeValid=evoLayout.valid;
  for(const auto& x:evoLayout.roles)if(x.second>=0&&x.second<(int)evoTracks.size())resolved[x.first]=evoTracks[x.second];
  report=evoLayout.diagnostic;
  lastChange=change;scanning=false;return;
 }
 if(!apiTrackString||!apiGetParentTrack){report="Legacy Control Room discovery APIs unavailable.";lastChange=change;scanning=false;return;}
 std::map<MediaTrack*,std::string> proposed;
 std::map<std::string,int> counts;
 std::map<std::string,int> reserved;
 for(auto* t:all){const auto tag=readRole(t);if(externalRole(tag))++reserved[tag];}
 // Reserve canonical names before allocating unnamed/new external slots.
 for(auto* t:all)if(readRole(t).empty()){
   auto* par=apiGetParentTrack(t);if(!par||!protectedTrack(par))continue;
   if(readRole(par)!="EXT_SOURCES"&&_stricmp(name(par).c_str(),"Ext Sources"))continue;
   if(!_stricmp(name(t).c_str(),"Ext PC"))++reserved["EXT_PC"];
   else if(!_stricmp(name(t).c_str(),"Aux"))++reserved["EXT_AUX"];
 }
 std::vector<std::string> issues;
 int protectedCount=0;
 for(auto* t:all){
   if(!protectedTrack(t))continue;
   ++protectedCount;
   std::string tag=readRole(t),role=tag,parentRole;
   // Optional CLICK inside the Control Room is protected but not a required role.
   if(tag.empty()&&!_stricmp(name(t).c_str(),"CLICK"))continue;
   auto* par=apiGetParentTrack(t);auto it=proposed.find(par);if(it!=proposed.end())parentRole=it->second;
   if(root(t)){
     if(!tag.empty()&&tag!="ROOT")issues.push_back("Conflicting root role: "+name(t));
     role="ROOT";
     if(!parentRole.empty())issues.push_back("Nested Control Room root: "+name(t));
   }else if(role.empty()){
     for(const auto& x:specs)if(*x.name&&parentRole==x.parent&&_stricmp(name(t).c_str(),x.name)==0){role=x.role;break;}
     if(role.empty()&&parentRole=="EXT_SOURCES"&&apiGetVal(t,"I_FOLDERDEPTH")<=0){for(auto* x:extRoles)if(!reserved[x]&&!counts[x]){role=x;break;}}
   }
   const auto* def=spec(role);
   if(!def){issues.push_back("Unrecognized or orphaned Control Room track: "+name(t));continue;}
   proposed[t]=role;++counts[role];
   if(role!="ROOT"&&parentRole!=def->parent)issues.push_back("Incorrect parent for "+name(t)+" ("+role+")");
 }
 nativePresent=protectedCount>0;
 if(roots.empty()){report=protectedCount?"Control Room root missing; tagged tracks remain protected.":"No Control Room template found in this project.";}
 else{
   if(roots.size()!=1)issues.push_back("Multiple Control Room roots: "+std::to_string(roots.size()));
   int recognized=0,externalCount=0;
   for(const auto& x:specs){auto found=counts.find(x.role);int n=found==counts.end()?0:found->second;
     if(n>0)++recognized;
     if(externalRole(x.role)){if(n>0)++externalCount;}else if(n==0)issues.push_back(std::string("Missing role: ")+x.role);
     if(n>1)issues.push_back(std::string("Duplicate role: ")+x.role);
   }
   if(externalCount<1)issues.push_back("At least one external source is required.");
   int tagged=0,failed=0;
   // Only tag a fully unambiguous template. Existing tags are never replaced.
   if(issues.empty()&&roots.size()==1){
     for(auto& x:proposed)if(readRole(x.first).empty()){std::string v=x.second;if(apiTrackString(x.first,roleKey,v.data(),true)&&readRole(x.first)==x.second)++tagged;else ++failed;}
   }
   report="Control Room: "+std::to_string(protectedCount)+" protected tracks; "+std::to_string(recognized)+"/"+std::to_string(roleCount-6+externalCount)+" roles recognized. External sources: "+std::to_string(externalCount)+"/6.";
   if(tagged)report+="\nNew persistent roles: "+std::to_string(tagged);
   if(failed)issues.push_back("Role writes failed: "+std::to_string(failed));
   if(issues.empty()){nativeValid=true;for(auto& x:proposed)resolved[x.second]=x.first;report+="\nValidation passed. Audio and envelope settings unchanged.";}
   else for(const auto& issue:issues)report+="\n"+issue;
 }
 lastChange=apiProjectChangeCount?apiProjectChangeCount(p):-1;scanning=false;
}
static bool present(){discover();return nativePresent;}
static bool valid(){discover();return nativeValid;}
static bool evo(){discover();return evoTemplate;}
static MediaTrack* roleTrack(const std::string& role){discover();auto it=resolved.find(role);return nativeValid&&it!=resolved.end()&&apiValidatePtr2&&apiValidatePtr2(lastProject,it->second,"MediaTrack*")?it->second:nullptr;}
static void showStatus(){
 discover(true);scanEvo(true);
 std::string info="ReaVo v0.21\n"+evoLayout.diagnostic;
 if(!evoLayout.recognized){
  info+="\n\nDetected project hierarchy markers:";
  for(int i=0;i<(int)evoTracks.size();++i){
   auto* t=evoTracks[i];if(!t)continue;auto label=name(t);auto key=EvoCRLayout::normalized(label);
   if(key=="controlroom"||key=="sources"||key=="destinations"||key=="outputs"||key=="speakersets"||key=="auxes"||key=="mixsources"||key=="extsources"){
    info+="\n"+std::to_string(i+1)+": "+label+" (folder delta "+std::to_string((int)apiGetVal(t,"I_FOLDERDEPTH"))+")";
   }
  }
 }
 if(g_host){auto console=(void(*)(const char*))g_host->GetFunc("ShowConsoleMsg");if(console)console((info+"\n").c_str());}
 MessageBoxA(g_host?g_host->hwnd_main:nullptr,info.c_str(),"ReaVo EVO Control Room validation",MB_OK|MB_ICONINFORMATION);
}
}
static bool isControlRoomTrack(MediaTrack* t){return CRNative::protectedTrack(t);}
static bool g_surfaceSelectionBusy=false;
// Native surface callbacks can propagate to selected tracks independently
// of our Q-Link targets. Temporarily isolate selected CR tracks only during
// these callbacks, then restore their selection without banking the surface.
struct CRSelectionGuard {
 std::vector<MediaTrack*> saved;ReaProject* project=nullptr;bool busy=false;
 explicit CRSelectionGuard(MediaTrack* source){
   if(!source||!apiGetVal||apiGetVal(source,"I_SELECTED")<.5||!apiSetTrackSelected||!apiGetSelectedTrack)return;
   project=wheelProject();if(!project)return;
   for(int i=0;;++i){auto* t=apiGetSelectedTrack(project,i);if(!t)break;if(isControlRoomTrack(t))saved.push_back(t);}
   if(saved.empty())return;
   busy=g_surfaceSelectionBusy;g_surfaceSelectionBusy=true;
   for(auto* t:saved)apiSetTrackSelected(t,false);
 }
 ~CRSelectionGuard(){
   if(saved.empty())return;
   if(wheelProject()==project&&apiValidatePtr2)for(auto* t:saved)if(apiValidatePtr2(project,t,"MediaTrack*"))apiSetTrackSelected(t,true);
   g_surfaceSelectionBusy=busy;
 }
};
// One seek latch for the Master and all three MCU inputs. Use the same
// native seek step as before, repeated on the main surface thread.
static int g_seekDirection=0,g_seekPlayState=0;
static ReaProject* g_seekProject=nullptr;
static DWORD g_seekLastStep=0;
static bool g_seekInStep=false;
static constexpr DWORD SeekRepeatMs=100;
static void cancelTransportSeek(){
  g_seekDirection=0;g_seekProject=nullptr;g_seekLastStep=0;
}
static void stepTransportSeek(){
  if(!g_seekDirection||!apiRewFwd)return;
  g_seekLastStep=GetTickCount();
  g_seekInStep=true;apiRewFwd(0,g_seekDirection);g_seekInStep=false;
}
static void toggleTransportSeek(int dir){
  if(g_seekDirection==dir){cancelTransportSeek();return;}
  cancelTransportSeek();
  if(!apiRewFwd||!apiPlayState||!wheelProject()||(apiPlayState()&4))return;
  g_seekProject=wheelProject();g_seekDirection=dir;
  g_seekPlayState=apiPlayState();
  stepTransportSeek();
}
static void serviceTransportSeek(){
  if(!g_seekDirection)return;
  if(!apiPlayState||wheelProject()!=g_seekProject||apiPlayState()!=g_seekPlayState){
    cancelTransportSeek();return;
  }
  // Never queue catch-up bursts after a slow UI or host stall.
  if(GetTickCount()-g_seekLastStep>=SeekRepeatMs)stepTransportSeek();
}
static bool wheelProjectOpen(ReaProject* p){
  if(!p||!apiWheelProject)return false;
  for(int i=0;;++i){auto* q=apiWheelProject(i,nullptr,0);if(!q)return false;if(q==p)return true;}
}
static void finishWheelUndo(){
  auto* p=g_wheelUndoProject;const auto mode=g_wheelUndoMode;g_wheelUndoProject=nullptr;
  if(g_edgeProject){
    g_edgeProject=nullptr;g_edgeTargets.clear();g_edgeOriginalSelection.clear();
    if(g_wheelMode==g_edgeMode){g_wheelMode=WheelMode::Jog;++g_wheelRevision;refreshWheelActions();}
  }
  if(p&&apiUndoEnd&&wheelProjectOpen(p))apiUndoEnd(p,wheelEditName(mode),4);
}
static void beginWheelUndo(ReaProject* p,WheelMode m){
  if(!p||!apiUndoBegin||!apiUndoEnd)return;
  if(g_wheelUndoProject&&(g_wheelUndoProject!=p||g_wheelUndoMode!=m||(!g_edgeProject&&GetTickCount64()-g_wheelUndoAt>250)))finishWheelUndo();
  if(!g_wheelUndoProject){apiUndoBegin(p);g_wheelUndoProject=p;g_wheelUndoMode=m;}
  g_wheelUndoAt=GetTickCount64();
}
static void finishWheelRange(){g_wheelRangeActive=false;g_rangeProject=nullptr;g_rangeTracks.clear();}
static void refreshWheelActions();
static std::vector<MediaItem*> g_wheelSelectHits;
static ReaProject* g_wheelSelectProject=nullptr;
static int g_wheelSelectModifiers=-1;
static void resetWheelSelectHits(){g_wheelSelectHits.clear();g_wheelSelectProject=nullptr;g_wheelSelectModifiers=-1;}
static void selectWheelObjects();
static void splitWheelObjects();
static void activateWheelSelect();
static void setWheelSelectionTool(bool range);
static void toggleWheelAutoSelect();
static bool g_quickZoom=false;
static ReaProject* g_quickZoomProject=nullptr;
static double g_quickZoomStart=0,g_quickZoomEnd=0;
struct WheelAction {
  const char* id; const char* name; WheelMode mode; bool quick;
  int command=0; bool registered=false; gaccel_register_t accel{};
};
static WheelAction g_wheelActions[]={
  {"REANUAGE_WHEEL_JOG","ReaNuage: Wheel - Jog",WheelMode::Jog,false},
  {"REANUAGE_WHEEL_ZOOM","ReaNuage: Wheel - Zoom",WheelMode::Zoom,false},
  {"REANUAGE_WHEEL_SCROLL","ReaNuage: Wheel - Scroll",WheelMode::Scroll,false},
  {"REANUAGE_WHEEL_SHUTTLE","ReaNuage: Wheel - Shuttle",WheelMode::Shuttle,false},
  {"REANUAGE_WHEEL_MOVE","ReaNuage: Wheel - Move",WheelMode::Move,false},
  {"REANUAGE_WHEEL_VOLUME","ReaNuage: Wheel - Volume",WheelMode::Volume,false},
  {"REANUAGE_WHEEL_SELECT","ReaNuage: Wheel - Select",WheelMode::Select,false},
  {"REANUAGE_WHEEL_FADE_IN","ReaNuage: Wheel - Fade In",WheelMode::FadeIn,false},
  {"REANUAGE_WHEEL_FADE_OUT","ReaNuage: Wheel - Fade Out",WheelMode::FadeOut,false},
  {"REANUAGE_WHEEL_TRIM_HEAD","ReaNuage: Wheel - Trim Head",WheelMode::TrimHead,false},
  {"REANUAGE_WHEEL_TRIM_TAIL","ReaNuage: Wheel - Trim Tail",WheelMode::TrimTail,false},
  {"REANUAGE_EDIT_OBJECT_SELECT","ReaNuage: Edit - Object Select",WheelMode::ObjectSelect,false},
  {"REANUAGE_EDIT_RANGE_SELECT","ReaNuage: Edit - Range Select",WheelMode::RangeSelect,false},
  {"REANUAGE_EDIT_AUTO_SELECT","ReaNuage: Edit - Auto Select (toggle)",WheelMode::AutoSelect,false},
  {"REANUAGE_EDIT_SPLIT","ReaNuage: Edit - Split",WheelMode::Split,false},
  {"REANUAGE_WHEEL_QUICK_ZOOM","ReaNuage: Wheel - Quick Zoom (toggle)",WheelMode::Jog,true}
};
static void refreshWheelActions(){
  if(apiJogRefreshToolbar)for(const auto& a:g_wheelActions)if(a.registered)apiJogRefreshToolbar(a.command);
}
static void setWheelMode(WheelMode mode){
  ++g_wheelRevision;
  if(g_wheelMode==mode)return;
  finishWheelUndo();
  if(mode!=WheelMode::Select)finishWheelRange();
  resetWheelSelectHits();g_wheelMode=mode;refreshWheelActions();
}
static bool quickZoomActive(){
  return g_quickZoom&&apiWheelProject&&apiWheelProject(-1,nullptr,0)==g_quickZoomProject;
}
static void toggleQuickZoom(){
  if(!apiWheelProject||!apiJogArrange||!apiJogCursor)return;
  ReaProject* p=apiWheelProject(-1,nullptr,0);
  if(!p)return;
  double a=0,b=0;
  if(quickZoomActive()){
    a=g_quickZoomStart;b=g_quickZoomEnd;g_quickZoom=false;g_quickZoomProject=nullptr;
  }else{
    apiJogArrange(p,false,0,0,&a,&b);
    const double width=b-a;
    if(!std::isfinite(width)||width<=0.0)return;
    g_quickZoomStart=a;g_quickZoomEnd=b;g_quickZoomProject=p;g_quickZoom=true;
    const double zoomed=width/8.0;
    a=std::max(0.0,apiJogCursor(p)-zoomed*0.5);b=a+zoomed;
  }
  apiJogArrange(p,true,0,0,&a,&b);
  if(apiJogUpdateArrange)apiJogUpdateArrange();
  refreshWheelActions();
}
static constexpr int JogSnapAction=1157,JogGridLeft=40646,JogGridRight=40647;
struct JogRefreshScope{
  JogRefreshScope(){if(apiJogRefresh)apiJogRefresh(1);}
  ~JogRefreshScope(){if(apiJogRefresh)apiJogRefresh(-1);}
};
static bool stoppedForJog(){return apiPlayState&&apiPlayState()==0;}
static void centerJogView(double pos,double width){
  if(!g_stationaryCursor||!apiJogArrange||!std::isfinite(width)||width<=0.0)return;
  double start=std::max(0.0,pos-width*0.5),end=start+width;
  apiJogArrange(nullptr,true,0,0,&start,&end);
}
static void stationaryLocate(double pos){
  cancelTransportSeek();
  if(!apiJogLocate)return;
  if(!stoppedForJog()||!g_stationaryCursor||!apiJogArrange){apiJogLocate(nullptr,pos,true,false);return;}
  double start=0,end=0;apiJogArrange(nullptr,false,0,0,&start,&end);
  {JogRefreshScope refresh;apiJogLocate(nullptr,pos,false,false);centerJogView(pos,end-start);}
  if(apiJogUpdateArrange)apiJogUpdateArrange();
}
// Editing utilities are shared by keyboard actions and hardware wheel input.
static bool wheelLocked(MediaItem* item){return wheelItemValue&&((int)wheelItemValue(item,"C_LOCK")&1)!=0;}
static std::vector<MediaItem*> wheelItems(ReaProject* p){
  std::vector<MediaItem*> out;
  if(p&&wheelSelectedCount&&wheelSelectedItem)for(int i=0,n=wheelSelectedCount(p);i<n;++i)
    if(auto* item=wheelSelectedItem(p,i))out.push_back(item);
  return out;
}
static std::string edgeItemGuid(MediaItem* item){
 char id[128]{};return wheelItemString&&item&&wheelItemString(item,"GUID",id,false)?id:"";
}
static bool edgeTargetsValid(ReaProject* p){
 if(!p||p!=g_edgeProject||!apiValidatePtr2||!wheelItemTrack||!wheelItemValue)return false;
 auto selected=wheelItems(p);
 if(selected.size()!=g_edgeOriginalSelection.size())return false;
 for(auto* t:g_edgeOriginalSelection)if(std::find(selected.begin(),selected.end(),t)==selected.end())return false;
 for(const auto& t:g_edgeTargets){
  if(!apiValidatePtr2(p,t.item,"MediaItem*")||edgeItemGuid(t.item)!=t.guid||wheelLocked(t.item))return false;
  auto* tr=wheelItemTrack(t.item);if(!tr||isControlRoomTrack(tr))return false;
 }
 return !g_edgeTargets.empty();
}
// Native trim/nudge commands operate on REAPER's selection. Temporarily
// isolate the captured intersecting clips, then restore the host selection.
struct EdgeSelectionScope {
 ReaProject* p=nullptr;std::vector<MediaItem*> original;
 EdgeSelectionScope(ReaProject* project,const std::vector<MediaItem*>& targets):p(project),original(wheelItems(project)){
  if(!wheelSetItemSelected)return;
  for(auto* t:original)if(std::find(targets.begin(),targets.end(),t)==targets.end())wheelSetItemSelected(t,false);
 }
 ~EdgeSelectionScope(){
  if(!wheelSetItemSelected||!apiValidatePtr2||wheelProject()!=p)return;
  for(auto* t:wheelItems(p))if(std::find(original.begin(),original.end(),t)==original.end())wheelSetItemSelected(t,false);
  for(auto* t:original)if(apiValidatePtr2(p,t,"MediaItem*"))wheelSetItemSelected(t,true);
 }
};
static void selectWheelObjects(){
  auto* p=wheelProject();
  if(!p||!stoppedForJog()||!apiJogCursor||!apiCountTracks||!apiGetTrack||!apiGetVal||
     !wheelTrackItemCount||!wheelTrackItem||!wheelItemValue||!wheelSetItemSelected)return;
  const double at=apiJogCursor(p);
  std::vector<MediaItem*> hits;
  bool hasTrack=false;
  for(int i=0,n=apiCountTracks(p);i<n;++i){
    auto* tr=apiGetTrack(p,i);
    if(!tr||isControlRoomTrack(tr)||apiGetVal(tr,"I_SELECTED")<0.5)continue;
    hasTrack=true;
    for(int j=0,m=wheelTrackItemCount(tr);j<m;++j){
      auto* item=wheelTrackItem(tr,j);if(!item)continue;
      double a=wheelItemValue(item,"D_POSITION"),b=a+wheelItemValue(item,"D_LENGTH");
      if(at>=a&&at<b)hits.push_back(item);
    }
  }
  if(!hasTrack)return;
  auto previous=wheelItems(p);
  // Explicit Select mode supports additive and toggle selection. Ordinary
  // Auto Select retains its existing exclusive behavior.
  const bool ctrl=g_wheelMode==WheelMode::Select&&selectionCtrl();
  const bool shift=g_wheelMode==WheelMode::Select&&selectionShift();
  const int mods=(shift?1:0)|(ctrl?2:0);
  if(g_wheelSelectProject!=p||g_wheelSelectModifiers!=mods)resetWheelSelectHits();
  bool changed=false;
  if(!shift&&!ctrl)for(auto* item:previous)
    if(std::find(hits.begin(),hits.end(),item)==hits.end()){wheelSetItemSelected(item,false);changed=true;}
  for(auto* item:hits){
    const bool selected=std::find(previous.begin(),previous.end(),item)!=previous.end();
    if(ctrl){
      // Toggle only when entering an item, not on every detent inside it.
      if(std::find(g_wheelSelectHits.begin(),g_wheelSelectHits.end(),item)==g_wheelSelectHits.end()){
        wheelSetItemSelected(item,!selected);changed=true;
      }
    }else if(!selected){wheelSetItemSelected(item,true);changed=true;}
  }
  g_wheelSelectHits=std::move(hits);g_wheelSelectProject=p;g_wheelSelectModifiers=mods;
  if(changed&&apiJogUpdateArrange)apiJogUpdateArrange();
}
static void setWheelSelectionTool(bool range){
  finishWheelRange();g_wheelRangeTool=range;
  if(g_wheelMode==WheelMode::Select)setWheelMode(WheelMode::Jog);
  refreshWheelActions();
}
static void toggleWheelAutoSelect(){g_wheelAutoSelect=!g_wheelAutoSelect;refreshWheelActions();}
static void activateWheelSelect(){
  auto* p=wheelProject();
  if(!p||!stoppedForJog())return;
  if(g_wheelMode==WheelMode::Select){finishWheelRange();setWheelMode(WheelMode::Jog);return;}
  if(g_wheelRangeTool){
    if(!apiJogCursor||!apiCountTracks||!apiGetTrack||!apiGetVal||!apiTrackString||!wheelTrackInfo||!apiValidatePtr2)return;
    finishWheelRange();
    for(int i=0,n=apiCountTracks(p);i<n;++i){
      auto* tr=apiGetTrack(p,i);
      // Avoid ambiguous lane-specific edits until lane selection is implemented.
      if(!tr||isControlRoomTrack(tr)||apiGetVal(tr,"I_SELECTED")<0.5||apiGetVal(tr,"I_FREEMODE")!=0)continue;
      char guid[128]{};
      if(!apiTrackString(tr,"GUID",guid,false)||!guid[0])continue;
      auto* old=static_cast<const char*>(wheelTrackInfo(tr,"P_RAZOREDITS_EXT",nullptr));
      g_rangeTracks.push_back({tr,guid,old?old:""});
    }
    if(g_rangeTracks.empty())return;
    g_rangeAnchor=apiJogCursor(p);g_rangeProject=p;g_wheelRangeActive=true;
  }
  setWheelMode(WheelMode::Select);
  if(!g_wheelRangeTool)selectWheelObjects();
}
static void updateWheelRange(double at){
  auto* p=wheelProject();
  if(!g_wheelRangeActive||!p||p!=g_rangeProject){finishWheelRange();return;}
  if(!apiTrackString||!apiValidatePtr2)return;
  const double a=std::min(at,g_rangeAnchor),b=std::max(at,g_rangeAnchor);
  char area[160]{};
  if(b-a>1e-9)std::snprintf(area,sizeof(area),"%.15f %.15f \"\" 0 1",a,b);
  for(const auto& entry:g_rangeTracks){
    if(!apiValidatePtr2(p,entry.track,"MediaTrack*"))continue;
    char guid[128]{};if(!apiTrackString(entry.track,"GUID",guid,false)||entry.guid!=guid)continue;
    std::string value=entry.original;
    if(area[0]){if(!value.empty())value+=",";value+=area;}
    apiTrackString(entry.track,"P_RAZOREDITS_EXT",value.data(),true);
  }
  if(apiJogUpdateArrange)apiJogUpdateArrange();
}
static void splitWheelObjects(){
  finishWheelUndo();
  auto* p=wheelProject();
  if(!p||!stoppedForJog()||!apiJogCursor||!wheelItemValue||!wheelSplitItem)return;
  const double at=apiJogCursor(p);
  std::vector<MediaItem*> items;
  for(auto* item:wheelItems(p)){
    if(!wheelItemTrack||isControlRoomTrack(wheelItemTrack(item)))return;
    const double a=wheelItemValue(item,"D_POSITION"),b=a+wheelItemValue(item,"D_LENGTH");
    if(!wheelLocked(item)&&at>a+1e-9&&at<b-1e-9)items.push_back(item);
  }
  if(items.empty())return;
  {JogRefreshScope refresh;
   beginWheelUndo(p,WheelMode::Split);
   for(auto* item:items)wheelSplitItem(item,at);
   finishWheelUndo();}
  if(apiJogUpdateArrange)apiJogUpdateArrange();
}
// Find the immediately adjacent native snap position rather than estimating
// a musical grid from tempo; supports timecode, swing and tempo changes.
static double adjacentWheelGrid(ReaProject* p,double at,int direction,double pixel){
  if(!wheelSnap)return at+direction*pixel;
  double low=0,high=std::max(1e-6,pixel),candidate=at;
  auto advances=[&](double x){return direction*(x-at)>1e-8;};
  for(int i=0;i<36;++i){
    candidate=wheelSnap(p,std::max(0.0,at+direction*high));
    if(advances(candidate))break;
    if(direction<0&&high>=at)return 0.0;
    high*=2.0;
  }
  if(!advances(candidate))return at;
  for(int i=0;i<28;++i){
    double mid=(low+high)*0.5;
    double snapped=wheelSnap(p,std::max(0.0,at+direction*mid));
    if(advances(snapped)){high=mid;candidate=snapped;}else low=mid;
  }
  return candidate;
}
static bool wheelItemMode(WheelMode m){
  return m==WheelMode::Move||m==WheelMode::Volume||m==WheelMode::FadeIn||m==WheelMode::FadeOut||m==WheelMode::TrimHead||m==WheelMode::TrimTail;
}
// Vertical navigation follows the arrangement, not the mixer bank.
static bool wheelInsideCollapsedFolder(MediaTrack* tr){
  if(!tr||!apiGetParentTrack||!apiGetVal)return false;
  for(auto* parent=apiGetParentTrack(tr);parent;parent=apiGetParentTrack(parent))
    if(apiGetVal(parent,"I_FOLDERCOMPACT")>0.5)return true;
  return false;
}
static std::vector<MediaTrack*> wheelVisibleTracks(ReaProject* p,bool excludeCollapsed=false){
  std::vector<MediaTrack*> out;
  if(!p||!apiCountTracks||!apiGetTrack||!apiGetVal)return out;
  for(int i=0,n=apiCountTracks(p);i<n;++i){
    auto* tr=apiGetTrack(p,i);
    if(tr&&!isControlRoomTrack(tr)&&apiGetVal(tr,"B_SHOWINTCP")>0.5&&apiGetVal(tr,"I_TCPH")>0.0&&
       (!excludeCollapsed||!wheelInsideCollapsedFolder(tr)))out.push_back(tr);
  }
  return out;
}
static MediaTrack* wheelSelectVerticalTarget(ReaProject* p,int steps){
  if(!p||!steps||!apiCountTracks||!apiGetTrack||!apiGetVal)return nullptr;
  const auto tracks=wheelVisibleTracks(p,true);
  if(tracks.empty())return nullptr;
  // Start at the appropriate edge of the current native selection, even if
  // that track was hidden or its parent folder was collapsed after selection.
  const int n=apiCountTracks(p),dir=steps>0?1:-1;
  int anchor=dir>0?0:n+1;
  for(int i=0;i<n;++i)if(auto* tr=apiGetTrack(p,i))
    if(apiGetVal(tr,"I_SELECTED")>.5)anchor=dir>0?std::max(anchor,i+1):std::min(anchor,i+1);
  int next=dir>0?(int)tracks.size():-1;
  if(dir>0){
    for(int i=0;i<(int)tracks.size();++i)if(apiGetVal(tracks[i],"IP_TRACKNUMBER")>anchor){next=i;break;}
  }else{
    for(int i=(int)tracks.size()-1;i>=0;--i)if(apiGetVal(tracks[i],"IP_TRACKNUMBER")<anchor){next=i;break;}
  }
  // Clamp at the visible boundaries; never land on an invisible child.
  const int index=std::clamp(next+steps-dir,0,(int)tracks.size()-1);
  return tracks[index];
}
static void wheelSelectVertical(int steps){
  auto* p=wheelProject();
  if(!p||!steps||!stoppedForJog()||!apiSetOnlySelected)return;
  auto* target=wheelSelectVerticalTarget(p,steps);
  if(!target)return;
  resetWheelSelectHits();
  {
    JogRefreshScope refresh;
    apiSetOnlySelected(target);
    if(g_wheelRangeTool&&g_wheelRangeActive&&g_rangeProject==p&&apiTrackString&&apiValidatePtr2&&wheelTrackInfo){
      // Reassign the live razor rectangle to the newly selected ordinary
      // tracks, restoring any preexisting areas on tracks we leave.
      for(auto it=g_rangeTracks.begin();it!=g_rangeTracks.end();){
        char guid[128]{};
        if(!apiValidatePtr2(p,it->track,"MediaTrack*")||
           !apiTrackString(it->track,"GUID",guid,false)||it->guid!=guid){it=g_rangeTracks.erase(it);continue;}
        if(apiGetVal(it->track,"I_SELECTED")<0.5){
          apiTrackString(it->track,"P_RAZOREDITS_EXT",it->original.data(),true);
          it=g_rangeTracks.erase(it);
        }else ++it;
      }
      for(auto* tr:wheelVisibleTracks(p,true)){
        if(apiGetVal(tr,"I_SELECTED")<0.5||apiGetVal(tr,"I_FREEMODE")!=0)continue;
        if(std::any_of(g_rangeTracks.begin(),g_rangeTracks.end(),[&](const auto& e){return e.track==tr;}))continue;
        char guid[128]{};
        if(!apiTrackString(tr,"GUID",guid,false)||!guid[0])continue;
        const auto* old=static_cast<const char*>(wheelTrackInfo(tr,"P_RAZOREDITS_EXT",nullptr));
        g_rangeTracks.push_back({tr,guid,old?old:""});
      }
      if(apiJogCursor)updateWheelRange(apiJogCursor(p));
    }else if(!g_wheelRangeTool)selectWheelObjects();
  }
  // Scroll the TCP to the selected track without moving the edit cursor.
  if(apiJogCommand)apiJogCommand(40913,0);
  if(apiJogUpdateArrange)apiJogUpdateArrange();
}
static void wheelMoveVertical(ReaProject* p,const std::vector<MediaItem*>& items,int steps){
  if(!wheelItemTrack||!wheelMoveToTrack||!wheelItemValue||!wheelSetItemValue||g_wheelRangeTool)return;
  auto tracks=wheelVisibleTracks(p);if(tracks.empty())return;
  struct Move {MediaItem* item;MediaTrack* from;int index;double pos;};
  std::vector<Move> plan;
  int minIndex=(int)tracks.size()-1,maxIndex=0;
  for(auto* item:items){
    if(wheelLocked(item))return;
    auto* source=wheelItemTrack(item);
    auto it=std::find(tracks.begin(),tracks.end(),source);
    if(it==tracks.end()||apiGetVal(source,"I_FREEMODE")!=0)return;
    int idx=(int)(it-tracks.begin());
    minIndex=std::min(minIndex,idx);maxIndex=std::max(maxIndex,idx);
    plan.push_back({item,source,idx,wheelItemValue(item,"D_POSITION")});
  }
  if(plan.empty())return;
  // Clamp the entire selection as a group at the top/bottom, preserving spacing.
  const int delta=std::clamp(steps,-minIndex,(int)tracks.size()-1-maxIndex);
  if(!delta)return;
  for(const auto& m:plan)if(apiGetVal(tracks[m.index+delta],"I_FREEMODE")!=0)return;
  JogRefreshScope refresh;
  beginWheelUndo(p,WheelMode::Move);
  size_t moved=0;
  for(;moved<plan.size();++moved){
    auto& m=plan[moved];
    if(!wheelMoveToTrack(m.item,tracks[m.index+delta]))break;
    // Preserve absolute timeline position across differing track timebases.
    wheelSetItemValue(m.item,"D_POSITION",m.pos);
  }
  if(moved!=plan.size()){
    // Best-effort rollback if the host rejects a destination mid-batch.
    while(moved){auto& m=plan[--moved];wheelMoveToTrack(m.item,m.from);wheelSetItemValue(m.item,"D_POSITION",m.pos);}
  }
  if(apiJogUpdateArrange)apiJogUpdateArrange();
}
// Immediate edit-to-cursor plus a latched, identity-checked wheel gesture.
static bool startEdgeEdit(bool fade,ReaVoEdgeEdit::Choice choice,MediaTrack* focus,std::string& error){
 auto fail=[&](const char* reason){error=reason;return false;};
 auto* p=wheelProject();
 if(!p)return fail("no active project");
 if(!stoppedForJog())return fail("stop transport first");
 if(!apiJogCursor||!wheelItemValue||!wheelSetItemValue||!wheelItemTrack||!wheelSetItemSelected||
   !apiValidatePtr2||!wheelItemString||!apiUndoBegin||!apiUndoEnd)return fail("required item/undo API unavailable");
 if(!fade&&!wheelNudge)return fail("REAPER ApplyNudge API unavailable");
 const double at=apiJogCursor(p);
 if(!std::isfinite(at)||at<0)return fail("invalid edit cursor position");
 auto selected=wheelItems(p);
 if(selected.empty()&&g_wheelAutoSelect&&g_wheelMode==WheelMode::Jog){
  selectWheelObjects();selected=wheelItems(p);
 }
 if(selected.empty())return fail("no selected clips; select a track with a clip at the edit cursor");
 std::vector<EdgeItem> targets;MediaItem* primary=nullptr;
 for(auto* item:selected){
  if(!apiValidatePtr2(p,item,"MediaItem*"))return fail("selected clip no longer exists");
  const double a=wheelItemValue(item,"D_POSITION"),b=a+wheelItemValue(item,"D_LENGTH");
  if(!ReaVoEdgeEdit::intersects(a,b,at))continue;
  auto* tr=wheelItemTrack(item);if(!tr||isControlRoomTrack(tr))return fail("intersecting clip is on a protected Control Room track");
  if(wheelLocked(item))return fail("intersecting clip is locked (Edit Safe)");
  auto id=edgeItemGuid(item);if(id.empty())return fail("REAPER did not return the clip GUID");
  targets.push_back({item,id});
  if(!primary||(focus&&wheelItemTrack(primary)!=focus&&tr==focus))primary=item;
 }
 if(!primary)return fail("no selected clip intersects the edit cursor");
 const double start=wheelItemValue(primary,"D_POSITION"),end=start+wheelItemValue(primary,"D_LENGTH");
 const auto edge=ReaVoEdgeEdit::pick(choice,start,end,at);
 const bool head=edge==ReaVoEdgeEdit::Edge::Head;
 const auto mode=fade?(head?WheelMode::FadeIn:WheelMode::FadeOut):(head?WheelMode::TrimHead:WheelMode::TrimTail);
 if(!fade)for(const auto& t:targets){
  double a=wheelItemValue(t.item,"D_POSITION"),b=a+wheelItemValue(t.item,"D_LENGTH");
  if((head?b-at:at-a)<=1e-9)return fail(head?"cursor is at clip tail: trimming the head would erase the clip":"cursor is at clip head: trimming the tail would erase the clip");
 }
 finishWheelUndo();setWheelSelectionTool(false);setWheelMode(mode);
 g_edgeProject=p;g_edgeMode=mode;g_edgeTargets=std::move(targets);g_edgeOriginalSelection=selected;
 std::vector<MediaItem*> items;for(const auto& t:g_edgeTargets)items.push_back(t.item);
 beginWheelUndo(p,mode);
 bool nativeAccepted=true;
 {
  JogRefreshScope refresh;
  const bool prev=g_wheelInternal;g_wheelInternal=true;
  if(fade){
   const char* prop=head?"D_FADEINLEN":"D_FADEOUTLEN";
   const char* autoProp=head?"D_FADEINLEN_AUTO":"D_FADEOUTLEN_AUTO";
   for(auto* item:items){double a=wheelItemValue(item,"D_POSITION"),len=wheelItemValue(item,"D_LENGTH");
    if(wheelItemValue(item,autoProp)>=0)wheelSetItemValue(item,autoProp,-1);
    wheelSetItemValue(item,prop,std::clamp(head?at-a:a+len-at,0.,len));}
  }else{
   // Same documented native trim operations as the jog wheel, but set
   // the absolute edge in seconds rather than nudging it relatively.
   // No English action-name lookup or snapping for the initial cut.
   EdgeSelectionScope subset(p,items);
   const auto request=ReaVoEdgeEdit::trimRequest(edge,at);
   // Skip the native call if all target edges already equal the cursor.
   bool needsTrim=false;for(auto* item:items){
    const double a=wheelItemValue(item,"D_POSITION"),b=a+wheelItemValue(item,"D_LENGTH");
    if(!ReaVoEdgeEdit::edgeAligned(edge,a,b,at))needsTrim=true;
   }
   if(needsTrim)nativeAccepted=wheelNudge(p,request.flag,request.what,request.units,request.value,request.reverse,request.copies);
  }
  g_wheelInternal=prev;
 }
 if(apiJogUpdateArrange)apiJogUpdateArrange();
 if(!edgeTargetsValid(p)){finishWheelUndo();return fail("clip or selection changed during native edit; undo if needed");}
 if(!fade)for(auto* item:items){
  const double a=wheelItemValue(item,"D_POSITION"),b=a+wheelItemValue(item,"D_LENGTH");
  if(!ReaVoEdgeEdit::edgeAligned(edge,a,b,at)){
   finishWheelUndo();
   char detail[256]{};std::snprintf(detail,sizeof(detail),"%s trim %s (cursor %.6f s, resulting edge %.6f s); undo if needed",
    head?"head":"tail",nativeAccepted?"did not align to cursor":"was rejected by REAPER",at,head?a:b);
   return fail(detail);
  }
 }
 return true;
}
static void applyWheelItems(WheelMode mode,int steps){
  auto* p=wheelProject();
  if(!p||!steps||!stoppedForJog()||!wheelItemValue)return;
  auto items=wheelItems(p);if(items.empty()||!wheelItemTrack)return;
  const bool edgeActive=g_edgeProject!=nullptr;
  if(edgeActive){if(mode!=g_edgeMode||!edgeTargetsValid(p)){finishWheelUndo();return;}
    items.clear();for(const auto& t:g_edgeTargets)items.push_back(t.item);}

  for(auto* item:items)if(!wheelItemTrack(item)||isControlRoomTrack(wheelItemTrack(item))||wheelLocked(item))return;
  // ALT switches to the vertical axis; SHIFT+ALT remains the documented slip chord.
  if(mode==WheelMode::Move&&isAltMomentary()&&!selectionShift()){wheelMoveVertical(p,items,steps);return;}
  const bool snap=apiJogToggle&&apiJogToggle(JogSnapAction)==1;
  // Native nudge handles source offsets, stretch, and host edit semantics.
  if(mode==WheelMode::Move||mode==WheelMode::TrimHead||mode==WheelMode::TrimTail){
    if(!wheelNudge)return;
    // Do not partially move an explicitly selected set containing locked items.
    for(auto* item:items)if(wheelLocked(item))return;
    // Nuage V1.1: SHIFT+ALT in Object Selection Move mode slips contents.
    // Do not accidentally move items when the range tool is active.
    const bool slipChord=mode==WheelMode::Move&&selectionShift()&&isAltMomentary();
    if(slipChord&&g_wheelRangeTool)return;
    const bool slip=slipChord;
    const int what=mode==WheelMode::Move?(slip?4:0):mode==WheelMode::TrimHead?1:3;
    JogRefreshScope refresh;
    beginWheelUndo(p,mode);
    if(edgeActive){EdgeSelectionScope subset(p,items);wheelNudge(p,snap?2:0,what,snap?2:19,std::abs(steps)*(snap?1.0:2.0),steps<0,0);}
    else wheelNudge(p,snap?2:0,what,snap?2:19,std::abs(steps)*(snap?1.0:2.0),steps<0,0);
    if(apiJogUpdateArrange)apiJogUpdateArrange();
    return;
  }
  if(!wheelSetItemValue)return;
  const bool gain=mode==WheelMode::Volume,head=mode==WheelMode::FadeIn;
  const double zoom=apiJogZoom?apiJogZoom():0.0;
  if(!gain&&(!std::isfinite(zoom)||zoom<=0.0))return;
  const char* key=gain?"D_VOL":head?"D_FADEINLEN":"D_FADEOUTLEN";
  bool changed=false;
  {JogRefreshScope refresh;
   for(auto* item:items){
     if(wheelLocked(item))continue;
     double old=wheelItemValue(item,key),next=old;
     if(gain){
       // Preserve relative gain, including items starting at digital silence.
       double db=20.0*std::log10(std::max(old,0.001));
       db=std::clamp(db+steps*(selectionShift()?0.1:0.5),-60.0,24.0);
       next=std::pow(10.0,db/20.0);
     }else{
       const double a=wheelItemValue(item,"D_POSITION"),len=wheelItemValue(item,"D_LENGTH");
       if(len<=0.0)continue;
       // A clockwise turn moves the fade endpoint to the right (fade-out shortens).
       double edge=head?a+old:a+len-old;
       const int direction=steps>0?1:-1;
       if(snap&&wheelSnap){for(int i=0;i<std::abs(steps);++i)edge=std::clamp(adjacentWheelGrid(p,edge,direction,2.0/zoom),a,a+len);}
       else edge=std::clamp(edge+steps*2.0/zoom,a,a+len);
       next=std::clamp(head?edge-a:a+len-edge,0.0,len);
     }
     if(std::abs(next-old)<=1e-10)continue;
     if(!changed)beginWheelUndo(p,mode);
     if(wheelSetItemValue(item,key,next))changed=true;
   }}
  if(changed&&apiJogUpdateArrange)apiJogUpdateArrange();
}
static CreateMIDIInput_t apiCreateMIDIInput{};
static CreateMIDIOutput_t apiCreateMIDIOutput{};
static CSurf_OnVolumeChange_t apiVolumeChange{};
static CSurf_OnMuteChange_t apiMuteChange{};
static CSurf_OnSoloChange_t apiSoloChange{};
static CSurf_OnSelectedChange_t apiSelectedChange{};
static GetTrackAutomationMode_t apiGetAutoMode{};
static SetTrackAutomationMode_t apiSetAutoMode{};
static DB2SLIDER_t apiDB2Slider{};
static SLIDER2DB_t apiSlider2DB{};
static DB2VAL_t apiDB2Val{};
static VAL2DB_t apiVal2DB{};


// Q-Link is session-only and only follows explicit surface edits, never polling automation.
static bool g_qLink=false,g_qAbs=false,g_qSus=false;
struct QLinkAction {const char* id;const char* name;int cmd=0;gaccel_register_t accel{};bool registered=false;};
static QLinkAction g_qActions[]={
 {"REANUAGE_QLINK_TOGGLE","ReaNuage: Toggle Q-Link"},
 {"REANUAGE_QLINK_ENABLE","ReaNuage: Enable Q-Link"},
 {"REANUAGE_QLINK_DISABLE","ReaNuage: Disable Q-Link"},
 {"REANUAGE_QLINK_ABS","ReaNuage: Toggle Q-Link Absolute Mode"},
 {"REANUAGE_QLINK_SUS","ReaNuage: Toggle Q-Link Suspend"}};
static void qLinkAction(int i){
 if(i==0)g_qLink=!g_qLink;else if(i==1)g_qLink=true;else if(i==2)g_qLink=false;
 else if(i==3)g_qAbs=!g_qAbs;else if(i==4)g_qSus=!g_qSus;
 if(apiJogRefreshToolbar)for(auto& a:g_qActions)if(a.registered)apiJogRefreshToolbar(a.cmd);
 redrawNuageRacks();
}
static bool qLinkActive(MediaTrack* t){
 return g_qLink&&!g_qSus&&t&&(!apiGetMasterTrack||t!=apiGetMasterTrack(nullptr))&&!isControlRoomTrack(t)&&apiGetVal&&apiSetVal&&apiCountTracks&&apiGetTrack&&apiGetVal(t,"I_SELECTED")>.5;
}
struct QTarget {MediaTrack* track;double before;};
static std::vector<QTarget> qTargets(MediaTrack* t,const char* prop){
 std::vector<QTarget> v;
 if(!qLinkActive(t))return v;
 for(int i=0,n=apiCountTracks(nullptr);i<n;++i){
  auto* x=apiGetTrack(nullptr,i);
  if(x&&x!=t&&!isControlRoomTrack(x)&&apiGetVal(x,"I_SELECTED")>.5)v.push_back({x,apiGetVal(x,prop)});
 }
 return v;
}
// Structural edits snapshot the same project-wide selection as mixer edits.
static std::vector<MediaTrack*> qStructuralTargets(MediaTrack* t){
  std::vector<MediaTrack*> tracks;
  for(const auto& x:qTargets(t,"I_SELECTED"))tracks.push_back(x.track);
  return tracks;
}
static void qMixer(MediaTrack* t,const char* prop,double value,int kind){
 if(!t||isControlRoomTrack(t)||!apiGetVal)return;
 const double old=apiGetVal(t,prop);
 const auto targets=qTargets(t,prop);
 CRSelectionGuard guard(t);
 if(kind==0&&apiVolumeChange)apiVolumeChange(t,value,false);
 else if(kind==1&&apiPanChange)apiPanChange(t,value,false);
 else if(kind==2&&apiMuteChange)apiMuteChange(t,(int)value);
 else if(kind==3&&apiSoloChange)apiSoloChange(t,(int)value);
 else if(apiSetVal)apiSetVal(t,prop,value);
 // Use snapshots taken before the native call so native selected-track
 // propagation cannot apply the same delta twice.
 for(const auto& x:targets){
  double next=value;
  if(!g_qAbs&&kind==0)next=value<=0?0.:std::clamp(x.before*value/std::max(old,0.0000316228),0.,std::pow(10.,12./20.));
  else if(!g_qAbs&&kind==1)next=std::clamp(x.before+value-old,-1.,1.);
  if(kind==3)next=value>0?2.:0.;
  if(std::abs(apiGetVal(x.track,prop)-next)>1e-9)apiSetVal(x.track,prop,next);
 }
}
static void qVolume(MediaTrack* t,double v,bool){qMixer(t,"D_VOL",v,0);}
static void qPan(MediaTrack* t,double v,bool){qMixer(t,"D_PAN",v,1);}
static void qMute(MediaTrack* t,int v){qMixer(t,"B_MUTE",v,2);}
static void qSolo(MediaTrack* t,int v){qMixer(t,"I_SOLO",v,3);}
static void qDiscrete(MediaTrack* t,const char* prop,double v){qMixer(t,prop,v,4);}
static void qAuto(MediaTrack* t,int v){
 if(!t||isControlRoomTrack(t)||!apiSetAutoMode)return;
 auto targets=qTargets(t,"I_AUTOMODE");apiSetAutoMode(t,v);
 for(auto& x:targets)apiSetAutoMode(x.track,v);
}

static int g_midiPorts[8]{-1,-1,-1,-1,-1,-1,-1,-1}; // QCon 1, QCon 2, Artist Transport (in/out)
static bool g_bankFollowsSelection=false;
static bool g_autoFocusEQEditor=false; // Preserve the existing native ReaEQ behavior by default.
static std::string midiSettingsPath(){
  char path[MAX_PATH]{};
  GetModuleFileNameA(g_dll,path,MAX_PATH);
  std::string file(path);
  const size_t slash=file.find_last_of("\\/");
  return (slash==std::string::npos?std::string():file.substr(0,slash+1))+"ReaNuage_MIDI.ini";
}
static std::string perfLogPath(){
  std::string p=midiSettingsPath();
  const auto slash=p.find_last_of("\\/");
  return (slash==std::string::npos?std::string():p.substr(0,slash+1))+"ReaNuage_Performance.log";
}
static DWORD g_perfLastReport=0;
static unsigned long long g_perfLastCPU=0;
static unsigned long long processCPU100ns(){
  FILETIME a{},b{},k{},u{};
  if(!GetProcessTimes(GetCurrentProcess(),&a,&b,&k,&u))return 0;
  auto ticks=[](FILETIME t){return (static_cast<unsigned long long>(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
  return ticks(k)+ticks(u);
}
static void startPerfLog(){
  g_perfDisplay=g_perfMap=g_perfFeedback=true;
  for(auto& p:g_perf)p=PerfStat{};
  g_meterPerf=MeterPerf{};
  g_perfLastReport=GetTickCount();g_perfLastCPU=processCPU100ns();
  FILE* out=std::fopen(perfLogPath().c_str(),"w");
  if(out){std::fprintf(out,"ReaNuage adaptive meter performance diagnostics (wall time; nested buckets are not additive)\nCtrl+F9 display, Ctrl+F10 mixer scans, Ctrl+F11 MIDI feedback; session-only switches.\n");std::fclose(out);}
}
static void reportPerf(bool force=false){
  const DWORD now=GetTickCount(),elapsed=now-g_perfLastReport;
  if(!force&&elapsed<5000)return;
  if(elapsed<1)return;
  LARGE_INTEGER freq{};QueryPerformanceFrequency(&freq);
  const double ms=1000./std::max(1LL,freq.QuadPart);
  const auto cpu=processCPU100ns();SYSTEM_INFO si{};GetSystemInfo(&si);
  const double cores=cpu>=g_perfLastCPU?(cpu-g_perfLastCPU)/10000./elapsed:0.;
  FILE* out=std::fopen(perfLogPath().c_str(),"a");
  if(out){
    std::fprintf(out,"\n%lu ms | display=%d map=%d feedback=%d | REAPER process CPU=%.2f%% (%lu logical CPUs; %.3f cores)\n",(unsigned long)elapsed,(int)g_perfDisplay,(int)g_perfMap,(int)g_perfFeedback,100.*cores/std::max(1UL,si.dwNumberOfProcessors),(unsigned long)si.dwNumberOfProcessors,cores);
    const char* names[]={"Run total","MIDI input + actions","Mixer scan","Folder state chunks","Focus selection","MIDI feedback","Full display paint","Live display paint","Bitmap blit"};
    for(int i=0;i<PerfCount;++i){const auto& p=g_perf[i];std::fprintf(out,"%-22s calls=%llu total=%.2f ms rate=%.2f ms/s max=%.3f ms\n",names[i],p.calls,p.ticks*ms,p.ticks*ms*1000./elapsed,p.max*ms);}
    std::fprintf(out,"Meter peak API=%llu cache hits=%llu silent polls skipped=%llu GR draws=%llu GR unchanged=%llu\n",
      g_meterPerf.peakQueries,g_meterPerf.cacheHits,g_meterPerf.silentSkips,g_meterPerf.grDraws,g_meterPerf.grSkips);
    std::fprintf(out,"GR value API=%llu shared hits=%llu binding rebuilds=%llu idle/bypass skips=%llu | meter ticks/s L=%.1f R=%.1f Master=%.1f\n",
      g_meterPerf.grQueries,g_meterPerf.grCacheHits,g_meterPerf.grBinds,g_meterPerf.grIdleSkips,
      g_meterPerf.meterTicks[0]*1000./elapsed,g_meterPerf.meterTicks[1]*1000./elapsed,g_meterPerf.meterTicks[2]*1000./elapsed);
    std::fclose(out);
  }
  g_meterPerf=MeterPerf{};
  for(auto& p:g_perf)p=PerfStat{};
  g_perfLastReport=now;g_perfLastCPU=cpu;
}
static void readMidiSettings(){
  const std::string path=midiSettingsPath();
  g_bankFollowsSelection=GetPrivateProfileIntA("Navigation","BankFollowsSelection",0,path.c_str())!=0;
  g_autoFocusEQEditor=GetPrivateProfileIntA("Display","AutoOpenEQFocusEditor",0,path.c_str())!=0;
  g_mixerSplitOffset=std::clamp((int)GetPrivateProfileIntA("Display","MixerSplitOffset",0,path.c_str()),-260,90);
  for(int i=0;i<8;++i){
    const std::string key="Port"+std::to_string(i);
    g_midiPorts[i]=GetPrivateProfileIntA("MIDI",key.c_str(),-1,path.c_str());
  }
}

static int channelStripFX(MediaTrack* tr);
static int channelEQFX(MediaTrack* tr);
static int stripContainer(MediaTrack* tr);
static std::vector<int> stripChildren(MediaTrack* tr,int container);
static std::vector<int> stripAllFX(MediaTrack* tr);
static int channelPreFX(MediaTrack* tr);
static int trimFX(MediaTrack* tr);
static int stripModuleFX(MediaTrack*,int);
static int stripModuleRole(MediaTrack*,int);
static void reloadStripMaps(bool);
static void clearGRCache();
static int g_stripReloadCommand=0;
static gaccel_register_t g_stripReloadAccel{};
static bool g_stripReloadRegistered=false;
static void installChannelEQSelected();
static int g_eqInstallCommand=0;
static gaccel_register_t g_eqInstallAccel{};
static bool g_eqInstallRegistered=false;
static const char* (*apiResourcePath)()=nullptr;
static int surroundPanFX(MediaTrack* tr);

static COLORREF themeColor(const char* key,COLORREF fallback);
static COLORREF mixColor(COLORREF a,COLORREF b,double t);
static COLORREF contrastInk(COLORREF c);
namespace AutomationPanel {
static HWND window=nullptr;
static int (*getMode)()=nullptr;
static void (*setMode)(int)=nullptr;
static void (*dockAdd)(HWND,const char*,int,bool)=nullptr;
static void (*dockRemove)(HWND)=nullptr;
static bool docked=false;
struct Action {const char* id;const char* label;int mode;int cmd=0;gaccel_register_t accel{};bool registered=false;};
static Action actions[]={
 {"REANUAGE_AUTOMATION_PANEL","Automation Panel",-100},
 {"REANUAGE_AUTO_READ","Read All",1},
 {"REANUAGE_AUTO_WRITE","Write All",3},
 {"REANUAGE_AUTO_TOUCH","Touch",2},
 {"REANUAGE_AUTO_LATCH","Auto-Latch",4},
 {"REANUAGE_AUTO_PREVIEW","Preview",6},
 {"REANUAGE_AUTO_BYPASS","Suspend All",5},
 {"REANUAGE_AUTO_NORMAL","Use track modes",-1},
 {"REANUAGE_FILL_PUNCH","To Punch",100},
 {"REANUAGE_FILL_START","To Start",101},
 {"REANUAGE_FILL_END","To End",102},
 {"REANUAGE_FILL_LOOP","Loop",103},
 {"REANUAGE_SUSP_VOL","Volume",200},
 {"REANUAGE_SUSP_PAN","Pan",201},
 {"REANUAGE_SUSP_MUTE","Mute",202},
 {"REANUAGE_SUSP_EQ","EQ",203},
 {"REANUAGE_SUSP_STRIP","Strip",204},
 {"REANUAGE_SUSP_SEND","Sends",205},
 {"REANUAGE_SUSP_INSERT","Inserts",206},
 {"REANUAGE_SUSP_ALL","All",207},
 {"REANUAGE_READ_VOL","Volume",300},
 {"REANUAGE_READ_PAN","Pan",301},
 {"REANUAGE_READ_MUTE","Mute",302},
 {"REANUAGE_READ_EQ","EQ",303},
 {"REANUAGE_READ_STRIP","Strip",304},
 {"REANUAGE_READ_SEND","Sends",305},
 {"REANUAGE_READ_INSERT","Inserts",306},
 {"REANUAGE_READ_ALL","All",307},
 {"REANUAGE_SHOW_VOL","Volume",400},
 {"REANUAGE_SHOW_PAN","Pan",401},
 {"REANUAGE_SHOW_MUTE","Mute",402},
 {"REANUAGE_SHOW_EQ","EQ",403},
 {"REANUAGE_SHOW_STRIP","Strip",404},
 {"REANUAGE_SHOW_SEND","Sends",405},
 {"REANUAGE_SHOW_INSERT","Inserts",406},
 {"REANUAGE_SHOW_ALL","All",407},
 {"REANUAGE_PREVIEW_SUSPEND","Preview Suspend",500},
 {"REANUAGE_PREVIEW_PUNCH","Punch",501},
 {"REANUAGE_PREVIEW_PLAY","Punch on Play",502},
 {"REANUAGE_PREVIEW_CANCEL","Clear Preview",503},
 {"REANUAGE_JOIN_NOW","Join Now",600},
 {"REANUAGE_TOUCH_ASSIST","Touch Assist",601},
 {"REANUAGE_AUTO_TRIM","Automation Off (Trim/Read)",0},
 {"REANUAGE_TRIM_SWAP_SELECTED","Trim: Swap volume and trim envelopes (selected tracks)",700},
 {"REANUAGE_TRIM_SWAP_ALL","Trim: Swap volume and trim envelopes (all tracks)",701},
  {"REANUAGE_OP_DELETE_ALL","Delete All Automation in Project",800},
  {"REANUAGE_OP_DELETE_SELECTED","Delete Automation of Selected Tracks",801},
  {"REANUAGE_OP_DELETE_RANGE","Delete Automation in Range",802},
  {"REANUAGE_OP_FILL_GAPS","Fill Gaps on Selected Tracks",803},
  {"REANUAGE_OP_FILL_GAPS_CURRENT","Fill Gaps with Current Value (Selected Tracks)",804},
  {"REANUAGE_OP_INITIAL_EVENTS","Create Initial Parameter Events",805},
  {"REANUAGE_OP_FREEZE_TRIM_ALL","Freeze All Trim Automation in Project",806},
  {"REANUAGE_OP_FREEZE_TRIM_SELECTED","Freeze Trim Automation of Selected Tracks",807},
  {"REANUAGE_OP_SNAPSHOT_SAVE","Global Snapshot: Save",808},
  {"REANUAGE_OP_SNAPSHOT_APPLY","Global Snapshot: Apply",809},
  {"REANUAGE_OP_SNAPSHOT_REMOVE","Global Snapshot: Remove",810},
  {"REANUAGE_OP_REDUCE_ALL","Reduce Automation Events",811},
  {"REANUAGE_OP_REDUCE_SELECTED","Reduce Automation Events of Selected Tracks",812},
  {"REANUAGE_OP_SPIKES_ALL","Delete Automation Spikes",813},
  {"REANUAGE_OP_SPIKES_SELECTED","Delete Automation Spikes of Selected Tracks",814}
};
static constexpr int count=sizeof(actions)/sizeof(actions[0]);
static std::string names[count];
static int fillCmd[4]{};
static int (*touchAssistLookup)(const char*)=nullptr;
static int touchAssistCommand(){return touchAssistLookup?touchAssistLookup("_SWS_TOGAUTOADDENVS"):0;}
static int touchAssistState(){const int id=touchAssistCommand();return id>0&&apiJogToggle?apiJogToggle(id):-1;}
static int suspendCmd=0,saveClearCmd=0,restoreCmd=0,clearLatchCmd=0,globalPreviewCmd=0;
static int presetSave[64]{},presetLoad[64]{},presetClear[64]{};
static ReaProject* joinProject=nullptr;
static bool joinReady=false,joinPass=false,joinWasPlaying=false,joinSaving=false;
static ULONGLONG joinLastScan=0;
static bool joinSawWrite=false;
static int (*joinPointCount)(TrackEnvelope*)=nullptr;
static bool (*joinPoint)(TrackEnvelope*,int,double*,double*,int*,double*,bool*)=nullptr;
struct JoinEnvelopeSample{int count;double time,value;};
static std::map<TrackEnvelope*,JoinEnvelopeSample> joinSamples;
static int stopCmd=0,playStopCmd=0,pauseCmd=0,trimSwapCmd=0;
static bool previewSuspended=false,punchOnPlay=false;
static ReaProject* previewProject=nullptr;
static bool wasPlaying=false;
static void (*timeRange)(ReaProject*,bool,bool,double*,double*,bool)=nullptr;
static int selectedPreset=-1,presetScroll=0;
static std::vector<int> occupiedPresets;
static bool occupancyKnown=false;
static int (*envUIState)(TrackEnvelope*)=nullptr;
static std::string fillStatus="Select a Fill function during an active write pass.";
static int (*envCount)(MediaTrack*)=nullptr;
static TrackEnvelope* (*envAt)(MediaTrack*,int)=nullptr;
static TrackEnvelope* (*fxEnv)(MediaTrack*,int,int,bool)=nullptr;
static TrackEnvelope* (*builtinEnv)(MediaTrack*,const char*)=nullptr;
static double (*envInfo)(TrackEnvelope*,const char*)=nullptr;
static bool (*envString)(TrackEnvelope*,const char*,char*,bool)=nullptr;
static void (*adjustWindows)(bool)=nullptr;
static bool hidden[3][8]{}, available[3][8]{};
static const char* envelopeFields[]={"ARM","ACTIVE","VISIBLE"};
// Use native envelope property setters without replacing envelope data.

static std::vector<std::pair<TrackEnvelope*,int>> collect(){
 std::vector<std::pair<TrackEnvelope*,int>> result;
 if(!envCount||!envAt||!envString||!builtinEnv||!envInfo||!fxEnv)return result;
 for(int t=0;t<apiCountTracks(nullptr);++t){
  MediaTrack* tr=apiGetTrack(nullptr,t);if(!tr||isControlRoomTrack(tr))continue;
  std::map<TrackEnvelope*,int> categories;
  const char* keys[]={"<VOLENV","<VOLENV2","<VOLENV3","<MASTERVOLENV","<PANENV","<PANENV2","<WIDTHENV","<WIDTHENV2","<MUTEENV"};
  const int cats[]={0,0,0,0,1,1,1,1,2};
  for(int k=0;k<9;++k)if(auto* e=builtinEnv(tr,keys[k]))categories[e]=cats[k];
  int strip=channelStripFX(tr),eq=channelEQFX(tr),pre=channelPreFX(tr),pan=surroundPanFX(tr),trim=trimFX(tr);
  if(apiFXCount&&apiFXNumParams&&apiFXName)for(int fx:stripAllFX(tr))for(int p=0;p<apiFXNumParams(tr,fx);++p){
   auto* e=fxEnv(tr,fx,p,false);if(!e)continue;
   int c=6;if(fx==pan)c=1;else if(fx==strip||fx==eq||fx==pre||fx==trim){char name[256]{};apiFXName(tr,fx,p,name,sizeof(name));std::string n=name;
    c=(n.rfind("Low ",0)==0||n.rfind("Low Mid ",0)==0||n.rfind("High Mid ",0)==0||n.rfind("High ",0)==0||n.rfind("EQ ",0)==0)?3:4;}
   if(c==6&&stripModuleRole(tr,fx)>=0)c=4;
   categories[e]=c;
  }
  for(int k=0;k<envCount(tr);++k){auto* e=envAt(tr,k);if(!e)continue;auto it=categories.find(e);
   int c=it!=categories.end()?it->second:(envInfo(e,"I_SEND_IDX")>0||envInfo(e,"I_HWOUT_IDX")>0||envInfo(e,"I_RECV_IDX")>0)?5:-1;
   if(c>=0)result.emplace_back(e,c);
  }
 }
 return result;
}
static bool envelopeFlag(TrackEnvelope* e,int group,bool& on,int desired=-1){
 if(!e||!envString||group<0||group>=3)return false;
 const char* key=envelopeFields[group];
 char v[16]{};
 if(!envString(e,key,v,false)||(v[0]!='0'&&v[0]!='1'))return false;
 on=v[0]=='1';
 if(desired<0||on==(desired!=0))return true;
 char set[2]={desired?'1':'0',0};
 if(!envString(e,key,set,true))return false;
 char check[16]{};
 return envString(e,key,check,false)&&check[0]==(desired?'1':'0');
}
static void refreshVisibility(){
 for(int g=0;g<3;++g)for(int i=0;i<8;++i){hidden[g][i]=true;available[g][i]=false;}
 for(auto& p:collect())for(int g=0;g<3;++g){bool on=false;if(!envelopeFlag(p.first,g,on))continue;
  available[g][p.second]=available[g][7]=true;if(on)hidden[g][p.second]=hidden[g][7]=false;}
 for(int g=0;g<3;++g)for(int i=0;i<8;++i)if(!available[g][i])hidden[g][i]=false;
}
static void visibility(int group,int cat){
 refreshVisibility();if(!available[group][cat])return;
 bool enable=hidden[group][cat];if(apiUndoBegin)apiUndoBegin(nullptr);
 // Only the requested flag is changed; ACT, ARM and VIS remain separate.
 int ok=0,failed=0;
 for(auto& p:collect())if(cat==7||p.second==cat){bool on=false;if(envelopeFlag(p.first,group,on,enable?1:0))++ok;else ++failed;}
 fillStatus=std::string(group==0?"Write":group==1?"Read":"Visibility")+(enable?" enabled: ":" disabled: ")+std::to_string(ok)+" envelopes"+(failed?", failed: "+std::to_string(failed):"");
 if(adjustWindows)adjustWindows(false);if(apiJogUpdateArrange)apiJogUpdateArrange();
 if(apiUndoEnd)apiUndoEnd(nullptr,group==0?"ReaNuage: Suspend/resume automation write":group==1?"ReaNuage: Suspend/resume automation read":"ReaNuage: Change automation envelope visibility",-1);
 refreshVisibility();
 for(auto& a:actions)if(a.cmd&&apiJogRefreshToolbar)apiJogRefreshToolbar(a.cmd);
}
static int activeWriters(){
 if(!envUIState||!envCount||!envAt)return -1;
 int n=0;
 for(int t=-1;t<apiCountTracks(nullptr);++t){
  MediaTrack* tr=t<0?(apiGetMasterTrack?apiGetMasterTrack(nullptr):nullptr):apiGetTrack(nullptr,t);
  if(!tr||isControlRoomTrack(tr))continue;
  for(int k=0;k<envCount(tr);++k){auto* e=envAt(tr,k);if(e&&(envUIState(e)&2))++n;}
 }
 return n;
}
static ReaProject* currentFillProject(){return apiWheelProject?apiWheelProject(-1,nullptr,0):nullptr;}
static void runFill(int j){
 if(j<0||j>=4||!fillCmd[j]||!apiJogCommand)return;
 apiJogCommand(fillCmd[j],0);
 fillStatus=std::string(actions[8+j].label)+": native action sent";
 if(window)InvalidateRect(window,nullptr,FALSE);
}

static void refreshPresets(){
 occupiedPresets.clear();occupancyKnown=false;
 if(!apiJogToggle)return;
 for(int i=0;i<62;++i)if(presetLoad[i]){
  int v=apiJogToggle(presetLoad[i]);
  if(v==1){occupancyKnown=true;occupiedPresets.push_back(i);}
 }
 if(std::find(occupiedPresets.begin(),occupiedPresets.end(),selectedPreset)==occupiedPresets.end())selectedPreset=-1;
 presetScroll=std::clamp(presetScroll,0,std::max(0,(int)occupiedPresets.size()-8));
}
static int currentMode(){
 // The native Preview action owns the mode. Prefer its explicit feedback
 // where available; the API documents only -1..5 for global overrides.
 if(globalPreviewCmd&&apiJogToggle&&apiJogToggle(globalPreviewCmd)==1)return 6;
 return getMode?getMode():-999;
}
static bool previewReady(){return currentMode()==6;}
static bool activatePreview(){
 if(!globalPreviewCmd||!apiJogCommand)return false;
 if(!previewReady())apiJogCommand(globalPreviewCmd,0);
 return true;
}
static void refreshAutoActions(){for(auto& a:actions)if(a.cmd&&apiJogRefreshToolbar)apiJogRefreshToolbar(a.cmd);if(window)InvalidateRect(window,nullptr,FALSE);}
// A transport-stop hook captures exact final latches before REAPER
// clears them. The watcher also keeps a live checkpoint for stop paths
// that do not go through the command hook (end of project, external sync).
static bool joinWriteMode(){
 const int mode=currentMode();
 return mode!=0&&mode!=1&&mode!=5&&mode!=6;
}
static bool scanJoinChanges(bool baseline){
 if(!envCount||!envAt||!joinPointCount||!joinPoint)return false;
 bool changed=false;
 std::map<TrackEnvelope*,JoinEnvelopeSample> next;
 for(int t=-1;t<apiCountTracks(nullptr);++t){
  auto* tr=t<0?(apiGetMasterTrack?apiGetMasterTrack(nullptr):nullptr):apiGetTrack(nullptr,t);if(!tr||isControlRoomTrack(tr))continue;
  const int global=currentMode(),mode=global<0?(apiGetAutoMode?apiGetAutoMode(tr):0):global;
  for(int k=0;k<envCount(tr);++k){
   auto* e=envAt(tr,k);if(!e)continue;
   int n=joinPointCount(e);double time=0.,value=0.;if(n>0)joinPoint(e,n-1,&time,&value,nullptr,nullptr,nullptr);
   next[e]={n,time,value};
   if(baseline||mode<2||mode>4)continue;
   bool arm=false,act=false;if(!envelopeFlag(e,0,arm)||!envelopeFlag(e,1,act)||!arm||!act)continue;
   auto old=joinSamples.find(e);
   if(old==joinSamples.end()?n>0:(n!=old->second.count||time!=old->second.time||value!=old->second.value))changed=true;
  }
 }
 joinSamples.swap(next);return changed;
}
static void saveJoin(bool force=false){
 if(joinSaving||!apiJogCommand||!presetSave[62]||!presetLoad[62]||!joinWriteMode()||(!force&&activeWriters()<=0))return;
 joinSaving=true;
 apiJogCommand(presetSave[62],0);
 joinSaving=false;joinReady=true;joinPass=true;
}
static void resolveFill();
static ULONGLONG nativeActionRetry=0;
static void ensureNativeActions(){
 if(globalPreviewCmd&&presetSave[62]&&presetLoad[62]&&presetSave[63]&&presetLoad[63]&&clearLatchCmd&&fillCmd[0]&&fillCmd[1]&&fillCmd[2]&&fillCmd[3])return;
 const auto now=GetTickCount64();if(nativeActionRetry&&now-nativeActionRetry<1000)return;
 nativeActionRetry=now;resolveFill();
 if(window)InvalidateRect(window,nullptr,FALSE);
}
static void watchJoin(){
 ensureNativeActions();
 auto* project=currentFillProject();
 if(project!=joinProject){joinProject=project;joinReady=false;joinPass=false;joinWasPlaying=false;joinLastScan=0;joinSawWrite=false;joinSamples.clear();}
 const bool playing=apiPlayState&&(apiPlayState()&1);
 if(!playing){
  if(joinWasPlaying&&joinPass){fillStatus="Join: last writing pass saved to preset 63";refreshAutoActions();}
  joinWasPlaying=false;joinPass=false;joinSawWrite=false;
  const auto now=GetTickCount64();if(now-joinLastScan>=100){joinLastScan=now;scanJoinChanges(true);}return;
 }
 if(!joinWasPlaying){joinPass=false;joinSawWrite=false;joinLastScan=0;}
 joinWasPlaying=true;
 const auto now=GetTickCount64();
 if(now-joinLastScan>=50){
  joinLastScan=now;
  const bool changed=scanJoinChanges(false);
  const int writers=activeWriters();
  if(writers>0||changed){joinSawWrite=true;saveJoin(true);}
 }
}
static void beforeStop(){
 ensureNativeActions();
 if(!apiPlayState||!(apiPlayState()&1))return;
 if(joinProject!=currentFillProject()){joinProject=currentFillProject();joinReady=false;joinPass=false;}
 joinWasPlaying=true;
 const bool changed=scanJoinChanges(false);
 const int writers=activeWriters();
 if(writers>0||changed)joinSawWrite=true;
 if(writers>0||changed||(!joinPass&&joinSawWrite))saveJoin(true);
 char msg[160];snprintf(msg,sizeof(msg),"[ReaNuage] Join stop: writers=%d changed=%d captured=%d save63=%d\\n",writers,(int)changed,(int)joinPass,presetSave[62]);OutputDebugStringA(msg);
}
static void joinNow(){
 if(!joinReady||joinProject!=currentFillProject()||!apiJogCommand||!presetLoad[62]){
  fillStatus="Join: no captured writing pass in this project";refreshAutoActions();return;
 }
 apiJogCommand(presetLoad[62],0);
 fillStatus="Join: restored latch preset 63";refreshAutoActions();
}
static void observeStopCommand(int cmd){
 ensureNativeActions();
 if(joinSaving||!apiPlayState||!(apiPlayState()&1))return;
 if((stopCmd&&cmd==stopCmd)||(playStopCmd&&cmd==playStopCmd)||(pauseCmd&&cmd==pauseCmd))beforeStop();
}
static bool punchPreview(){
 if(!previewReady()||previewSuspended||!setMode){fillStatus="Enable Preview and resume before punching";return false;}
 setMode(4);punchOnPlay=false;
 fillStatus="Punch: Auto-Latch";refreshAutoActions();return true;
}
static void previewCommand(int i){
 if(i==36){
  if(!setMode||!apiJogCommand||!presetSave[63]||!presetLoad[63]||!clearLatchCmd){fillStatus="Suspend: native preset 64 or clear-latches action unavailable";return;}
  if(previewSuspended){
   if(previewProject!=currentFillProject()||!getMode||getMode()!=1){previewSuspended=false;fillStatus="Suspended preview no longer belongs to this project/mode";return;}
   if(!activatePreview()){fillStatus="Native global Latch Preview action unavailable";return;}
    apiJogCommand(presetLoad[63],0);previewSuspended=false;
   fillStatus="Preview restored from preset 64";
  }else{
   if(!previewReady()){fillStatus="Enable Preview first";return;}
   apiJogCommand(presetSave[63],0);apiJogCommand(clearLatchCmd,0);setMode(1);
   previewSuspended=true;punchOnPlay=false;previewProject=currentFillProject();
   fillStatus="Preview suspended: Read (preset 64)";
  }
  refreshAutoActions();return;
 }
 if(!previewReady()||previewSuspended){fillStatus="Enable Preview first";return;}
 if(i==37)punchPreview();
 else if(i==38){punchOnPlay=!punchOnPlay;previewProject=currentFillProject();wasPlaying=apiPlayState&&(apiPlayState()&1);fillStatus=punchOnPlay?"Punch armed for next Play":"Punch on Play cancelled";}
 else if(i==39&&clearLatchCmd&&apiJogCommand){apiJogCommand(clearLatchCmd,0);fillStatus="Preview latches cleared";}
 refreshAutoActions();
}
static void servicePreview(){
 ensureNativeActions();
 bool playing=apiPlayState&&(apiPlayState()&1);
 if(previewSuspended&&(previewProject!=currentFillProject()||!getMode||getMode()!=1))previewSuspended=false;
 if(punchOnPlay&&(!previewReady()||previewProject!=currentFillProject()))punchOnPlay=false;
 if(punchOnPlay&&playing&&!wasPlaying)punchPreview();
 wasPlaying=playing;
}
static void resolveFill(){
 const char* labels[]={"Automation: Write current values for actively-writing envelopes from cursor to first touch position","Automation: Write current values for actively-writing envelopes from cursor to start of project","Automation: Write current values for actively-writing envelopes from cursor to end of project","Automation: Write current values for actively-writing envelopes to time selection"};
 if(!apiTransportSection||!apiTransportEnumAction)return;
 auto* section=apiTransportSection(0);if(!section)return;
 for(int i=0,miss=0;i<50000&&miss<128;++i){const char* name=nullptr;int id=apiTransportEnumAction(section,i,&name);if(id<=0||!name){++miss;continue;}miss=0;for(int j=0;j<4;++j)if(!strcmp(name,labels[j]))fillCmd[j]=id;
 if(!strcmp(name,"Global automation override: All automation in latch preview mode"))globalPreviewCmd=id;
  if(!strcmp(name,"Automation: Save and clear all track envelope latches if any, otherwise restore saved latches"))suspendCmd=id;
 if(!strcmp(name,"Automation: Save and clear all track envelope latches"))saveClearCmd=id;
 if(!strcmp(name,"Automation: Restore all saved track envelope latches"))restoreCmd=id;
 if(!strcmp(name,"Automation: Clear all track envelope latches"))clearLatchCmd=id;
 if(!strcmp(name,"Transport: Stop"))stopCmd=id;
 if(!strcmp(name,"Transport: Play/stop"))playStopCmd=id;
 if(!strcmp(name,"Transport: Pause"))pauseCmd=id;
  if(!strcmp(name,"Track: Swap volume envelope and trim envelope"))trimSwapCmd=id;
 int slot=0,n=0;
 const char* savePrefixes[]={"Automation: Save latch preset %d for all tracks%n","Automation: Save latch preset %d%n","Automation: Save current latch state to preset %d%n"};
 const char* loadPrefixes[]={"Automation: Load latch preset %d for all tracks%n","Automation: Load latch preset %d%n","Automation: Restore latch preset %d%n"};
 for(auto fmt:savePrefixes){n=0;if(sscanf(name,fmt,&slot,&n)==1&&n>0&&name[n]==0&&slot>=1&&slot<=64)presetSave[slot-1]=id;}
 for(auto fmt:loadPrefixes){n=0;if(sscanf(name,fmt,&slot,&n)==1&&n>0&&name[n]==0&&slot>=1&&slot<=64)presetLoad[slot-1]=id;}
 n=0;
 if(sscanf(name,"Automation: Save latch preset %d for all tracks%n",&slot,&n)==1&&n>0&&name[n]==0&&slot>=1&&slot<=64)presetSave[slot-1]=id;
 n=0;if(sscanf(name,"Automation: Load latch preset %d for all tracks%n",&slot,&n)==1&&n>0&&name[n]==0&&slot>=1&&slot<=64)presetLoad[slot-1]=id;
 n=0;if(sscanf(name,"Automation: Clear latch preset %d%n",&slot,&n)==1&&n>0&&name[n]==0&&slot>=1&&slot<=64)presetClear[slot-1]=id;}
 {char msg[160];snprintf(msg,sizeof(msg),"[ReaNuage] Preview native commands: save64=%d load64=%d clear=%d\n",presetSave[63],presetLoad[63],clearLatchCmd);OutputDebugStringA(msg);}
 for(int j=0;j<4;++j){char msg[128];std::snprintf(msg,sizeof(msg),"[ReaNuage] Fill %s native command=%d\n",actions[8+j].label,fillCmd[j]);OutputDebugStringA(msg);}
}
static bool trimSafe(){
 return apiPlayState&&apiPlayState()==0&&currentMode()!=6&&!previewSuspended&&!punchOnPlay;
}
static bool trimEnabled(bool all){
 if(!trimSwapCmd||!apiJogCommand||!trimSafe()||!apiSetTrackSelected||!apiGetVal)return false;
 for(auto* t:CRNative::mixTracks())if(all||apiGetVal(t,"I_SELECTED")>.5)return true;
 return false;
}
// Native action is reversible. Do not fabricate a persistent trim flag.
static void swapTrim(bool all){
 if(!trimSwapCmd)resolveFill();
 if(!trimSafe()){fillStatus="Stop playback and exit Preview before swapping trim envelopes.";refreshAutoActions();return;}
 if(!trimEnabled(all)){fillStatus=trimSwapCmd?"Trim: select a regular track first":"Native volume/trim swap action unavailable";refreshAutoActions();return;}
 finishWheelUndo();
 ReaProject* project=currentFillProject();
 if(!project){fillStatus="Trim: no current project";refreshAutoActions();return;}
 if(currentMode()==-1&&apiGetAutoMode&&apiCountTracks&&apiGetTrack&&apiGetVal){
   for(int i=0;i<apiCountTracks(project);++i){
     auto* tr=apiGetTrack(project,i);
     if(tr&&!isControlRoomTrack(tr)&&(all||apiGetVal(tr,"I_SELECTED")>.5)&&apiGetAutoMode(tr)==5){
       fillStatus="Trim: leave track Latch Preview before swapping envelopes.";refreshAutoActions();return;
     }
   }
 }
 std::vector<std::pair<MediaTrack*,bool>> selection;
 {
   if(apiGetMasterTrack)if(auto* t=apiGetMasterTrack(project))selection.emplace_back(t,apiGetVal(t,"I_SELECTED")>.5);
   for(int i=0;i<apiCountTracks(project);++i)if(auto* t=apiGetTrack(project,i))selection.emplace_back(t,apiGetVal(t,"I_SELECTED")>.5);
 }
 const bool wasBusy=g_surfaceSelectionBusy;g_surfaceSelectionBusy=true;
 const bool undo=apiUndoBegin&&apiUndoEnd;if(undo)apiUndoBegin(project);
 {
   JogRefreshScope noFlicker;
   for(auto& p:selection){
     const bool master=apiGetMasterTrack&&p.first==apiGetMasterTrack(project);
     const bool want=!master&&!isControlRoomTrack(p.first)&&(all||p.second);
     if(p.second!=want)apiSetTrackSelected(p.first,want);
   }
   apiJogCommand(trimSwapCmd,0);
   for(auto& p:selection)if((apiGetVal(p.first,"I_SELECTED")>.5)!=p.second)apiSetTrackSelected(p.first,p.second);
 }
 g_surfaceSelectionBusy=wasBusy;
 if(undo)apiUndoEnd(project,all?"ReaNuage: Swap volume and trim envelopes (all tracks)":"ReaNuage: Swap volume and trim envelopes (selected tracks)",-1);
 if(apiJogUpdateArrange)apiJogUpdateArrange();
 refreshVisibility();
 fillStatus=all?"Trim: native swap sent for all regular tracks; repeat to swap back.":"Trim: native swap sent for selected tracks; repeat on same selection to swap back.";
 refreshAutoActions();
}
static void close(){if(window){if(docked&&dockRemove)dockRemove(window);docked=false;DestroyWindow(window);window=nullptr;}}
// Operations are independent registered actions and share the menu's guards.
static constexpr int opBase=45,opCount=15;
static int (*opCountAI)(TrackEnvelope*)=nullptr;
static bool (*opDeleteRange)(TrackEnvelope*,double,double)=nullptr;
static bool (*opSort)(TrackEnvelope*)=nullptr;
static int (*opGetState)(ReaProject*,const char*,const char*,char*,int)=nullptr;
static int (*opSetState)(ReaProject*,const char*,const char*,const char*)=nullptr;
static int opFreezeCmd=0;
static const char* snapshotSection="ReaNuageAutomation";
static const char* snapshotKey="GlobalSnapshotV1";
static constexpr int snapshotLimit=4*1024*1024;
static std::vector<MediaTrack*> opTracks(ReaProject* project,bool selectedOnly){
  std::vector<MediaTrack*> out;
  if(!project||!apiCountTracks||!apiGetTrack||!apiGetVal)return out;
  // Keep tempo and master/monitoring infrastructure out of these mixer operations.
  for(int i=0;i<apiCountTracks(project);++i){auto* t=apiGetTrack(project,i);if(t&&!isControlRoomTrack(t)&&(!selectedOnly||apiGetVal(t,"I_SELECTED")>.5))out.push_back(t);}
  return out;
}
static bool opSafe(ReaProject* p){
  if(!p||!apiPlayState||apiPlayState()!=0||previewSuspended||punchOnPlay)return false;
  const int mode=currentMode();
  if(mode!= -1&&mode!=0&&mode!=1&&mode!=5)return false;
  if(mode==-1&&apiGetAutoMode){for(auto* t:opTracks(p,false))if(apiGetAutoMode(t)>1)return false;}
  return true;
}
static bool opSelected(int op){return op==1||op==3||op==4||op==7||op==12||op==14;}
static int opRemoveCmd(){return touchAssistLookup?touchAssistLookup("_S&M_REMOVE_ALLENVS"):0;}
static int opResolveFreeze(){
  if(opFreezeCmd)return opFreezeCmd;
  if(!apiTransportSection||!apiTransportEnumAction)return 0;
  auto* section=apiTransportSection(0);if(!section)return 0;
  for(int i=0,miss=0;i<50000&&miss<128;++i){
    const char* n=nullptr;int id=apiTransportEnumAction(section,i,&n);if(id<=0||!n){++miss;continue;}miss=0;
    if(!strcmp(n,"Track: Apply trim envelope to volume envelope, clear trim envelope")){opFreezeCmd=id;break;}
  }
  return opFreezeCmd;
}
static bool opHasSnapshot(ReaProject* p){
  char b[32]{};return p&&opGetState&&opGetState(p,snapshotSection,snapshotKey,b,sizeof(b))>0&&b[0];
}
static bool opAvailable(int op){
  auto* p=currentFillProject();if(op<0||op>=opCount||!opSafe(p))return false;
  if(op==3||op==4||op==5)return false; // REAPER has no native virgin territories or all-parameter initializer.
  if(op==9||op==10)return opGetState&&opSetState&&opHasSnapshot(p)&&(op==10||(apiSetVal&&apiFXSetNormalized&&apiTrackString&&apiFXGUID&&apiFXNumParams));
  if(op==8)return opSetState&&opGetState&&apiTrackString&&apiGetVal&&apiFXGUID&&apiFXNormalized&&apiFXNumParams;
  if(opTracks(p,opSelected(op)).empty())return false;
  if(op==0||op==1)return opRemoveCmd()>0&&apiJogCommand&&apiSetTrackSelected;
  if(op==6||op==7)return opResolveFreeze()>0&&apiJogCommand&&apiSetTrackSelected;
  if(!envAt||!envCount||!joinPoint||!joinPointCount||!opCountAI||!opDeleteRange||!opSort)return false;
  if(op==2){double a=0,b=0;if(!timeRange)return false;timeRange(p,false,false,&a,&b,false);return b>a;}
  return op>=11;
}
static std::string opTrackID(MediaTrack* t){char b[128]{};return t&&apiTrackString&&apiTrackString(t,"GUID",b,false)?b:"";}
static std::string opFXID(MediaTrack* t,int fx){
  auto* g=apiFXGUID?apiFXGUID(t,fx):nullptr;if(!g)return {};
  static const char hex[]="0123456789abcdef";std::string out;const auto* bytes=reinterpret_cast<const unsigned char*>(g);
  for(size_t i=0;i<sizeof(GUID);++i){out+=hex[bytes[i]>>4];out+=hex[bytes[i]&15];}return out;
}
static unsigned opParamSignature(MediaTrack* t,int fx,int p){
  char b[512]{};if(!apiFXName||!apiFXName(t,fx,p,b,sizeof(b)))return 0;
  unsigned h=2166136261u;for(const unsigned char* a=reinterpret_cast<unsigned char*>(b);*a;++a)h=(h^*a)*16777619u;return h;
}
static const char* opTrackProps[]={"D_VOL","D_PAN","D_WIDTH","D_DUALPANL","D_DUALPANR","B_MUTE"};
static const char* opSendProps[]={"D_VOL","D_PAN","B_MUTE"};
static std::string opSendID(MediaTrack* t,int i){
  if(!apiSendValue)return {};
  // P_DESTTRACK is a pointer transported through GetSetTrackSendInfo,
  // not GetTrackSendInfo_Value. Resolve through the pointer-return API.
  using SendInfo=void*(*)(MediaTrack*,int,int,const char*,void*);
  static auto info=(SendInfo)g_host->GetFunc("GetSetTrackSendInfo");
  auto* d=info?static_cast<MediaTrack*>(info(t,0,i,"P_DESTTRACK",nullptr)):nullptr;
  std::string id=opTrackID(d);if(id.empty())return {};
  for(const char* key:{"I_SRCCHAN","I_DSTCHAN","I_MIDIFLAGS"})id+=":"+std::to_string((int)apiSendValue(t,0,i,key));
  return id;
}
static std::map<std::string,int> opUniqueSends(MediaTrack* t){
  std::map<std::string,int> ids;if(!apiSendCount||!apiSendValue)return ids;
  for(int i=0;i<apiSendCount(t,0);++i){auto id=opSendID(t,i);if(id.empty())continue;auto it=ids.find(id);if(it==ids.end())ids[id]=i;else it->second=-1;}return ids;
}
static void opSnapshot(ReaProject* p,int op){
  if(op==10){opSetState(p,snapshotSection,snapshotKey,"");fillStatus="Global snapshot removed";return;}
  if(op==8){
    std::ostringstream out;out.imbue(std::locale::classic());out<<std::setprecision(17)<<"RN1 ";
    int n=0;
    for(auto* t:opTracks(p,false)){
      auto id=opTrackID(t);if(id.empty())continue;
      for(int k=0;k<6;++k){const double v=apiGetVal(t,opTrackProps[k]);if(std::isfinite(v)){out<<"T "<<id<<" "<<k<<" "<<v<<" ";++n;}}
      for(int fx:stripAllFX(t)){
        auto f=opFXID(t,fx);if(f.empty())continue;
        for(int k=0;k<apiFXNumParams(t,fx);++k){const double v=apiFXNormalized(t,fx,k);const unsigned sig=opParamSignature(t,fx,k);if(sig&&std::isfinite(v)&&v>=0.&&v<=1.){out<<"F "<<id<<" "<<f<<" "<<k<<" "<<sig<<" "<<v<<" ";++n;}}
      }
      for(auto& pair:opUniqueSends(t))if(pair.second>=0)for(int k=0;k<3;++k){double v=apiSendValue(t,0,pair.second,opSendProps[k]);if(std::isfinite(v)){out<<"S "<<id<<" "<<pair.first<<" "<<k<<" "<<v<<" ";++n;}}
      if(static_cast<std::streamoff>(out.tellp())>snapshotLimit-64){fillStatus="Snapshot too large; existing snapshot preserved";return;}
    }
    out<<"END";std::string data=out.str();if(n<=0||data.size()>=snapshotLimit){fillStatus="No snapshot saved";return;}
    opSetState(p,snapshotSection,snapshotKey,data.c_str());
    std::vector<char> verify(data.size()+2,0);
    if(opGetState(p,snapshotSection,snapshotKey,verify.data(),(int)verify.size())<=0||data!=verify.data()){fillStatus="Snapshot storage verification failed";return;}
    fillStatus="Global snapshot saved: "+std::to_string(n)+" mixer values";return;
  }
  if(!apiSetVal||!apiFXSetNormalized){fillStatus="Snapshot restore API unavailable";return;}
  std::vector<char> buf(snapshotLimit,0);if(opGetState(p,snapshotSection,snapshotKey,buf.data(),(int)buf.size())<=0||buf.back()!=0){fillStatus="Snapshot missing or unreadable";return;}
  std::istringstream in(buf.data());in.imbue(std::locale::classic());
  std::string tag;if(!(in>>tag)||tag!="RN1"){fillStatus="Unknown snapshot format";return;}
  struct Rec{char type;std::string track,other;int k;unsigned sig;double v;};std::vector<Rec> records;
  // Parse the complete snapshot before touching the project.
  bool ended=false;
  while(in>>tag){if(tag=="END"){ended=true;break;}Rec x{};if(tag=="T"){x.type='T';if(!(in>>x.track>>x.k>>x.v)||x.k<0||x.k>=6)break;}
    else if(tag=="F"){x.type='F';if(!(in>>x.track>>x.other>>x.k>>x.sig>>x.v)||x.k<0||x.v<0.||x.v>1.)break;}
    else if(tag=="S"){x.type='S';if(!(in>>x.track>>x.other>>x.k>>x.v)||x.k<0||x.k>=3)break;}else break;
    if(!std::isfinite(x.v))break;records.push_back(std::move(x));tag.clear();
  }
  if(!ended||records.empty()||(in>>tag)){fillStatus="Invalid or incomplete snapshot; no changes applied";return;}
  std::map<std::string,MediaTrack*> tracks;std::map<MediaTrack*,std::map<std::string,int>> fxIDs,sends;
  for(auto* t:opTracks(p,false)){tracks[opTrackID(t)]=t;for(int fx:stripAllFX(t)){auto f=opFXID(t,fx);if(!f.empty())fxIDs[t][f]=fx;}sends[t]=opUniqueSends(t);}
  int n=0,skipped=0;
  for(const auto& x:records){
    auto it=tracks.find(x.track);if(it==tracks.end()){++skipped;continue;}auto* t=it->second;bool ok=false;
    if(x.type=='T')ok=apiSetVal(t,opTrackProps[x.k],x.v);
    else if(x.type=='F'){auto f=fxIDs[t].find(x.other);if(f!=fxIDs[t].end()&&x.k<apiFXNumParams(t,f->second)&&opParamSignature(t,f->second,x.k)==x.sig)ok=apiFXSetNormalized(t,f->second,x.k,x.v);}
    else{auto si=sends[t].find(x.other);if(apiSetSendValue&&si!=sends[t].end()&&si->second>=0)ok=apiSetSendValue(t,0,si->second,opSendProps[x.k],x.v);}
    if(ok)++n;else ++skipped;
  }
  fillStatus="Snapshot applied: "+std::to_string(n)+" values; skipped "+std::to_string(skipped);
}
static void opNativeSelection(ReaProject* p,int cmd,bool selectedOnly){
  // Native actions own envelope/automation-item removal and trim baking.
  // Temporarily select only intended regular tracks, restoring selection.
  std::vector<std::pair<MediaTrack*,bool>> saved;
  if(apiGetMasterTrack)if(auto* t=apiGetMasterTrack(p))saved.emplace_back(t,apiGetVal(t,"I_SELECTED")>.5);
  for(int i=0,n=apiCountTracks(p);i<n;++i)if(auto* t=apiGetTrack(p,i))saved.emplace_back(t,apiGetVal(t,"I_SELECTED")>.5);
  const bool wasBusy=g_surfaceSelectionBusy;g_surfaceSelectionBusy=true;
  {JogRefreshScope scope;
    auto* master=apiGetMasterTrack?apiGetMasterTrack(p):nullptr;
    for(auto& x:saved){bool want=x.first!=master&&!isControlRoomTrack(x.first)&&(!selectedOnly||x.second);if(want!=x.second)apiSetTrackSelected(x.first,want);}
    apiJogCommand(cmd,0);
    for(auto& x:saved)if((apiGetVal(x.first,"I_SELECTED")>.5)!=x.second)apiSetTrackSelected(x.first,x.second);
  }
  g_surfaceSelectionBusy=wasBusy;
}
struct OpPoint{double t=0,v=0,tension=0;int shape=0;};
static void opEditPoints(ReaProject* p,int op){
  double a=0,b=0;if(op==2)timeRange(p,false,false,&a,&b,false);
  int changed=0,skipped=0;
  for(auto* t:opTracks(p,opSelected(op)))for(int i=0;i<envCount(t);++i){
    auto* e=envAt(t,i);if(!e)continue;
    // Do not edit pooled/looped item contents or underlying points on
    // an item-bearing envelope without an explicit automation-item policy.
    if(opCountAI(e)>0){++skipped;continue;}
    int n=joinPointCount(e);if(n<=0)continue;
    if(op==2){int before=n;opDeleteRange(e,a,b);opSort(e);changed+=std::max(0,before-joinPointCount(e));continue;}
    if(n<3)continue;
    std::vector<OpPoint> points;points.reserve(n);
    for(int k=0;k<n;++k){OpPoint q;if(!joinPoint(e,k,&q.t,&q.v,&q.shape,&q.tension,nullptr)){points.clear();break;}points.push_back(q);}
    if((int)points.size()!=n)continue;
    // Conservative reduction: remove only exactly collinear linear points,
    // preserving shapes, discrete transitions, endpoints and duplicate times.
    // Spike cleanup requires a short isolated excursion returning to a flat baseline.
    std::vector<int> remove;
    for(int k=1;k<n-1;++k){
      const auto& x=points[k-1];const auto& y=points[k];const auto& z=points[k+1];
      if(x.shape!=0||y.shape!=0||!(x.t<y.t&&y.t<z.t))continue;
      const double scale=std::max({1.,std::abs(x.v),std::abs(y.v),std::abs(z.v)});
      const double eps=scale*1.e-9;
      if(op==11||op==12){
        const double line=x.v+(z.v-x.v)*(y.t-x.t)/(z.t-x.t);
        if(std::abs(y.v-line)<=eps)remove.push_back(k);
      }else{
        if(z.t-x.t<=.100&&std::abs(x.v-z.v)<=eps&&std::abs(y.v-x.v)>scale*.001){
          if(remove.empty()||k-remove.back()>2)remove.push_back(k);
        }
      }
    }
    // Delete by a narrow time range bounded by neighboring points; no
    // selection changes and no effect on unrelated envelopes.
    for(auto it=remove.rbegin();it!=remove.rend();++it){int k=*it;
      if(opDeleteRange(e,(points[k-1].t+points[k].t)*.5,(points[k].t+points[k+1].t)*.5))++changed;
    }
    opSort(e);
  }
  fillStatus=std::to_string(changed)+" automation points removed; "+std::to_string(skipped)+" item-bearing envelopes skipped";
}
static void executeOperation(int op){
  if(op<0||op>=opCount)return;auto* p=currentFillProject();
  if(!opAvailable(op)){fillStatus="Operation unavailable: stop playback, exit writing/Preview, and check selection or required API.";if(op==3||op==4||op==5)fillStatus="Operation needs explicit virgin-territory / initial-parameter support.";refreshAutoActions();return;}
  const char* title=actions[opBase+op].label;
  std::string question=std::string(title)+"?\n\nThis affects regular track automation or mixer values only; master and take automation are excluded.";
  if(op==2||op>=11)question+="\nEnvelopes containing automation items are skipped.";
  if(op==8&&opHasSnapshot(p))question+="\nThis overwrites the previous project snapshot.";
  if(op==9)question+="\nRestores mixer values, not envelope data. Active read automation may reassert its values.";
  if(op>=13)question+="\nOnly isolated linear excursions returning to the same value within 100 ms are removed.";
  if(MessageBoxA(window?window:g_host->hwnd_main,question.c_str(),"ReaNuage Automation",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES)return;
  if(p!=currentFillProject()||!opAvailable(op))return;
  finishWheelUndo();const bool undo=apiUndoBegin&&apiUndoEnd;if(undo)apiUndoBegin(p);
  if(op==0||op==1||op==6||op==7){opNativeSelection(p,op<2?opRemoveCmd():opResolveFreeze(),opSelected(op));fillStatus=std::string(title)+": native action executed";}
  else if(op>=8&&op<=10)opSnapshot(p,op);
  else opEditPoints(p,op);
  if(undo)apiUndoEnd(p,title,-1);
  if(adjustWindows)adjustWindows(false);if(apiJogUpdateArrange)apiJogUpdateArrange();
  refreshVisibility();refreshAutoActions();
}
static void execute(int i){
 if(i==0)return;
 if(i>=opBase){executeOperation(i-opBase);return;}
 ensureNativeActions();
 // Use the native global Preview command rather than the undocumented
 // SetGlobalAutomationOverride(6). Do not touch envelopes or latch presets.
 if(i==5){
  if(activatePreview()){previewSuspended=false;punchOnPlay=false;}
  else fillStatus="Native global Latch Preview action unavailable";
  refreshAutoActions();return;
 }
 if(i==43||i==44){swapTrim(i==44);return;}
 if(i==42){if(setMode){previewSuspended=false;punchOnPlay=false;setMode(0);refreshAutoActions();}}
 else if(i==41){const int id=touchAssistCommand();if(id>0&&apiJogCommand){apiJogCommand(id,0);fillStatus=touchAssistState()==1?"Touch Assist enabled":"Touch Assist disabled";}else fillStatus="Touch Assist: SWS action unavailable";refreshAutoActions();}
 else if(i==40){joinNow();}
 else if(i>=36){previewCommand(i);}
 else if(i>=12){visibility((i-12)/8,(i-12)%8);}
 else if(i>=8){
  int j=i-8;if(!fillCmd[j])resolveFill();
  if(!fillCmd[j])fillStatus="Native Fill action unavailable";
  else runFill(j);
 }
 else if(getMode&&setMode){int mode=actions[i].mode;previewSuspended=false;punchOnPlay=false;setMode(currentMode()==mode?-1:mode);
 for(auto& a:actions)if(a.cmd&&apiJogRefreshToolbar)apiJogRefreshToolbar(a.cmd);}
 if(window)InvalidateRect(window,nullptr,FALSE);
}
// Flat modern Nuendo-inspired layout with theme-relative contrast.
struct AutoPalette {COLORREF bg,ink,face,edge,header,well,active,disabled,muted;};
static AutoPalette palette(){
 const COLORREF bg=themeColor("col_main_bg2",RGB(38,40,42)),ink=themeColor("col_main_text2",RGB(222,224,225)),opposite=contrastInk(ink);
 return {bg,ink,mixColor(bg,ink,.12),mixColor(bg,ink,.23),mixColor(bg,opposite,.28),
   mixColor(bg,opposite,.15),mixColor(bg,ink,.83),mixColor(bg,ink,.07),mixColor(bg,ink,.40)};
}
static RECT logicalRect(int x,int y,int w,int h,int width){
 return RECT{MulDiv(x,width,934),y,MulDiv(x+w,width,934),y+h};
}
static RECT buttonRect(int i,int width){
 if(i>=1&&i<=7){
   if(i==5)return logicalRect(160,91,140,21,width);
   const int xs[]={0,16,49,166,267,0,116,82};
   const int ws[]={0,31,31,99,104,0,48,32};
   return logicalRect(xs[i],31,ws[i],24,width);
 }
 if(i>=8&&i<12)return logicalRect(16,91+(i-8)*23,140,21,width);
 if(i==42)return logicalRect(423,31,79,24,width);
 if(i==43)return logicalRect(506,31,108,24,width);
 if(i==44)return logicalRect(618,31,108,24,width);
 if(i==40)return logicalRect(16,229,140,21,width);
 if(i>=36&&i<=38)return logicalRect(160,114+(i-36)*23,140,21,width);
 if(i==39)return logicalRect(160,229,140,21,width);
 if(i==41)return logicalRect(160,206,140,21,width);
 if(i>=12&&i<36){
   const int group=(i-12)/8,cat=(i-12)%8;
   const int columns[]={644,500,788};
   const int rows[]={0,1,6,2,3,4,5,8};
   return logicalRect(columns[group],91+rows[cat]*23,130,21,width);
 }
 return RECT{};
}
static void fill(HDC dc,RECT r,COLORREF c){HBRUSH b=CreateSolidBrush(c);FillRect(dc,&r,b);DeleteObject(b);}
static void centered(HDC dc,RECT r,const char* text,COLORREF color){
 SetTextColor(dc,color);DrawTextA(dc,text,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
}
static void flatButton(HDC dc,RECT r,const char* text,bool active,bool enabled,const AutoPalette& p){
 const COLORREF bg=!enabled?p.disabled:active?p.active:p.face;
 fill(dc,r,p.edge);RECT in=r;InflateRect(&in,-1,-1);fill(dc,in,bg);
 centered(dc,r,text,!enabled?p.muted:active?contrastInk(bg):p.ink);
}
static void sectionHeader(HDC dc,RECT r,const char* text,const AutoPalette& p){fill(dc,r,p.header);centered(dc,r,text,p.ink);}
static bool controlEnabled(int i);
static bool controlOn(int i);
// Shared desktop/MFD Operations menu. Unsupported actions remain disabled.
static void operationsMenu(HWND owner){
  HMENU menu=CreatePopupMenu();if(!menu)return;
  for(int i=0;i<opCount;++i){
    if(i==6||i==8||i==11)AppendMenuA(menu,MF_SEPARATOR,0,nullptr);
    AppendMenuA(menu,MF_STRING|(opAvailable(i)?0:MF_GRAYED),i+1,actions[opBase+i].label);
  }
  POINT pt{};GetCursorPos(&pt);int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,owner,nullptr);DestroyMenu(menu);
  if(choice>0&&choice<=opCount)executeOperation(choice-1);
}
static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l){
 switch(msg){
 case WM_ERASEBKGND:return 1;
 case WM_TIMER:{ensureNativeActions();static int last=-1;static ReaProject* project=nullptr;auto* now=apiWheelProject?apiWheelProject(-1,nullptr,0):nullptr;int change=apiProjectChangeCount?apiProjectChangeCount(now):-1;if(now!=project||change!=last){project=now;last=change;refreshVisibility();refreshPresets();}InvalidateRect(h,nullptr,FALSE);return 0;}
 case WM_CLOSE:close();return 0;
 case WM_DESTROY:KillTimer(h,1);return 0;
 case WM_GETMINMAXINFO:{auto* m=(MINMAXINFO*)l;m->ptMinTrackSize.x=820;m->ptMinTrackSize.y=380;return 0;}
 case WM_MOUSEWHEEL:{presetScroll=std::clamp(presetScroll-(GET_WHEEL_DELTA_WPARAM(w)>0?1:-1),0,std::max(0,(int)occupiedPresets.size()-8));InvalidateRect(h,nullptr,FALSE);return 0;}
 case WM_LBUTTONUP:{RECT r;GetClientRect(h,&r);POINT pt{(short)LOWORD(l),(short)HIWORD(l)};
 RECT operations=logicalRect(5,2,122,20,r.right);
  if(PtInRect(&operations,pt)){operationsMenu(h);InvalidateRect(h,nullptr,FALSE);return 0;}
  for(int i=1;i<opBase;++i){RECT b=buttonRect(i,r.right);if(PtInRect(&b,pt)){if(controlEnabled(i))execute(i);return 0;}}
 for(int j=0;j<8&&j+presetScroll<(int)occupiedPresets.size();++j){RECT b=logicalRect(304,91+j*23,192,21,r.right);if(PtInRect(&b,pt)){selectedPreset=occupiedPresets[j+presetScroll];InvalidateRect(h,nullptr,FALSE);return 0;}}
 RECT load=logicalRect(304,275,95,21,r.right),del=logicalRect(401,275,95,21,r.right);
 if(selectedPreset>=0&&apiJogCommand){
 if(PtInRect(&load,pt)&&presetLoad[selectedPreset]&&previewReady()&&!previewSuspended){apiJogCommand(presetLoad[selectedPreset],0);fillStatus="Native latch preset loaded";}
 if(PtInRect(&del,pt)&&presetClear[selectedPreset]){apiJogCommand(presetClear[selectedPreset],0);refreshPresets();}
 }
 InvalidateRect(h,nullptr,FALSE);return 0;}
 case WM_PAINT:{
 PAINTSTRUCT ps;HDC target=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);int width=r.right;
 if(width<=0||r.bottom<=0){EndPaint(h,&ps);return 0;}
 HDC dc=CreateCompatibleDC(target);HBITMAP bmp=CreateCompatibleBitmap(target,width,r.bottom);auto oldBmp=SelectObject(dc,bmp);
 const auto p=palette();
 fill(dc,r,p.bg);SetBkMode(dc,TRANSPARENT);
 HFONT font=CreateFontA(-13,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
 HFONT panelSmallFont=CreateFontA(-12,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
 auto oldFont=SelectObject(dc,panelSmallFont);
 sectionHeader(dc,logicalRect(0,0,934,22,width),"",p);
 flatButton(dc,logicalRect(5,2,122,20,width),"Operations v",true,true,p);
 centered(dc,logicalRect(132,2,64,20,width),"Passes",p.muted);
 centered(dc,logicalRect(199,2,80,20,width),"Settings",p.muted);
 fill(dc,logicalRect(16,64,902,1,width),p.edge);
 const int mode=currentMode();
 auto button=[&](int id,const char* title){flatButton(dc,buttonRect(id,width),title,controlOn(id),controlEnabled(id),p);};
 button(1,"R");button(2,"W");button(7,"A");button(6,"Bypass");button(3,"Touch");button(4,"Auto-Latch");
 flatButton(dc,logicalRect(373,31,46,24,width),"X-Over",false,false,p);
 button(42,"Off");button(43,"Trim Sel");button(44,"Trim All");
 flatButton(dc,logicalRect(730,31,92,24,width),"Write on Play",false,false,p);
 flatButton(dc,logicalRect(826,31,92,24,width),"Punch Out",false,false,p);
 const int x[]={16,160,304,500,644,788}, widths[]={140,140,192,130,130,130};
 const char* heads[]={"Fill","Preview","Punch Log","Suspend Read","Suspend Write","Show"};
 for(int j=0;j<6;++j)sectionHeader(dc,logicalRect(x[j],70,widths[j],18,width),heads[j],p);
 SelectObject(dc,font);
 for(int i=8;i<12;++i)button(i,actions[i].label);
 flatButton(dc,logicalRect(16,183,140,21,width),"Gaps",false,false,p);
 sectionHeader(dc,logicalRect(16,206,140,21,width),"Join",p);button(40,"Join Now");
 flatButton(dc,logicalRect(16,252,140,21,width),"Auto Join",false,false,p);
 button(5,"Preview");button(36,"Suspend");button(37,"Punch");button(38,"Punch on Play");
 flatButton(dc,logicalRect(160,183,140,21,width),"Auto Punch",false,false,p);
 button(41,"Touch Assist");button(39,"Clear Preview");
 fill(dc,logicalRect(304,91,192,182,width),p.well);
 for(int j=0;j<8&&j+presetScroll<(int)occupiedPresets.size();++j){
   int slot=occupiedPresets[j+presetScroll];char name[32];snprintf(name,sizeof(name),"Latch Preset %02d",slot+1);
   flatButton(dc,logicalRect(304,91+j*23,192,21,width),name,selectedPreset==slot,true,p);
 }
 if(!occupancyKnown)centered(dc,logicalRect(304,91,192,44,width),"Slots not exposed",p.muted);
 flatButton(dc,logicalRect(304,275,95,21,width),"Load",false,selectedPreset>=0&&mode==6&&!previewSuspended,p);
 flatButton(dc,logicalRect(401,275,95,21,width),"Delete",false,selectedPreset>=0,p);
 for(int i=12;i<36;++i){
   int g=(i-12)/8,k=(i-12)%8;
   button(i,k==4?"Dynamics":k==7?(g==2?"Show / Hide All":"Set All"):actions[i].label);
 }
 for(int j=0;j<2;++j)flatButton(dc,logicalRect(j?644:500,252,130,21,width),"Others",false,false,p);
 flatButton(dc,logicalRect(788,252,130,21,width),"Used Only",false,false,p);
 SelectObject(dc,panelSmallFont);SetTextColor(dc,p.ink);RECT status=logicalRect(16,298,902,20,width);
 DrawTextA(dc,fillStatus.c_str(),-1,&status,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
 BitBlt(target,0,0,width,r.bottom,dc,0,0,SRCCOPY);
 SelectObject(dc,oldFont);DeleteObject(font);DeleteObject(panelSmallFont);SelectObject(dc,oldBmp);DeleteObject(bmp);DeleteDC(dc);EndPaint(h,&ps);return 0;}
 }
 return DefWindowProcA(h,msg,w,l);
}
static void show(){if(window){close();return;}WNDCLASSA wc{};wc.lpfnWndProc=proc;wc.hInstance=g_dll;wc.lpszClassName="ReaNuageAutomationPanel";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);RegisterClassA(&wc);
 window=CreateWindowExA(WS_EX_TOOLWINDOW,wc.lpszClassName,"ReaNuage Automation Panel",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_THICKFRAME, CW_USEDEFAULT,CW_USEDEFAULT,950,380,g_host->hwnd_main,nullptr,g_dll,nullptr);
 if(window){ensureNativeActions();refreshVisibility();refreshPresets();if(dockAdd&&dockRemove){dockAdd(window,"Automation Panel",-1,true);docked=true;}ShowWindow(window,SW_SHOW);SetTimer(window,1,150,nullptr);}
}
static bool command(int cmd){for(int i=0;i<count;++i)if(actions[i].registered&&actions[i].cmd==cmd){if(i==0)show();else execute(i);return true;}return false;}
static int state(int cmd){for(int i=0;i<count;++i)if(actions[i].registered&&actions[i].cmd==cmd)return i==0?(window!=nullptr):i>=43?-1:i==42?(getMode&&getMode()==0):i==41?touchAssistState():i>=36?(i==36?(int)previewSuspended:i==38?(int)punchOnPlay:-1):i>=12?(int)hidden[(i-12)/8][(i-12)%8]:i>=8?-1:(currentMode()==actions[i].mode);return -1;}
static void init(){touchAssistLookup=(decltype(touchAssistLookup))g_host->GetFunc("NamedCommandLookup");getMode=(decltype(getMode))g_host->GetFunc("GetGlobalAutomationOverride");setMode=(decltype(setMode))g_host->GetFunc("SetGlobalAutomationOverride");dockAdd=(decltype(dockAdd))g_host->GetFunc("DockWindowAdd");dockRemove=(decltype(dockRemove))g_host->GetFunc("DockWindowRemove");if(!getMode||!setMode)return;
 joinPointCount=(decltype(joinPointCount))g_host->GetFunc("CountEnvelopePoints");joinPoint=(decltype(joinPoint))g_host->GetFunc("GetEnvelopePoint");timeRange=(decltype(timeRange))g_host->GetFunc("GetSet_LoopTimeRange2");envUIState=(decltype(envUIState))g_host->GetFunc("GetEnvelopeUIState");envCount=(decltype(envCount))g_host->GetFunc("CountTrackEnvelopes");envAt=(decltype(envAt))g_host->GetFunc("GetTrackEnvelope");fxEnv=(decltype(fxEnv))g_host->GetFunc("GetFXEnvelope");builtinEnv=(decltype(builtinEnv))g_host->GetFunc("GetTrackEnvelopeByChunkName");envInfo=(decltype(envInfo))g_host->GetFunc("GetEnvelopeInfo_Value");envString=(decltype(envString))g_host->GetFunc("GetSetEnvelopeInfo_String");adjustWindows=(decltype(adjustWindows))g_host->GetFunc("TrackList_AdjustWindows");resolveFill();
 opCountAI=(decltype(opCountAI))g_host->GetFunc("CountAutomationItems");opDeleteRange=(decltype(opDeleteRange))g_host->GetFunc("DeleteEnvelopePointRange");opSort=(decltype(opSort))g_host->GetFunc("Envelope_SortPoints");opGetState=(decltype(opGetState))g_host->GetFunc("GetProjExtState");opSetState=(decltype(opSetState))g_host->GetFunc("SetProjExtState");
 for(int i=0;i<count;++i){auto& a=actions[i];names[i]=std::string("ReaNuage: ")+(i>=36?"":i>=28?"Show/Hide ":i>=20?"Suspend Read ":i>=12?"Suspend Write ":i>=8?"Fill ":"")+a.label;a.cmd=g_host->Register("command_id",(void*)a.id);if(a.cmd){a.accel.accel.cmd=(WORD)a.cmd;a.accel.desc=names[i].c_str();a.registered=g_host->Register("gaccel",&a.accel)!=0;}}
}
static void refreshShared(){
 static ReaProject* lastProject=nullptr;static int lastChange=-1;static ULONGLONG lastTick=0;
 const auto now=GetTickCount64();auto* project=currentFillProject();
 if(project==lastProject&&now-lastTick<150)return;
 lastTick=now;int change=apiProjectChangeCount?apiProjectChangeCount(project):-1;
 if(project!=lastProject||change!=lastChange||change<0){lastProject=project;lastChange=change;refreshVisibility();}
 ensureNativeActions();
}
static bool controlEnabled(int i){
 if(i>=opBase)return opAvailable(i-opBase);
 const int mode=currentMode();
 if(i==5)return globalPreviewCmd&&apiJogCommand;
 if(i>=1&&i<=7)return setMode!=nullptr;
 if(i>=8&&i<12)return fillCmd[i-8]!=0;
 if(i>=12&&i<36)return available[(i-12)/8][(i-12)%8];
 switch(i){
 case 36:return (mode==6||(previewSuspended&&mode==1))&&presetSave[63]&&presetLoad[63]&&clearLatchCmd;
 case 37:case 38:return mode==6&&!previewSuspended;
 case 39:return mode==6&&clearLatchCmd&&!previewSuspended;
 case 40:return joinReady&&joinProject==currentFillProject()&&presetLoad[62];
 case 41:return touchAssistCommand()>0;
 case 42:return setMode!=nullptr;
 case 43:return trimEnabled(false);
 case 44:return trimEnabled(true);
 default:return false;
 }
}
static bool controlOn(int i){
 if(i>=opBase)return false;
 const int mode=currentMode();
 if(i==5)return mode==6||previewSuspended;
 if(i>=1&&i<=7)return mode==actions[i].mode;
 if(i>=12&&i<36){int g=(i-12)/8,k=(i-12)%8;return available[g][k]&&(g==2?!hidden[g][k]:hidden[g][k]);}
 if(i==36)return previewSuspended;
 if(i==38)return punchOnPlay;
 if(i==41)return touchAssistState()==1;
 if(i==42)return mode==0;
 return false;
}
static void shutdown(){close();for(auto& a:actions)if(a.registered){g_host->Register("-gaccel",&a.accel);a.registered=false;} }
}
// Registered CVC actions share the surface's native mixer operations.
struct ChannelViewAction {const char* id;const char* name;int op;int cmd=0;gaccel_register_t accel{};bool registered=false;int lastState=-2;};
namespace CRPanel {static void show();static void close();static bool open();}
static ChannelViewAction g_channelViewActions[]={
  {"REANUAGE_CR_PANEL","ReaNuage: Toggle Control Room / Main Meter",251},
  {"REANUAGE_CR_VALIDATE","ReaNuage: Control Room - Validate native tracks",250},
  {"REANUAGE_CVC_PREVIOUS_BANK","ReaNuage: Channel View Control - Previous Bank / Channel",80},
  {"REANUAGE_CVC_BANK_MODE","ReaNuage: Channel View Control - Toggle Bank / Channel Mode",81},
  {"REANUAGE_CVC_NEXT_BANK","ReaNuage: Channel View Control - Next Bank / Channel",82}
};
static bool g_channelViewActionTimer=false;
static void invokeChannelViewAction(int op);
static void channelViewActionTimer();
static int channelViewActionState(int op){
  if(op==251)return CRPanel::open()?1:0;
  if(op==252)return 0;
  if(op>=160&&op<166)return (g_channelTypes&(1u<<(op-160)))!=0;
  if(op>=76&&op<=78)return g_channelAgent==op-75;
  if(op==45)return g_channelAgent==4;
  if(op==ExpandOp)return g_channelAgent==ExpandAgent;
  if(op==46)return g_channelAllVisible?1:0;
  if(op==81)return g_channelBankMode?1:0;
  return -1;
}
static void refreshChannelViewActionFeedback(){
  if(!apiJogRefreshToolbar)return;
  for(auto& a:g_channelViewActions)if(a.registered){
    const int state=channelViewActionState(a.op);
    if(state<0||state==a.lastState)continue;
    a.lastState=state;apiJogRefreshToolbar(a.cmd);
  }
}
static bool stationaryCommandHook(int command,int){
  // Native keyboard/toolbar transport commands also cancel the latch.
  if(g_seekDirection&&!g_seekInStep&&
     (command==1007||command==1008||command==1013||command==1016||
      command==40042||command==40043||command==40044||command==40073||
      (AutomationPanel::stopCmd&&command==AutomationPanel::stopCmd)||
      (AutomationPanel::playStopCmd&&command==AutomationPanel::playStopCmd)||
      (AutomationPanel::pauseCmd&&command==AutomationPanel::pauseCmd)))cancelTransportSeek();
  AutomationPanel::observeStopCommand(command);
  if(g_stripReloadCommand&&command==g_stripReloadCommand){reloadStripMaps(true);clearGRCache();return true;}
  if(g_eqInstallRegistered&&command==g_eqInstallCommand){installChannelEQSelected();return true;}
  if(AutomationPanel::command(command))return true;
  for(auto& a:g_channelViewActions)if(a.registered&&a.cmd==command){invokeChannelViewAction(a.op);return true;}
  for(int i=0;i<5;++i)if(g_qActions[i].registered&&g_qActions[i].cmd==command){qLinkAction(i);return true;}
  if(!g_wheelInternal)finishWheelUndo();
  for(const auto& a:g_wheelActions)if(a.registered&&a.command==command){
    if(a.quick)toggleQuickZoom();
    else switch(a.mode){
      case WheelMode::ObjectSelect:setWheelSelectionTool(false);break;
      case WheelMode::RangeSelect:setWheelSelectionTool(true);break;
      case WheelMode::AutoSelect:toggleWheelAutoSelect();break;
      case WheelMode::Split:splitWheelObjects();break;
      case WheelMode::Select:activateWheelSelect();break;
      default:setWheelMode(a.mode);break;
    }
    return true;
  }
  if(!g_stationaryAction||command!=g_stationaryAction)return false;
  g_stationaryCursor=!g_stationaryCursor;
  const auto path=midiSettingsPath();
  WritePrivateProfileStringA("Navigation","StationaryCursor",g_stationaryCursor?"1":"0",path.c_str());
  if(apiJogRefreshToolbar)apiJogRefreshToolbar(g_stationaryAction);
  return true;
}
static int stationaryToggleHook(int command){
  int autoState=AutomationPanel::state(command);if(autoState>=0)return autoState;
  for(const auto& a:g_channelViewActions)if(a.registered&&a.cmd==command)return channelViewActionState(a.op);
  for(int i=0;i<5;++i)if(g_qActions[i].registered&&g_qActions[i].cmd==command)return i==0?(int)g_qLink:i==3?(int)g_qAbs:i==4?(int)g_qSus:-1;
  for(const auto& a:g_wheelActions)if(a.registered&&a.command==command)
    return a.quick?(quickZoomActive()?1:0):
      a.mode==WheelMode::ObjectSelect?(!g_wheelRangeTool?1:0):
      a.mode==WheelMode::RangeSelect?(g_wheelRangeTool?1:0):
      a.mode==WheelMode::AutoSelect?(g_wheelAutoSelect?1:0):
      a.mode==WheelMode::Split?-1:(g_wheelMode==a.mode?1:0);
  return g_stationaryAction&&command==g_stationaryAction?(g_stationaryCursor?1:0):-1;
}
static void unregisterStationaryAction(){
  if(!g_host)return;
  for(auto& a:g_qActions){if(a.registered)g_host->Register("-gaccel",&a.accel);a.registered=false;}
  if(g_channelViewActionTimer){g_host->Register("-timer",(void*)channelViewActionTimer);g_channelViewActionTimer=false;}
  for(auto& a:g_channelViewActions){if(a.registered)g_host->Register("-gaccel",&a.accel);a.registered=false;a.cmd=0;a.lastState=-2;}
  finishWheelUndo();finishWheelRange();
  if(g_stationaryToggleHook)g_host->Register("-toggleaction",(void*)stationaryToggleHook);
  if(g_stripReloadRegistered)g_host->Register("-gaccel",&g_stripReloadAccel);
  g_stripReloadRegistered=false;g_stripReloadCommand=0;
  if(g_eqInstallRegistered)g_host->Register("-gaccel",&g_eqInstallAccel);
  g_eqInstallRegistered=false;g_eqInstallCommand=0;
  if(g_stationaryHook)g_host->Register("-hookcommand",(void*)stationaryCommandHook);
  if(g_stationaryAccel)g_host->Register("-gaccel",&g_stationaryRegistration);
  for(auto& a:g_wheelActions){
    if(a.registered)g_host->Register("-gaccel",&a.accel);
    a.registered=false;a.command=0;
  }
  g_stationaryHook=g_stationaryToggleHook=g_stationaryAccel=false;g_stationaryAction=0;
}
static void registerStationaryAction(){
  const auto path=midiSettingsPath();
  g_stationaryCursor=GetPrivateProfileIntA("Navigation","StationaryCursor",1,path.c_str())!=0;
  g_stationaryAction=g_host->Register("command_id",(void*)"REANUAGE_STATIONARY_CURSOR");
  if(!g_stationaryAction)return;
  g_stationaryRegistration.accel.cmd=(WORD)g_stationaryAction;
  g_stationaryRegistration.desc="ReaNuage: Toggle stationary edit cursor";
  g_stationaryAccel=g_host->Register("gaccel",&g_stationaryRegistration)!=0;
  g_stationaryHook=g_host->Register("hookcommand",(void*)stationaryCommandHook)!=0;
  g_stationaryToggleHook=g_host->Register("toggleaction",(void*)stationaryToggleHook)!=0;
  if(!g_stationaryAccel||!g_stationaryHook||!g_stationaryToggleHook){unregisterStationaryAction();return;}
  g_stripReloadCommand=g_host->Register("command_id",(void*)"REANUAGE_RELOAD_MODULE_MAPS");
  if(g_stripReloadCommand){g_stripReloadAccel.accel.cmd=(WORD)g_stripReloadCommand;g_stripReloadAccel.desc="ReaNuage: Reload Module Maps";g_stripReloadRegistered=g_host->Register("gaccel",&g_stripReloadAccel)!=0;}
  g_eqInstallCommand=g_host->Register("command_id",(void*)"REANUAGE_INSTALL_CHANNEL_EQ_SELECTED");
  if(g_eqInstallCommand){g_eqInstallAccel.accel.cmd=(WORD)g_eqInstallCommand;g_eqInstallAccel.desc="ReaNuage: Install Channel Pre and Channel EQ on selected tracks";g_eqInstallRegistered=g_host->Register("gaccel",&g_eqInstallAccel)!=0;}
  for(auto& a:g_qActions){a.cmd=g_host->Register("command_id",(void*)a.id);if(a.cmd){a.accel.accel.cmd=(WORD)a.cmd;a.accel.desc=a.name;a.registered=g_host->Register("gaccel",&a.accel)!=0;}}
  for(auto& a:g_channelViewActions){a.cmd=g_host->Register("command_id",(void*)a.id);if(a.cmd){a.accel.accel.cmd=(WORD)a.cmd;a.accel.desc=a.name;a.registered=g_host->Register("gaccel",&a.accel)!=0;}}
  g_channelViewActionTimer=g_host->Register("timer",(void*)channelViewActionTimer)!=0;
  for(auto& a:g_wheelActions){
    a.command=g_host->Register("command_id",(void*)a.id);
    if(!a.command)continue;
    a.accel.accel.cmd=(WORD)a.command;a.accel.desc=a.name;
    a.registered=g_host->Register("gaccel",&a.accel)!=0;
  }
}
static void writeMidiPort(int which,int value){
  g_midiPorts[which]=value;
  const std::string key="Port"+std::to_string(which);
  const std::string val=std::to_string(value);
  const std::string path=midiSettingsPath();
  WritePrivateProfileStringA("MIDI",key.c_str(),val.c_str(),path.c_str());
}
static COLORREF rgb(int r,int g,int b) {return RGB(r,g,b);}
static COLORREF channelTextColor(MediaTrack* track){
  // REAPER custom-colour flag is bit 24; Windows uses native COLORREF values.
  const int native=track&&apiGetTrackColor?apiGetTrackColor(track):0;
  if((native&0x1000000)==0)return rgb(158,222,245);
  return static_cast<COLORREF>(native&0xFFFFFF);
}
// Reuse GDI resources rather than creating thousands of objects per repaint.
static std::map<COLORREF,HBRUSH> g_brushes;
static std::map<unsigned long long,HPEN> g_pens;
static std::map<int,HFONT> g_fonts;
static HBRUSH cachedBrush(COLORREF color){
  auto it=g_brushes.find(color);
  if(it!=g_brushes.end())return it->second;
  HBRUSH brush=CreateSolidBrush(color);
  g_brushes.emplace(color,brush);
  return brush;
}
static HPEN cachedPen(COLORREF color,int width){
  const auto key=((unsigned long long)(unsigned int)width<<32)|(unsigned int)color;
  auto it=g_pens.find(key);
  if(it!=g_pens.end())return it->second;
  HPEN pen=CreatePen(PS_SOLID,width,color);
  g_pens.emplace(key,pen);
  return pen;
}
static HFONT cachedFont(int px,bool bold){
  const int key=px*2+(bold?1:0);
  auto it=g_fonts.find(key);
  if(it!=g_fonts.end())return it->second;
  HFONT font=CreateFontA(-px,0,0,0,bold?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,
    DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_SWISS,"Segoe UI");
  g_fonts.emplace(key,font);
  return font;
}
static void releaseDrawObjects(){
  for(auto &e:g_brushes)DeleteObject(e.second);
  for(auto &e:g_pens)DeleteObject(e.second);
  for(auto &e:g_fonts)DeleteObject(e.second);
  g_brushes.clear();g_pens.clear();g_fonts.clear();
}
static void rect(HDC dc,int x,int y,int w,int h,COLORREF c){
  if(w<=0||h<=0)return;
  if(g_gpuPaintPanel>=0){if(g_gpuRecording)g_gpu[g_gpuPaintPanel].addFill(x,y,w,h,c);return;}
  RECT r{x,y,x+w,y+h};
  FillRect(dc,&r,cachedBrush(c));
}
static void line(HDC dc,int x1,int y1,int x2,int y2,COLORREF c,int width=1){
  if(g_gpuPaintPanel>=0){if(g_gpuRecording)g_gpu[g_gpuPaintPanel].addLine(x1+.5f,y1+.5f,x2+.5f,y2+.5f,c,float(width));return;}
  auto old=SelectObject(dc,cachedPen(c,width));
  MoveToEx(dc,x1,y1,nullptr);LineTo(dc,x2,y2);
  SelectObject(dc,old);
}
static void label(HDC dc,const std::string &s,int x,int y,int w,int h,int px,COLORREF color,bool center=false,bool bold=false){
  if(g_gpuPaintPanel>=0){if(g_gpuRecording)g_gpu[g_gpuPaintPanel].addText(s,x,y,w,h,px,color,center?0:1,bold);return;}
  auto of=SelectObject(dc,cachedFont(px,bold));
  SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);
  RECT r{x,y,x+w,y+h};
  DrawTextA(dc,s.c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|(center?DT_CENTER:DT_LEFT));
  SelectObject(dc,of);
}
static double clamp01(double v){return std::isfinite(v)?std::clamp(v,0.0,1.0):0.0;}
static double ampDB(double a){return a>1e-9 ? 20.0*std::log10(a) : -90.0;}
// The REAPER meter reference has equally spaced 6 dB graduations.
// Convert *amplitude* to decibels first (ampDB), then map the resulting
// dB value linearly from 0 dB at the top to -60 dB at the bottom.
static double meterDepth(double db){
  return 1.0-clamp01((db+60.0)/60.0);
}
// Rebuild the controller's visible-strip list from REAPER's MCP options.
// This includes regular-track mixer visibility and folder/receive grouping.
// The REAPER master follows native MCP visibility and left/right placement.
static std::vector<MediaTrack*> g_mixerTracks;
static int readMixerInt(const char* key,int fallback=0){
  int size=0;
  if(apiGetConfigVar){
    if(const void* ptr=apiGetConfigVar(key,&size)){
      if(size==(int)sizeof(int)){int value=0;std::memcpy(&value,ptr,4);return value;}
    }
  }
  return fallback;
}
// mixrowflags is project-local, unlike mixeruiflag. Read the active project
// rather than the user's saved defaults whenever REAPER exposes it.
static int readMixerProjectInt(const char* key,int fallback=0){
  if(apiProjectConfigOffset&&apiProjectConfigAddress){
    int size=0;const int offset=apiProjectConfigOffset(key,&size);
    if(offset>0&&size==sizeof(int)){
      if(const void* ptr=apiProjectConfigAddress(nullptr,offset)){
        int value=0;std::memcpy(&value,ptr,sizeof(value));return value;
      }
    }
  }
  return readMixerInt(key,fallback);
}
struct FolderCollapseCache {DWORD checked=0;bool collapsed=false;std::string guid;};
static std::map<MediaTrack*,FolderCollapseCache> g_folderCollapse;
static bool mixerFolderCollapsed(MediaTrack* tr){
  if(!tr||!apiGetTrackStateChunk)return false;
  auto& cached=g_folderCollapse[tr];
  const DWORD now=GetTickCount();
  char guid[128]{};if(apiTrackString)apiTrackString(tr,"GUID",guid,false);
  if(cached.checked&&cached.guid==guid&&now-cached.checked<2000)return cached.collapsed;
  PerfScope perf(PerfChunk);cached.checked=now;cached.guid=guid;
  cached.collapsed=false;
  // BUSCOMP's second field is the MCP folder's own collapsed state.
  // Query only folder parents; the field is usually near the start of
  // the chunk. If the chunk is unavailable, do not invent a state.
  std::vector<char> text(131072,0);
  if(!apiGetTrackStateChunk(tr,text.data(),(int)text.size(),false))return false;
  const char* p=std::strstr(text.data(),"BUSCOMP ");
  if(!p)return false;
  int tcp=0,mcp=0;
  cached.collapsed=std::sscanf(p,"BUSCOMP %d %d",&tcp,&mcp)==2&&mcp!=0;
  return cached.collapsed;
}
static DWORD g_lastMixerMapScan=0;
// Native MCP visibility commands. The surface map never applies private filters.
static std::string channelViewGUID(MediaTrack* t){char buf[128]{};return t&&apiTrackString&&apiTrackString(t,"GUID",buf,false)?buf:"";}
static unsigned channelType(MediaTrack* t){
 if(!t)return 0;
 unsigned types=0;
 // Output, FX, Group and VCA roles come from named ancestor folders.
 if(apiGetParentTrack&&apiGetTrackName)for(auto* p=apiGetParentTrack(t);p;p=apiGetParentTrack(p)){
  char name[512]{};if(!apiGetTrackName(p,name,sizeof(name)))continue;
  std::string n=name;auto first=n.find_first_not_of(" \t");if(first==std::string::npos)continue;
  n=n.substr(first,n.find_last_not_of(" \t")-first+1);
  auto eq=[&](const char* value){return _stricmp(n.c_str(),value)==0;};
  if(eq("Output Channel")||eq("Output Channels"))types|=4;
  else if(eq("FX Channel")||eq("FX Channels"))types|=8;
  else if(eq("Group Channel")||eq("Group Channels"))types|=16;
  else if(eq("VCA")||eq("VCAs")||eq("VCA Channel")||eq("VCA Channels"))types|=32;
 }
 // Also classify receive destinations as Group channels outside dedicated
 // Output/FX folders. Explicit Group folder membership still qualifies.
 if(!(types&(4u|8u))&&apiSendCount&&apiSendCount(t,-1)>0)types|=16;
 if(channelViewInstrument&&channelViewInstrument(t)>=0)types|=1;
 // Only actual audio sources on active takes qualify; MIDI and empty items do not.
 if(wheelTrackItemCount&&wheelTrackItem&&channelViewActiveTake&&channelViewTakeIsMIDI&&channelViewTakeSource&&channelViewSourceChannels){
  for(int i=0,n=wheelTrackItemCount(t);i<n;++i){
   auto* item=wheelTrackItem(t,i);if(!item)continue;
   auto* take=channelViewActiveTake(item);if(!take||channelViewTakeIsMIDI(take))continue;
   auto* source=channelViewTakeSource(take);if(source&&channelViewSourceChannels(source)>0){types|=2;break;}
  }
 }
 return types;
}
static bool channelEvent(MediaTrack* t,int mode,double l,double r){
 if(!wheelTrackItemCount)return false;
 int n=wheelTrackItemCount(t);if(mode==1)return n>0;
 if(!wheelTrackItem||!wheelItemValue)return false;
 for(int i=0;i<n;++i){auto* item=wheelTrackItem(t,i);if(!item)continue;
  double p=wheelItemValue(item,"D_POSITION"),e=p+wheelItemValue(item,"D_LENGTH");
  if(mode==2&&r>l&&p<r&&e>l)return true;
  if(mode==3&&p<=l&&e>l&&wheelItemValue(item,"B_MUTE")<.5)return true;
 }return false;
}
static bool channelNativeVisible(MediaTrack* tr){
 return tr&&apiGetVal&&apiGetVal(tr,"B_SHOWINMIXER")>.5;
}
static std::vector<std::pair<std::string,bool>> channelVisibilitySnapshot(){
 std::vector<std::pair<std::string,bool>> out;
 for(auto* t:CRNative::mixTracks())out.emplace_back(channelViewGUID(t),channelNativeVisible(t));
 return out;
}
static void channelViewFeedback(){
 auto* project=wheelProject();
 if(project!=g_channelViewProject){g_channelViewProject=project;forgetChannelAgents();}
 if(g_channelAgent&&channelVisibilitySnapshot()!=g_agentVisibility){forgetChannelAgents();}
 unsigned any=0;bool all=true;
 for(auto* t:CRNative::mixTracks()){
  if(channelNativeVisible(t))any|=channelType(t);else all=false;
 }
 g_channelTypes=any;g_channelAllVisible=all;
 refreshChannelViewActionFeedback();
}
// Apply a visibility agent once, as a normal native mixer visibility edit.
// No deferred filter will overwrite manual visibility changes or screensets.
static int channelLinkCommand(){
 if(!apiTransportSection||!apiTransportEnumAction)return 0;
 auto* sec=apiTransportSection(0);if(!sec)return 0;
 for(int i=0;i<100000;++i){const char* name=nullptr;int id=apiTransportEnumAction(sec,i,&name);if(id<=0)break;
  if(name&&!std::strcmp(name,"SWS/S&M: Set selected tracks to first unused group (default flags)"))return id;
 }
 return 0;
}
static void channelLinkSelected(){
 if(!apiJogCommand||!apiCountTracks||!apiGetTrack||!apiGetVal||!apiSetTrackSelected)return;
 int selected=0;for(auto* t:CRNative::mixTracks())if(apiGetVal(t,"I_SELECTED")>.5)++selected;
 if(selected<1)return;
 int cmd=channelLinkCommand();
 if(cmd){
   std::vector<MediaTrack*> excluded;
   for(int i=0,n=apiCountTracks(nullptr);i<n;++i){auto* t=apiGetTrack(nullptr,i);if(t&&isControlRoomTrack(t)&&apiGetVal(t,"I_SELECTED")>.5)excluded.push_back(t);}
   const bool busy=g_surfaceSelectionBusy;g_surfaceSelectionBusy=true;
   {JogRefreshScope guard;for(auto* t:excluded)apiSetTrackSelected(t,false);apiJogCommand(cmd,0);for(auto* t:excluded)apiSetTrackSelected(t,true);}
   g_surfaceSelectionBusy=busy;
 }
 else MessageBoxA(nullptr,"LINK requires the SWS/S&M action: Set selected tracks to first unused group (default flags).","ReaNuage",MB_OK|MB_ICONINFORMATION);
}
// EXPAND is a one-shot native mixer visibility edit. Evaluate group and
// routing membership only on entry, never during surface feedback or metering.
static bool expandedChannels(const std::vector<MediaTrack*>& tracks,std::vector<bool>& show){
 unsigned int leads[2]{};
 std::vector<MediaTrack*> buses;
 for(size_t i=0;i<tracks.size();++i){
  auto* t=tracks[i];
  if(apiGetVal(t,"I_SELECTED")<=.5)continue;
  show[i]=true;
  const unsigned lo=apiGroupLow?apiGroupLow(t,"VOLUME_VCA_LEAD",0,0):0;
  const unsigned hi=apiGroupHigh?apiGroupHigh(t,"VOLUME_VCA_LEAD",0,0):0;
  leads[0]|=lo;leads[1]|=hi;
  // A VCA may also receive audio. Do not mix unrelated returns into its spill.
  if(!lo&&!hi)buses.push_back(t);
 }
 const auto isBus=[&](MediaTrack* t){return t&&std::find(buses.begin(),buses.end(),t)!=buses.end();};
 bool found=false;
 for(size_t i=0;i<tracks.size();++i){
  auto* t=tracks[i];
  bool match=(leads[0]&&apiGroupLow&&(apiGroupLow(t,"VOLUME_VCA_FOLLOW",0,0)&leads[0]))||
             (leads[1]&&apiGroupHigh&&(apiGroupHigh(t,"VOLUME_VCA_FOLLOW",0,0)&leads[1]));
  if(!match&&!buses.empty()){
   // Only direct feeds. Include muted sends so they can be adjusted.
   match=apiGetParentTrack&&apiGetVal(t,"B_MAINSEND")>.5&&isBus(apiGetParentTrack(t));
   if(!match&&apiSendCount&&apiGetSetSendInfo){
    const int n=apiSendCount(t,0);
    for(int j=0;j<n&&!match;++j)
     match=isBus(static_cast<MediaTrack*>(apiGetSetSendInfo(t,0,j,"P_DESTTRACK",nullptr)));
   }
  }
  if(match){show[i]=true;found=true;}
 }
 return found;
}
// Return a bank target, or -1 when no change is possible. The prior view
// survives channel selection and rides. Explicit visibility edits supersede it.
static int channelViewApply(int op){
 return -1; // ReaVo follows native MCP visibility only.

 if(!apiGetVal||!apiSetVal||!apiGetTrack||!apiCountTracks)return -1;
 channelViewFeedback();
 const bool explicitToggle=op>=160&&op<166,explicitIsolate=op>=170&&op<176;
 if(explicitToggle)op=70+op-160;
 if(explicitIsolate)op=70+op-170;
 const bool category=op>=70&&op<=75;
 const unsigned bit=category?1u<<(op-70):0;
 const bool isolate=category&&(explicitIsolate||(!explicitToggle&&selectionCtrl())),showCategory=category&&!(g_channelTypes&bit);
 const int agent=op>=76&&op<=78?op-75:op==45?4:op==ExpandOp?ExpandAgent:0;
 const bool moving=(agent==2||agent==3)&&apiPlayState&&(apiPlayState()&1);
 const bool same=agent&&g_channelAgent==agent;
 const bool restore=same&&!moving;
 double l=0,r=0;
 if(!restore&&agent==2){
  if(!channelViewLoop)return -1;
  channelViewLoop(nullptr,false,true,&l,&r,false);if(r<=l)return -1;
 }
 if(!restore&&agent==3){
  if(!moving||!channelViewPlayPos)return -1;
  l=channelViewPlayPos(nullptr);
 }
 auto tracks=CRNative::mixTracks();if(tracks.empty())return -1;
 auto before=channelVisibilitySnapshot();
 if(before.size()!=tracks.size())return -1;
 if(agent)for(const auto& entry:before)if(entry.first.empty())return -1;
 int target=0;
 std::vector<bool> show(tracks.size(),false);
 if(restore){
  if(g_channelHistory.empty()||before!=g_agentVisibility)return -1;
  const auto& previous=g_channelHistory.back();
  if(previous.visibility.size()!=before.size())return -1;
  for(size_t i=0;i<tracks.size();++i){
   if(previous.visibility[i].first!=before[i].first)return -1;
   show[i]=previous.visibility[i].second;
  }
  target=previous.bank;
 }else if(agent==ExpandAgent){
  if(!expandedChannels(tracks,show))return -1;
 }else{
  for(size_t i=0;i<tracks.size();++i){
   auto* t=tracks[i];bool visible=before[i].second;
   if(category){
    const unsigned type=channelType(t);
    if(isolate)visible=(type&bit)!=0;else if(type&bit)visible=showCategory;
   }else if(op==46)visible=true;
   else if(op==79){if(apiGetVal(t,"I_SELECTED")>.5)visible=false;}
   else if(agent==4)visible=apiGetVal(t,"I_SELECTED")>.5;
   else if(agent>=1&&agent<=3)visible=channelEvent(t,agent,l,r);
   show[i]=visible;
  }
 }
 const bool undo=apiUndoBegin&&apiUndoEnd;
 if(undo)apiUndoBegin(nullptr);
 {
  JogRefreshScope guard;
  for(size_t i=0;i<tracks.size();++i)
   if(before[i].second!=show[i])apiSetVal(tracks[i],"B_SHOWINMIXER",show[i]?1.:0.);
 }
 if(channelViewAdjustWindows)channelViewAdjustWindows(false);
 if(apiJogUpdateArrange)apiJogUpdateArrange();
 if(undo)apiUndoEnd(nullptr,restore?"ReaNuage: Restore mixer view":agent==ExpandAgent?
    "ReaNuage: Expand VCA followers or bus sources":"ReaNuage: Change mixer channel visibility",-1);
 if(!agent)forgetChannelAgents();
 else{
  if(restore){
   g_channelAgent=g_channelHistory.back().agent;g_channelHistory.pop_back();
  }else if(!same){
   // Keep nested views (e.g. SEL CH -> EXPAND) reversible. Never stack
   // playback refreshes or grow without bound on alternating agents.
   if(g_channelHistory.size()>=8)g_channelHistory.erase(g_channelHistory.begin()+1);
   g_channelHistory.push_back({g_channelAgent,g_bank,std::move(before)});
   g_channelAgent=agent;
  }
  if(g_channelAgent)g_agentVisibility=channelVisibilitySnapshot();
  else g_agentVisibility.clear();
 }
 return target;
}
static bool refreshMixerTracks(bool force=false){
  const DWORD now=GetTickCount();
  if(!force&&(!g_perfMap||now-g_lastMixerMapScan<500))return false;
  PerfScope perf(PerfMixer);g_lastMixerMapScan=now;
  channelViewFeedback();
  if(g_folderCollapse.size()>2048)g_folderCollapse.clear();
  const int flags=readMixerInt("mixeruiflag",1|2|8);
  const bool showTop=(flags&1)!=0,showFolders=(flags&2)!=0;
  const bool showReceives=(flags&8)!=0,showInside=(flags&32)==0;
  struct Candidate {MediaTrack* track;int category;};
  std::vector<Candidate> candidates;
  const int count=apiCountTracks?apiCountTracks(nullptr):0;
  candidates.reserve((size_t)std::max(0,count));
  std::vector<MediaTrack*> collapsedFolders;
  for(int i=0;i<count;++i){
    MediaTrack* tr=apiGetTrack?apiGetTrack(nullptr,i):nullptr;
    if(!tr||isControlRoomTrack(tr)||!apiGetVal||apiGetVal(tr,"B_SHOWINMIXER")<0.5)continue;
    const bool folder=apiGetVal(tr,"I_FOLDERDEPTH")>0.5;
    const bool inside=apiGetParentTrack&&apiGetParentTrack(tr)!=nullptr;
    bool foldedChild=false;
    if(inside&&apiGetParentTrack){
      for(MediaTrack* parent=apiGetParentTrack(tr);parent;
          parent=apiGetParentTrack(parent)){
        if(std::find(collapsedFolders.begin(),collapsedFolders.end(),parent)
            !=collapsedFolders.end()){foldedChild=true;break;}
      }
    }
    if(folder&&mixerFolderCollapsed(tr))collapsedFolders.push_back(tr);
    if(foldedChild)continue;
    const bool receives=apiSendCount&&apiSendCount(tr,-1)>0;
    if(!((folder&&showFolders)||
         (!folder&&!inside&&showTop)||
         (inside&&showInside)||
         (receives&&showReceives)))continue;
    int category=2;
    if(folder&&(flags&4))category=0;
    else if(receives&&(flags&16))category=1;
    candidates.push_back({tr,category});
  }
  // Preserve project order inside the user's selected mixer groups.
  std::stable_sort(candidates.begin(),candidates.end(),
    [](const Candidate& a,const Candidate& b){return a.category<b.category;});
  std::vector<MediaTrack*> ordered;
  ordered.reserve(candidates.size()+1);
  for(const auto& item:candidates)ordered.push_back(item.track);
  EvoMasterBank::insert(ordered,apiGetMasterTrack?apiGetMasterTrack(nullptr):nullptr,
    apiMasterVisibility?apiMasterVisibility():-1,readMixerProjectInt("mixrowflags"));
  const bool changed=g_mixerTracks!=ordered;
  g_mixerTracks.swap(ordered);
  return changed;
}
static int surfaceTrackCount(){return (int)g_mixerTracks.size();}
namespace MasterMFD {static int trackViewAction(int slot,bool save);}
static void channelViewActionTimer(){
  static DWORD last=0;const DWORD now=GetTickCount();
  if(now-last<500)return;last=now;
  CRNative::discover();
  // Surface map scanning already keeps native visibility feedback current.
  if(!g_surfaceControl||!g_perfMap||now-g_lastMixerMapScan>750)channelViewFeedback();
  else refreshChannelViewActionFeedback();
}
static void invokeChannelViewAction(int op){
  if(op==251){CRPanel::show();refreshChannelViewActionFeedback();return;}
  if(op==252)return;
  if(op==250){CRNative::showStatus();return;}
  finishWheelUndo();
  const bool recall=op>=200&&op<208,save=op>=210&&op<218;
  if(recall||save)return;
  if(recall||save){
    const int cmd=MasterMFD::trackViewAction(op-(save?210:200),save);
    if(!cmd||!apiJogCommand)return;
    std::vector<std::pair<MediaTrack*,double>> vis;
    auto* p=wheelProject();if(recall&&apiGetVal&&apiSetVal)for(int i=0,n=apiCountTracks(p);i<n;++i){auto* t=apiGetTrack(p,i);if(t&&isControlRoomTrack(t))vis.emplace_back(t,apiGetVal(t,"B_SHOWINMIXER"));}
    apiJogCommand(cmd,0);
    if(recall&&wheelProject()==p&&apiValidatePtr2)for(auto& x:vis)if(apiValidatePtr2(p,x.first,"MediaTrack*")&&apiGetVal(x.first,"B_SHOWINMIXER")!=x.second)apiSetVal(x.first,"B_SHOWINMIXER",x.second);
    if(recall){
      forgetChannelAgents();
      if(g_surfaceControl)g_surfaceControl(g_surfaceControlContext,10000);
      else{refreshMixerTracks(true);g_bank=0;redrawNuageRacks();}
    }
  }else if(g_surfaceControl){
    g_surfaceControl(g_surfaceControlContext,op);
  }else if(op==81){g_channelBankMode=!g_channelBankMode;}
  else if(op==80||op==82){
    refreshMixerTracks(true);
    g_bank=std::clamp(g_bank+(op==80?-1:1)*(g_channelBankMode?8:1),0,std::max(0,surfaceTrackCount()-1));
  }else{
    const int target=channelViewApply(op);
    if(target>=0){refreshMixerTracks(true);g_bank=std::clamp(target,0,std::max(0,surfaceTrackCount()-1));redrawNuageRacks();}
  }
  refreshChannelViewActionFeedback();
}
static MediaTrack* trackAt(int id){
  return id>=0&&id<(int)g_mixerTracks.size()?g_mixerTracks[(size_t)id]:nullptr;
}
static bool isSurfaceMaster(MediaTrack* track){
  return track&&apiGetMasterTrack&&track==apiGetMasterTrack(nullptr);
}
static int channelCount(MediaTrack* t){if(!t||!apiGetVal)return 2;
 return std::clamp((int)apiGetVal(t,"I_NCHAN"),1,16);}
static std::string trackName(MediaTrack* t,int id){char name[256]{};
 if(t&&apiGetTrackName&&apiGetTrackName(t,name,sizeof(name))&&name[0])return name;
 return t?(isSurfaceMaster(t)?"MASTER":"Track "+std::to_string(id+1)):"";}
static MediaTrack* focusedTrack(){
  if(apiGetSelectedTrack)for(int i=0;;++i){auto* t=apiGetSelectedTrack(nullptr,i);if(!t)break;if(!isControlRoomTrack(t))return t;}
  if(apiGetMasterTrack&&apiGetVal){
    auto* master=apiGetMasterTrack(nullptr);
    if(master&&apiGetVal(master,"I_SELECTED")>.5)return master;
  }
  return nullptr;
}
static std::string focusGuid(MediaTrack* tr){
  char b[128]{};return tr&&apiTrackString&&apiTrackString(tr,"GUID",b,false)?std::string(b):std::string{};
}
static bool routeValid(MediaTrack* tr);
// Keep the range anchor and the primary edit channel separate from bank
// indices: banking, visibility and reordering must not change their identity.
struct SelectionIdentity {
  MediaTrack* track=nullptr;std::string guid;
  void set(MediaTrack* t){track=routeValid(t)?t:nullptr;guid=track?focusGuid(track):std::string{};}
  MediaTrack* get()const{return routeValid(track)&&(guid.empty()||focusGuid(track)==guid)?track:nullptr;}
};
static SelectionIdentity g_selectionAnchor,g_primarySelection,g_pendingSelectionBank;
static void requestSelectionBank(MediaTrack* tr){if(g_bankFollowsSelection)g_pendingSelectionBank.set(tr);}
static bool trackIsSelected(MediaTrack* t){return routeValid(t)&&!isControlRoomTrack(t)&&apiGetVal&&apiGetVal(t,"I_SELECTED")>.5;}
static int mixerSelectionIndex(MediaTrack* t){
  if(!routeValid(t))return -1;
  const auto it=std::find(g_mixerTracks.begin(),g_mixerTracks.end(),t);
  return it==g_mixerTracks.end()?-1:(int)(it-g_mixerTracks.begin());
}
static MediaTrack* unitFocusTrack(int unit){
  if(!unitFocused(unit))return nullptr;
  auto& f=g_unitFocus[unit];
  if(!routeValid(f.track)||isControlRoomTrack(f.track)||(!f.guid.empty()&&focusGuid(f.track)!=f.guid))return nullptr;
  return f.track;
}
static void setUnitFocusTrack(int unit,MediaTrack* tr){
  if(unit<0||unit>1||!routeValid(tr)||isControlRoomTrack(tr))return;
  auto& f=g_unitFocus[unit];f.track=tr;f.guid=focusGuid(tr);
}
// One shared Channel Settings session follows the selected track's actual
// bank membership. The receiving MIDI port does not determine ownership.
static int focusOwnerFor(MediaTrack* tr){
  if(!routeValid(tr))return -1;
  for(int i=0;i<16;++i)if(trackAt(g_bank+i)==tr)return i/8;
  return -1;
}
static MediaTrack* channelSettingsSelection(){
  // Multi-selection does not force the editor onto the first project track.
  // Prefer the most recently explicitly selected channel, while selected.
  if(MediaTrack* primary=g_primarySelection.get())if(trackIsSelected(primary))return primary;
  MediaTrack* tr=focusedTrack();
  if(trackIsSelected(tr))return tr;
  // GetSelectedTrack omits the master; consider any selected banked track
  // only when the host did not supply a regular selected track.
  for(int i=0;i<16;++i){
    MediaTrack* t=trackAt(g_bank+i);
    if(trackIsSelected(t))return t;
  }
  return nullptr;
}
static void closeChannelSettings(){
  g_channelSettings=false;g_focusOwner=-1;
  for(auto& f:g_unitFocus)f=UnitFocus{};
  redrawNuageRacks();
}
static void reconcileChannelSettings(){
  if(!g_channelSettings)return;
  PerfScope perf(PerfSelection);
  MediaTrack* tr=channelSettingsSelection();
  const int owner=focusOwnerFor(tr);
  if(owner<0){
    // Do not close Channel Settings before a deferred selection bank has
    // had a chance to bring its new channel onto either unit.
    if(g_bankFollowsSelection&&tr&&g_pendingSelectionBank.get()==tr)return;
    closeChannelSettings();return;
  }
  if(owner==g_focusOwner&&unitFocusTrack(owner)==tr)return;
  const int rack=g_focusOwner>=0?g_unitFocus[g_focusOwner].rack:currentInlineRack();
  const int page=g_focusOwner>=0?g_unitFocus[g_focusOwner].page:0;
  for(auto& f:g_unitFocus)f=UnitFocus{};
  auto& f=g_unitFocus[owner];f.active=true;f.rack=rack;f.page=page;
  setUnitFocusTrack(owner,tr);g_focusOwner=owner;
  redrawNuageRacks();
}
static void toggleChannelFocus(){
  if(g_channelSettings){closeChannelSettings();return;}
  if(focusOwnerFor(channelSettingsSelection())<0)return;
  g_channelSettings=true;reconcileChannelSettings();
}
static void drawKnob(HDC dc,int cx,int cy,int radius,double pos,COLORREF accent){
  HBRUSH b=CreateSolidBrush(rgb(32,39,49)); HPEN pen=CreatePen(PS_SOLID,2,rgb(65,79,91));
  auto ob=SelectObject(dc,b);auto op=SelectObject(dc,pen);
  Ellipse(dc,cx-radius,cy-radius,cx+radius,cy+radius);
  SelectObject(dc,ob);SelectObject(dc,op);DeleteObject(b);DeleteObject(pen);
  double a=(-135.0+270.0*clamp01(pos))*3.141592653589793/180.0;
  int x=cx+(int)(std::sin(a)*(radius-4)),y=cy-(int)(std::cos(a)*(radius-4));
  line(dc,cx,cy,x,y,accent,3);
}
struct Param {std::string title;std::string value;double norm=0.5;};
static int surroundPanFX(MediaTrack* tr);
// ILP2 v0.3b design canvas: 1366x768 CLIENT pixels.
// Meter: 0..460, Graph: 460..600, ID: 600..644, Knob: 644..768.
// Each boundary scales independently when the display is resized.
// Never instantiate, move or silently substitute a missing ReaSurroundPan.
// Look up by the FX's reported name, regardless of which slot it occupies.
// Render-only caches: MIDI and mouse edits resolve current parameter
// identities directly, never write through a potentially stale display map.
static bool g_renderingPanel=false;
static unsigned long long g_renderGeneration=0;
struct RenderParamMap {
  unsigned long long generation=0;DWORD checked=0;int count=-1;
  GUID guid{};bool hasGuid=false;
  std::map<std::string,int> exact,lower;
};
static std::map<std::pair<MediaTrack*,int>,RenderParamMap> g_renderParams;
static std::map<MediaTrack*,int> g_renderStripFX,g_renderEQFX,g_renderPreFX,g_renderPanFX,g_renderTrimFX;
static std::map<MediaTrack*,std::map<int,int>> g_renderSendSlots;
static std::string lowerParam(std::string s){for(char& c:s)c=(char)std::tolower((unsigned char)c);return s;}
static int renderParam(MediaTrack* tr,int fx,const char* name,bool insensitive){
  if(!tr||fx<0||!name||!apiFXName||!apiFXNumParams)return -1;
  if(!g_renderingPanel){
    const int count=apiFXNumParams(tr,fx);
    const std::string wanted=insensitive?lowerParam(name):std::string(name);
    for(int i=0;i<count;++i){
      char b[256]{};if(!apiFXName(tr,fx,i,b,sizeof(b)))continue;
      if((insensitive?lowerParam(b):std::string(b))==wanted)return i;
    }
    return -1;
  }
  auto& entry=g_renderParams[{tr,fx}];
  if(entry.generation!=g_renderGeneration){
    const int count=apiFXNumParams(tr,fx);
    const GUID* guid=apiFXGUID?apiFXGUID(tr,fx):nullptr;
    const DWORD now=GetTickCount();
    if(!guid||!entry.hasGuid||std::memcmp(guid,&entry.guid,sizeof(GUID))!=0||
       count!=entry.count||now-entry.checked>=1000){
      entry.exact.clear();entry.lower.clear();entry.count=count;entry.checked=now;
      entry.hasGuid=guid!=nullptr;if(guid)entry.guid=*guid;
      for(int i=0;i<count;++i){char b[256]{};if(!apiFXName(tr,fx,i,b,sizeof(b)))continue;
        entry.exact.emplace(b,i);entry.lower.emplace(lowerParam(b),i);}
    }
    entry.generation=g_renderGeneration;
  }
  const auto& names=insensitive?entry.lower:entry.exact;
  const auto it=names.find(insensitive?lowerParam(name):std::string(name));
  return it==names.end()?-1:it->second;
}
struct RenderCacheScope {
  RenderCacheScope(){
    ++g_renderGeneration;g_renderingPanel=true;
    if(g_renderParams.size()>128)g_renderParams.clear();
    g_renderStripFX.clear();g_renderEQFX.clear();g_renderPreFX.clear();g_renderPanFX.clear();g_renderTrimFX.clear();g_renderSendSlots.clear();
  }
  ~RenderCacheScope(){g_renderingPanel=false;}
};
// PRE gain belongs to the first matching top-level JSFX in signal order.
// The user owns placement. Never scan inside a container or edit the chain.
static bool isNuageTrim(MediaTrack* t,int fx){
 if(!t||fx<0||!apiFXNamedConfig||!apiFXName||!apiFXNumParams)return false;
 char text[1024]{};
 bool match=false;
 if(apiFXNamedConfig(t,fx,"fx_ident",text,sizeof(text))){
  auto name=lowerParam(text);
  const auto pos=name.find_last_of("/\\:");
  if(pos!=std::string::npos)name.erase(0,pos+1);
  match=name=="reanuage_trim.jsfx"||name=="reanuage_trim";
 }
 if(!match&&apiFXNamedConfig(t,fx,"original_name",text,sizeof(text))){
  match=!std::strcmp(text,"JS: ReaNuage Trim")||!std::strcmp(text,"ReaNuage Trim");
 }
 if(!match||apiFXNumParams(t,fx)<1||!apiFXName(t,fx,0,text,sizeof(text)))return false;
 return !std::strcmp(text,"Pre Gain (dB)")||!std::strcmp(text,"Pre Gain");
}
static int trimFX(MediaTrack* t){
 if(!t||!apiFXCount)return -1;
 if(g_renderingPanel){
  auto it=g_renderTrimFX.find(t);if(it!=g_renderTrimFX.end())return it->second;
 }
 int found=-1;
 for(int fx=0,n=apiFXCount(t);fx<n;++fx)if(isNuageTrim(t,fx)){found=fx;break;}
 if(g_renderingPanel)g_renderTrimFX[t]=found;
 return found;
}
static int preControlFX(MediaTrack* t,int pre,int index){
 if(index==4){const int trim=trimFX(t);if(trim>=0)return trim;}
 return pre;
}
static Param trimRead(MediaTrack* t,int fx,const char* title){
 const double n=clamp01(apiFXNormalized(t,fx,0));
 char value[40]{};
 std::snprintf(value,sizeof(value),"%+.1f dB",std::round((n*48.-24.)*10.)/10.);
 return {title,value,n};
}

static int scanSurroundPanFX(MediaTrack* tr){
  if(!tr||!apiFXCount||!apiFXGetName)return -1;
  const int count=apiFXCount(tr);
  for(int fx=0;fx<count;++fx){
    char name[256]{};
    if(!apiFXGetName(tr,fx,name,sizeof(name)))continue;
    std::string low(name);
    for(char &c:low)c=(char)std::tolower((unsigned char)c);
    if(low.find("reasurroundpan")!=std::string::npos)return fx;
  }
  return -1;
}
static int surroundPanFX(MediaTrack* tr){
  if(!g_renderingPanel)return scanSurroundPanFX(tr);
  auto it=g_renderPanFX.find(tr);if(it!=g_renderPanFX.end())return it->second;
  return g_renderPanFX.emplace(tr,scanSurroundPanFX(tr)).first->second;
}
// Keep each display slot's detected pan FX identity. When an instance is
// inserted/replaced, the next repaint reads its *existing* REAPER values,
// without assigning a default centre or waiting for encoder movement.
// A new ReaSurroundPan can briefly expose defaults while its state is
// restored by REAPER or by a track-initialization script. Track changes
// through the first second, without modifying any FX parameters.
struct PanSeen {
  MediaTrack* track=nullptr;
  int fx=-1;
  DWORD firstSeen=0;
  int lastStage=-1;
  double lastLR=0.5,lastFR=0.5,lastBT=0.5;
  // ReaSurroundPan initially draws the source front-centre at floor level,
  // even when its API reports neutral .5 for all three axes.
  // This is strictly a display fallback until a real parameter change.
  bool useInitialVisualPose=false;
};
static PanSeen g_panSeen[16]{};
static void logPanSample(int slot,MediaTrack* tr,int fx,const char* stage){
  if(!tr||fx<0||!apiFXNormalized)return;
  const double lr=apiFXNormalized(tr,fx,3);
  const double fr=apiFXNormalized(tr,fx,4);
  const double bt=apiFXNormalized(tr,fx,5);
  const double lfe=apiFXNormalized(tr,fx,10);
  char msg[300]{};
  std::snprintf(msg,sizeof(msg),
    "[ReaNuage] pan-init %s strip=%d fx=%d lr=%.5f fr=%.5f bt=%.5f lfe=%.5f\\n",
    stage,slot+1,fx,lr,fr,bt,lfe);
  OutputDebugStringA(msg);
  // Easy to attach diagnostics even without a separate debug monitor.
  // Append only during insertion/initialization; never once per paint.
  std::string path=assetDirectory()+"ReaNuage_Pan_Init.log";
  FILE* file=nullptr;
#ifdef _MSC_VER
  fopen_s(&file,path.c_str(),"a");
#else
  file=std::fopen(path.c_str(),"a");
#endif
  if(file){std::fputs(msg,file);std::fclose(file);}
}
// Write the actual REAPER track FX ordering when a pan instance is
// detected. The fx field is a zero-based FX-chain index, not a parameter
// number and not a physical insert slot label.
static void logPanFXChain(int slot,MediaTrack* tr,int detected){
  if(!tr||!apiFXCount||!apiFXGetName)return;
  const std::string path=assetDirectory()+"ReaNuage_Pan_Init.log";
  FILE* file=nullptr;
#ifdef _MSC_VER
  fopen_s(&file,path.c_str(),"a");
#else
  file=std::fopen(path.c_str(),"a");
#endif
  const int count=apiFXCount(tr);
  char message[512]{};
  std::snprintf(message,sizeof(message),
    "[ReaNuage] fx-chain strip=%d count=%d selectedFX=%d\\n",
    slot+1,count,detected);
  OutputDebugStringA(message);
  if(file)std::fputs(message,file);
  for(int fx=0;fx<count;++fx){
    char name[256]{};
    const bool valid=apiFXGetName(tr,fx,name,sizeof(name));
    std::snprintf(message,sizeof(message),
      "[ReaNuage] fx-chain index=%d slot=%d %s name=%s\\n",
      fx,fx+1,fx==detected?"[MATCH]":"       ",
      valid?name:"<name unavailable>");
    OutputDebugStringA(message);
    if(file)std::fputs(message,file);
  }
  if(file)std::fclose(file);
}
static void observePanInstance(int slot,MediaTrack* tr,int fx){
  if(slot<0||slot>=16)return;
  PanSeen &seen=g_panSeen[slot];
  if(seen.track!=tr||seen.fx!=fx){
    seen={};
    seen.track=tr;
    seen.fx=fx;
    seen.firstSeen=GetTickCount();
    if(tr&&fx>=0&&apiFXNormalized){
      seen.lastLR=apiFXNormalized(tr,fx,3);
      seen.lastFR=apiFXNormalized(tr,fx,4);
      seen.lastBT=apiFXNormalized(tr,fx,5);
      seen.useInitialVisualPose=
        std::fabs(seen.lastLR-0.5)<0.0001&&
        std::fabs(seen.lastFR-0.5)<0.0001&&
        std::fabs(seen.lastBT-0.5)<0.0001;
      logPanSample(slot,tr,fx,"detected");
      logPanFXChain(slot,tr,fx);
    }
    return;
  }
  if(!tr||fx<0||!apiFXNormalized)return;
  const DWORD elapsed=GetTickCount()-seen.firstSeen;
  const double lr=apiFXNormalized(tr,fx,3);
  const double fr=apiFXNormalized(tr,fx,4);
  const double bt=apiFXNormalized(tr,fx,5);
  const bool changed=std::fabs(lr-seen.lastLR)>0.0001||
                     std::fabs(fr-seen.lastFR)>0.0001||
                     std::fabs(bt-seen.lastBT)>0.0001;
  if(changed){
    seen.lastLR=lr;
    seen.lastFR=fr;
    seen.lastBT=bt;
    seen.useInitialVisualPose=false;
    if(elapsed<=1500)logPanSample(slot,tr,fx,"changed");
  }
  if(elapsed>1500)return;
  const int stage=elapsed>=1000?2:elapsed>=250?1:0;
  if(stage>seen.lastStage&&stage>0){
    seen.lastStage=stage;
    logPanSample(slot,tr,fx,stage==1?"250ms":"1000ms");
  }
}
// Resolve optional Fairlight pan functions by their actual exposed REAPER
// parameter names. Never assume numerical indices for Divergence, Rotation,
// Pan Defeat or Divergence Mode; they vary across panner versions.
// Nuage Fader V1.2 surround subparameter layout. Bind only exact
// names to avoid accidentally manipulating an individual source instead
// of a scene control. ReaSurroundPan lacks several Nuendo multipanner
// parameters; leave those assignments unavailable until a suitable panner exists.
struct NuagePanSpec {const char* title;const char* names[4];int direction;};
static const NuagePanSpec panSpecs[9][2]={
 {{"L-R PAN",{"scene X","Edit X","Left-Right Pan","L-R Pan"},-1},{"DIVERGENCE",{"in 1 Divergence",nullptr,nullptr,nullptr},1}},
 {{"F-R PAN",{"scene Y","Edit Y","Front-Rear Pan","F-R Pan"},-1},{"B-T PAN",{"scene Z","Edit Z","B-T Pan","Elevation"},1}},
 {{"CENTER %",{"Center","Center %","Center Distribution","scene center"},1},{"SIDE %",{"Side","Side %","Side Focus","scene side"},1}},
 {{"LFE ALL",{"LFE Level","Global LFE","LFE","scene LFE"},1},{"",{},1}},
 {{"CENTER DIST",{"Center","Center %","Center Distribution","scene center"},1},{"FRONT FOCUS",{"Front Focus",nullptr,nullptr,nullptr},1}},
 {{"SIDE FOCUS",{"Side","Side %","Side Focus","scene side"},1},{"REAR FOCUS",{"Rear Focus",nullptr,nullptr,nullptr},1}},
 {{"L PAN",{"in 1 X","Left Pan",nullptr,nullptr},-1},{"R PAN",{"in 2 X","Right Pan",nullptr,nullptr},-1}},
 {{"FRONT PAN",{"in 1 Y","Front Pan",nullptr,nullptr},-1},{"REAR PAN",{"in 2 Y","Rear Pan",nullptr,nullptr},-1}},
 {{"B-T PAN",{"scene Z","Edit Z","B-T Pan","Elevation"},1},{"Z SHAPE",{"Z-Shape","Z shape","scene Z shape","Elevation Pattern"},1}}
};
static int exactPanParam(MediaTrack* t,int fx,const char* wanted){
  return renderParam(t,fx,wanted,true);
}
static int nuagePanInputCount(MediaTrack* tr,int fx);
static int panParameter(MediaTrack* t,int fx,int page,int layer){
  if(!t||fx<0||page<0||page>=9)return -1;
  if((page==6||page==7)&&layer&&nuagePanInputCount(t,fx)==1)return -1;
  for(const auto* name:panSpecs[page][layer].names){const int p=exactPanParam(t,fx,name);if(p>=0)return p;}
  if(page==3&&layer&&nuagePanInputCount(t,fx)==1)return exactPanParam(t,fx,"in 1 LFE");
  if(page==4&&!layer){for(const char* n:{"Centre","Centre %","Center percent","Center level","Center trim","Center gain","Center amount"}){int p=exactPanParam(t,fx,n);if(p>=0)return p;}}
  if(page==5&&!layer){for(const char* n:{"Side percent","Side level","Side trim","Side gain","Side amount"}){int p=exactPanParam(t,fx,n);if(p>=0)return p;}}
  return -1;
}
static int nuageInlinePanParam(MediaTrack* t,int fx){return panParameter(t,fx,g_panPage,isAltHeld()?1:0);}
using TrackFX_GetParameterStepSizes_t=bool (*)(MediaTrack*,int,int,double*,double*,double*,bool*);
static TrackFX_GetParameterStepSizes_t apiFXSteps{};
static bool (*apiPanFormatNormalized)(MediaTrack*,int,int,double,char*,int)=nullptr;
static int panShapeSteps(MediaTrack* tr,int fx){
  const int p=panParameter(tr,fx,8,1);if(p<0)return 0;
  // ReaSurroundPan's native formatted values provide an independent
  // enumeration check even if step metadata is missing or ambiguous.
  struct ShapeCache{GUID guid{};int p=-1,count=0,steps=0;};
  static std::map<std::pair<MediaTrack*,int>,ShapeCache> cache;
  if(cache.size()>128)cache.clear();
  const GUID* id=apiFXGUID?apiFXGUID(tr,fx):nullptr;
  const int count=apiFXNumParams?apiFXNumParams(tr,fx):0;
  auto& c=cache[{tr,fx}];
  if(id&&c.p==p&&c.count==count&&!std::memcmp(id,&c.guid,sizeof(GUID)))return c.steps;
  c={};if(id)c.guid=*id;c.p=p;c.count=count;
  double step=0,minor=0,major=0;bool toggle=false;
  if(apiFXSteps&&apiFXSteps(tr,fx,p,&step,&minor,&major,&toggle)&&!toggle&&step>0.&&step<=1.){
    const int n=1+(int)std::lround(1./step);if(n>=2&&n<=32)c.steps=n;
  }
  if(apiPanFormatNormalized){
    std::vector<std::string> names;bool reliable=true;
    for(int i=0;i<=128;++i){char v[128]{};
      if(!apiPanFormatNormalized(tr,fx,p,i/128.,v,sizeof(v))||!v[0]){reliable=false;break;}
      if(names.empty()||names.back()!=v){if(std::find(names.begin(),names.end(),v)!=names.end()){reliable=false;break;}names.emplace_back(v);}
      if(names.size()>32){reliable=false;break;}
    }
    if(reliable&&names.size()>=2){
      const int n=(int)names.size();
      for(int i=0;i<n;++i){char v[128]{};if(!apiPanFormatNormalized(tr,fx,p,i/(double)(n-1),v,sizeof(v))||names[i]!=v){reliable=false;break;}}
      if(reliable)c.steps=n;
    }
  }
  return c.steps;
}
struct PanLayout {const char* label;const char* code;int channels;};
static const PanLayout panLayouts[]={{"Stereo","2",2},{"5.1","6",6},{"7.1","8",8},{"7.1.2","10",10},{"7.1.4","12",12},{"9.1.6","16",16}};
static constexpr int PanLayoutCount=(int)(sizeof(panLayouts)/sizeof(panLayouts[0]));
static std::string panShapeLabel(MediaTrack* tr,int fx,int shape,int steps){
  const int p=panParameter(tr,fx,8,1);char value[128]{};
  if(p>=0&&steps>1&&apiPanFormatNormalized&&apiPanFormatNormalized(tr,fx,p,shape/(double)(steps-1),value,sizeof(value))&&value[0])return value;
  return std::to_string(shape+1);
}
static void dumpPanParameters(MediaTrack* tr,int fx){
  if(!tr||fx<0||!apiFXName||!apiFXNumParams)return;
  FILE* file=nullptr;const std::string path=assetDirectory()+"ReaNuage_Pan_Parameters.log";
#ifdef _MSC_VER
  fopen_s(&file,path.c_str(),"w");
#else
  file=std::fopen(path.c_str(),"w");
#endif
  if(!file)return;
  for(int i=0;i<apiFXNumParams(tr,fx);++i){char name[256]{},value[256]{};double step=0,minor=0,major=0;bool toggle=false;
    apiFXName(tr,fx,i,name,sizeof(name));if(apiFXFormatted)apiFXFormatted(tr,fx,i,value,sizeof(value));
    if(apiFXSteps)apiFXSteps(tr,fx,i,&step,&minor,&major,&toggle);
    std::fprintf(file,"%d | %s | %s | step %.8f | toggle %d\\n",i,name,value,step,(int)toggle);
  }
  for(const char* key:{"NUMCHANNELS","NUMSPEAKERS"}){char buf[128]{};if(apiFXNamedConfig&&apiFXNamedConfig(tr,fx,key,buf,sizeof(buf)))std::fprintf(file,"%s = %s\\n",key,buf);}
  std::fclose(file);
}
static std::string panOutputCode(MediaTrack* tr,int fx){
  char buf[64]{};return tr&&fx>=0&&apiFXNamedConfig&&apiFXNamedConfig(tr,fx,"NUMSPEAKERS",buf,sizeof(buf))?buf:"";
}
static int panOutputIndex(MediaTrack* tr,int fx){
  const auto code=panOutputCode(tr,fx);
  for(int i=0;i<PanLayoutCount;++i)if(code==panLayouts[i].code)return i;
  return -1;
}
static bool setPanConfig(MediaTrack* tr,int fx,bool output,int value){
  if(!routeValid(tr)||fx<0||fx!=surroundPanFX(tr)||!apiFXSetConfig)return false;
  if(output&&(value<0||value>=PanLayoutCount))return false;
  if(!output&&(value<1||value>128))return false;
  // Preserve existing track width/routing; expand only if necessary.
  const int wanted=output?panLayouts[value].channels:value;
  if(apiGetVal&&apiSetVal&&apiGetVal(tr,"I_NCHAN")<wanted)
    apiSetVal(tr,"I_NCHAN",(double)std::max(2,(wanted+1)&~1));
  const std::string code=output?panLayouts[value].code:std::to_string(value);
  return apiFXSetConfig(tr,fx,output?"NUMSPEAKERS":"NUMCHANNELS",code.c_str());
}
static bool resetPanInputs(MediaTrack* tr,int fx){
  if(!routeValid(tr)||fx<0||fx!=surroundPanFX(tr)||!apiFXSetConfig)return false;
  // Native ReaSurroundPan input Reset. Do not change channel count,
  // output speaker layout, FX identity or track routing.
  if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(nullptr);
  const bool ok=apiFXSetConfig(tr,fx,"RESETCHANNELS","1");
  if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(nullptr,"ReaNuage: Reset panner input layout",-1);
  g_renderParams.erase({tr,fx});
  redrawNuageRacks();
  return ok;
}
static void stepPanInput(MediaTrack* tr,int fx,int ticks){
  const int n=nuagePanInputCount(tr,fx);if(n<1||!ticks)return;
  const int idx=n==1?0:(n+1)/2;
  const int next=std::clamp(idx+ticks,0,64);setPanConfig(tr,fx,false,next==0?1:next*2);
}
static std::vector<int> panLFEParams(MediaTrack* tr,int fx){
  std::vector<int> p;const int global=panParameter(tr,fx,3,0);if(global>=0){p.push_back(global);return p;}
  const int n=nuagePanInputCount(tr,fx);
  for(int i=1;i<=n;++i){const std::string name="in "+std::to_string(i)+" LFE";const int v=exactPanParam(tr,fx,name.c_str());if(v>=0)p.push_back(v);}
  return p;
}
// The native stereo panner is not an FX and must never be represented by
// an invented FX index or a surround parameter. Resolve current mode each
// time so mixed banks and externally changed pan modes work automatically.
enum NativePanControl {NativeNone=-1,NativeBalance,NativeCenter,NativeWidth,NativeLeft,NativeRight};
struct NativePanState {int mode=-1;double first=0.,second=1.;};
static NativePanState nativePanState(MediaTrack* tr){
  NativePanState s;
  if(!routeValid(tr)||!apiGetVal)return s;
  s.mode=(int)apiGetVal(tr,"I_PANMODE");
  s.first=apiGetVal(tr,s.mode==6?"D_DUALPANL":"D_PAN");
  s.second=apiGetVal(tr,s.mode==6?"D_DUALPANR":"D_WIDTH");
  int mode=s.mode;double a=s.first,b=s.second;
  if(apiTrackUIPan&&apiTrackUIPan(tr,&a,&b,&mode)&&std::isfinite(a)&&std::isfinite(b)){
    s.mode=mode;s.first=a;s.second=b;
  }
  if(s.mode!=0&&s.mode!=3&&s.mode!=5&&s.mode!=6)s.mode=3;
  s.first=std::clamp(s.first,-1.,1.);s.second=std::clamp(s.second,-1.,1.);
  return s;
}
// Mode selection is structural, not an automatable pan coordinate.
static bool nativePanModeAvailable(MediaTrack* tr){
  return routeValid(tr)&&!isSurfaceMaster(tr)&&apiGetVal&&apiSetVal&&surroundPanFX(tr)<0;
}
static Param nativePanModeRead(MediaTrack* tr){
  if(!nativePanModeAvailable(tr))return {"PAN MODE","--",0.};
  const int mode=nativePanState(tr).mode;
  return {"PAN MODE",mode==6?"DUAL PAN":mode==5?"STEREO PAN":mode==0?"CLASSIC":"BALANCE",mode==6?1.:0.};
}
static void toggleNativePanMode(MediaTrack* tr){
  if(!nativePanModeAvailable(tr))return;
  const int target=nativePanState(tr).mode==6?3:6;
  const auto peers=qStructuralTargets(tr);
  const bool undo=apiUndoBegin&&apiUndoEnd;
  if(undo)apiUndoBegin(nullptr);
  // Let REAPER own its stored pan positions and mode transitions.
  if(apiSetVal(tr,"I_PANMODE",target)){
    for(auto* t:peers)if(nativePanModeAvailable(t))apiSetVal(t,"I_PANMODE",target);
  }
  if(undo)apiUndoEnd(nullptr,"ReaNuage stereo pan mode",-1);
  redrawNuageRacks();
}
static bool inlineNativePanModeSlot(){return false;}
static bool focusNativePanModeSlot(int){return false;}
static NativePanControl nativePanControl(MediaTrack* tr,int page,int layer){
  if(page!=0||layer<0||layer>1||!routeValid(tr))return NativeNone;
  const int mode=nativePanState(tr).mode;
  if(mode==6)return layer?NativeRight:NativeLeft;
  if(mode==5||mode==0)return layer?NativeWidth:NativeCenter;
  return !layer&&mode==3?NativeBalance:NativeNone;
}
static int nativePanLayer(NativePanControl c){return c==NativeWidth||c==NativeRight?1:0;}
static const char* nativePanTitle(NativePanControl c){
  switch(c){case NativeBalance:return "BALANCE";case NativeCenter:return "L-R PAN";case NativeWidth:return "WIDTH";case NativeLeft:return "L PAN";case NativeRight:return "R PAN";default:return "";}
}
static double nativePanValue(MediaTrack* tr,NativePanControl c){
  const auto s=nativePanState(tr);return nativePanLayer(c)?s.second:s.first;
}
static double nativePanDefault(NativePanControl c){return c==NativeWidth||c==NativeRight?1.:c==NativeLeft?-1.:0.;}
static bool nativePanWritable(MediaTrack* tr,NativePanControl c){
  return c!=NativeNone&&routeValid(tr)&&surroundPanFX(tr)<0&&nativePanControl(tr,0,nativePanLayer(c))==c&&
    (nativePanLayer(c)?apiSetTrackUIWidth!=nullptr:apiSetTrackUIPan!=nullptr);
}
static Param nativePanRead(MediaTrack* tr,NativePanControl c){
  if(c==NativeNone)return {"","--",0.};
  const double v=nativePanValue(tr,c);char text[48]{};
  if(c==NativeWidth)std::snprintf(text,sizeof(text),"%+.0f%%",100*v);
  else if(std::abs(v)<.005)std::snprintf(text,sizeof(text),"C");
  else std::snprintf(text,sizeof(text),"%s %.0f",v<0?"L":"R",std::abs(v)*100);
  return {nativePanTitle(c),text,(v+1.)*.5};
}
static void nativePanWrite(MediaTrack* tr,NativePanControl c,double value,bool absolute=false){
  if(!nativePanWritable(tr,c))return;
  value=std::clamp(value,-1.,1.);
  const double before=nativePanValue(tr,c);
  struct Peer{MediaTrack* track;double before;};std::vector<Peer> peers;
  if(qLinkActive(tr))for(auto* t:qStructuralTargets(tr)){
    // Never gang native pan onto an immersive plug-in or a different
    // semantic control (e.g. stereo width vs right-channel dual pan).
    if(t!=tr&&nativePanWritable(t,c))peers.push_back({t,nativePanValue(t,c)});
  }
  auto write=[c](MediaTrack* t,double v){
    auto fn=nativePanLayer(c)?apiSetTrackUIWidth:apiSetTrackUIPan;
    if(fn)fn(t,std::clamp(v,-1.,1.),false,true,3);
  };
  write(tr,value);
  for(const auto& p:peers)write(p.track,g_qAbs||absolute?value:p.before+value-before);
  redrawNuageRacks();
}
static void resetNativePan(MediaTrack* tr,NativePanControl c){
  if(!nativePanWritable(tr,c))return;
  if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(nullptr);
  nativePanWrite(tr,c,nativePanDefault(c),true);
  if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(nullptr,"ReaNuage native pan reset",-1);
}
static void stepPanParameter(MediaTrack* tr,int fx,int page,int layer,int ticks){
  if(fx<0){
    const auto c=nativePanControl(tr,page,layer);
    if(ticks&&nativePanWritable(tr,c))nativePanWrite(tr,c,nativePanValue(tr,c)+ticks*(isShiftHeld()?.002:.02));
    return;
  }
  if(!tr||fx<0||!ticks||!apiFXNormalized||!apiFXSetNormalized)return;
  if(page==0&&layer){
    for(const char* n:{"in 1 Divergence","in 2 Divergence"}){int p=exactPanParam(tr,fx,n);if(p>=0)apiFXSetNormalized(tr,fx,p,clamp01(apiFXNormalized(tr,fx,p)+ticks*(isShiftHeld()?.001:.01)));}return;
  }
  if(page==3&&!layer){
    for(int p:panLFEParams(tr,fx))apiFXSetNormalized(tr,fx,p,clamp01(apiFXNormalized(tr,fx,p)+ticks*(isShiftHeld()?.001:.01)));
    return;
  }
  const int p=panParameter(tr,fx,page,layer);if(p<0)return;
  const double n=apiFXNormalized(tr,fx,p);
  if(page==8&&layer){const int steps=panShapeSteps(tr,fx);if(steps>1)apiFXSetNormalized(tr,fx,p,std::clamp((int)std::lround(n*(steps-1))+ticks,0,steps-1)/(double)(steps-1));return;}
  apiFXSetNormalized(tr,fx,p,clamp01(n+panSpecs[page][layer].direction*ticks*(isShiftHeld()?.001:.01)));
}
static int inlinePanSwitchParam(MediaTrack* t,int fx){
  return g_panPage==0&&!isAltHeld()?exactPanParam(t,fx,"pan defeat"):-1;
}
static Param inlinePanParam(MediaTrack* track,int fx,int param,const char* title){
  if(param==0&&fx>=0&&apiFXNormalized&&isNuageTrim(track,fx))return trimRead(track,fx,title);
  if(surfaceReaEQ(track,fx)&&(reaVirtual(param)||reaGainParam(param))){char b[80]{};if(apiFXFormatted)apiFXFormatted(track,fx,param,b,sizeof(b));return {title,b,clamp01(apiFXNormalized(track,fx,param))};}
  if(fx<0||param<0||!apiFXNumParams||!apiFXNormalized||
     param>=apiFXNumParams(track,fx))return {title,"--",0.5};
  char value[256]{};
  if(apiFXFormatted)apiFXFormatted(track,fx,param,value,sizeof(value));
  return {title,value[0]?value:"--",clamp01(apiFXNormalized(track,fx,param))};
}
static Param panRead(MediaTrack* tr,int fx,int page,int layer){
  const char* title=panSpecs[page][layer].title;
  if(!tr)return {title,"--",0};
  if(fx<0)return nativePanRead(tr,nativePanControl(tr,page,layer));
  if(page==3&&!layer){const auto params=panLFEParams(tr,fx);if(params.empty())return {title,"--",0.};auto p=inlinePanParam(tr,fx,params.front(),title);if(params.size()>1&&apiFXNormalized){double sum=0;for(int k:params)sum+=apiFXNormalized(tr,fx,k);p.norm=sum/params.size();}return p;}
  return inlinePanParam(tr,fx,panParameter(tr,fx,page,layer),title);
}
static Param getInlinePan(MediaTrack* track){
  const int fx=surroundPanFX(track);
  if(fx<0&&inlineNativePanModeSlot())return nativePanModeRead(track);
  return panRead(track,fx,g_panPage,isAltHeld()?1:0);
}
// Dream II AIR EQ VST3, based on the supplied exact 33-parameter order.
// Each original Fairlight Dual Controller EQ page becomes two inline pages:
// A: band gain / Q, press band-in / shape (plugin bands 2..5)
// B: band frequency / EQ output gain, press unavailable range / global EQ-in
static int airEQFX(MediaTrack* tr){
  if(!tr||!apiFXCount||!apiFXGetName)return -1;
  const int count=apiFXCount(tr);
  for(int i=0;i<count;++i){
    char name[256]{};
    if(!apiFXGetName(tr,i,name,sizeof(name)))continue;
    std::string low(name);
    for(char &ch:low)ch=(char)std::tolower((unsigned char)ch);
    if(low.find("dream ii air eq")!=std::string::npos)return i;
  }
  return -1;
}
// Read discrete plugin stepping rather than assuming the number of EQ shapes.
using TrackFX_GetParam_t=double (*)(MediaTrack*,int,int,double*,double*);

static TrackFX_GetParam_t apiFXParam{};

struct AirEQCoeffs {double b0=1,b1=0,b2=0,a1=0,a2=0;};
struct AirEQSettings {double hz=1000,gain=0,q=0.9;int shape=0;bool enabled=false;};
// Coefficients copied mathematically from the custom Dream II AIR EQ
// Source__EQCore.h (RBJ biquads, including the same shelving alpha).
static AirEQCoeffs airEQDesign(const AirEQSettings& p,int band,double sr){
  if(!p.enabled||sr<=0)return {};
  // highPass, lowPass, lowShelf, bell, highShelf, notch.
  const int type=band==0?(p.shape==0?0:2):
    band==5?(p.shape==0?1:4):
    p.shape==0?3:p.shape==1?2:p.shape==2?4:5;
  if((type==2||type==3||type==4)&&std::fabs(p.gain)<1e-9)return {};
  const double freq=std::clamp(p.hz,10.0,sr*0.475);
  constexpr double pi=3.14159265358979323846;
  const double w=2*pi*freq/sr,cs=std::cos(w),sn=std::sin(w);
  const double A=std::pow(10.0,p.gain/40.0);
  const double alpha=sn/(2*std::clamp(p.q,0.15,18.0));
  double b0=1,b1=0,b2=0,a0=1,a1=0,a2=0;
  switch(type){
    case 3:
      b0=1+alpha*A;b1=-2*cs;b2=1-alpha*A;
      a0=1+alpha/A;a1=-2*cs;a2=1-alpha/A;break;
    case 5:
      b0=1;b1=-2*cs;b2=1;
      a0=1+alpha;a1=-2*cs;a2=1-alpha;break;
    case 0:
    case 1:{
      const double bw=sn/(2*0.7071067811865476);
      if(type==0){b0=(1+cs)*0.5;b1=-(1+cs);b2=b0;}
      else{b0=(1-cs)*0.5;b1=1-cs;b2=b0;}
      a0=1+bw;a1=-2*cs;a2=1-bw;break;
    }
    case 2:
    case 4:{
      const double t=2*std::sqrt(A)*sn/std::sqrt(2.0);
      if(type==2){
        b0=A*((A+1)-(A-1)*cs+t);
        b1=2*A*((A-1)-(A+1)*cs);
        b2=A*((A+1)-(A-1)*cs-t);
        a0=(A+1)+(A-1)*cs+t;
        a1=-2*((A-1)+(A+1)*cs);
        a2=(A+1)+(A-1)*cs-t;
      }else{
        b0=A*((A+1)+(A-1)*cs+t);
        b1=-2*A*((A-1)+(A+1)*cs);
        b2=A*((A+1)+(A-1)*cs-t);
        a0=(A+1)-(A-1)*cs+t;
        a1=2*((A-1)-(A+1)*cs);
        a2=(A+1)-(A-1)*cs-t;
      }
      break;
    }
  }
  return {b0/a0,b1/a0,b2/a0,a1/a0,a2/a0};
}
static double airEQMagnitudeDb(const AirEQCoeffs& c,double hz,double sr){
  constexpr double pi=3.14159265358979323846;
  const double w=2*pi*std::clamp(hz,0.0,sr*0.49)/sr;
  const std::complex<double> z=std::polar(1.0,-w),z2=z*z;
  const auto num=c.b0+c.b1*z+c.b2*z2;
  const auto den=1.0+c.a1*z+c.a2*z2;
  const double mag=std::abs(num)/std::max(1e-20,std::abs(den));
  return 20*std::log10(std::max(1e-12,mag));
}
using GetAudioDeviceInfo_t=bool (*)(const char*,char*,int);
static GetAudioDeviceInfo_t apiAudioDeviceInfo{};
static double airEQSampleRate(){
  char value[64]{};
  if(apiAudioDeviceInfo&&apiAudioDeviceInfo("SRATE",value,sizeof(value))){
    const double sr=std::atof(value);
    if(sr>=8000&&sr<=768000)return sr;
  }
  return 48000.0;
}

struct AIRBandIndex {int freq=-1,gain=-1,q=-1,in=-1,shape=-1;};
struct AIRParameterMap {
  MediaTrack* track=nullptr;
  int fx=-1,fxCount=-1,paramCount=-1;
  AIRBandIndex bands[6]{};
  int output=-1,globalIn=-1;
};
static std::map<MediaTrack*,AIRParameterMap> g_airEQMaps;
static int airEQNameIndex(MediaTrack* tr,int fx,const std::string& wanted){
  if(!apiFXName||!apiFXNumParams)return -1;
  const int count=apiFXNumParams(tr,fx);
  for(int i=0;i<count;++i){
    char name[256]{};
    if(apiFXName(tr,fx,i,name,sizeof(name))&&wanted==name)return i;
  }
  return -1;
}
static AIRParameterMap& airEQMap(MediaTrack* tr,int fx){
  auto& m=g_airEQMaps[tr];
  const int count=apiFXNumParams?apiFXNumParams(tr,fx):0;
  const int totalFX=apiFXCount?apiFXCount(tr):0;
  bool valid=m.track==tr&&m.fx==fx&&m.fxCount==totalFX&&m.paramCount==count;
  // Check stable parameter identity to detect FX replacement without
  // incorrectly reusing cached indices for the same MediaTrack pointer.
  if(valid&&m.bands[0].freq>=0&&apiFXName){
    char name[256]{};
    valid=apiFXName(tr,fx,m.bands[0].freq,name,sizeof(name))&&
      std::strcmp(name,"Band 1 Frequency")==0;
  }
  if(valid)return m;
  m=AIRParameterMap{};
  m.track=tr;m.fx=fx;m.fxCount=totalFX;m.paramCount=count;
  for(int band=0;band<6;++band){
    const std::string prefix="Band "+std::to_string(band+1)+" ";
    AIRBandIndex& b=m.bands[band];
    b.freq=airEQNameIndex(tr,fx,prefix+"Frequency");
    b.gain=airEQNameIndex(tr,fx,prefix+"Gain");
    b.q=airEQNameIndex(tr,fx,prefix+"Q");
    b.in=airEQNameIndex(tr,fx,prefix+"In");
    b.shape=airEQNameIndex(tr,fx,prefix+(band==0||band==5?"Filter Type":"Shape"));
  }
  m.output=airEQNameIndex(tr,fx,"EQ Output Gain");
  m.globalIn=airEQNameIndex(tr,fx,"EQ In");
  return m;
}
// In REAPER, many VST3 host parameters are exposed on a normalized
// 0..1 scale even when JUCE's internal parameter value is in Hz/dB/Q.
// Decode the exact six-band AIR EQ parameter ranges and shape choices,
// using the plugin's formatted value where possible.
static double airEQRaw(MediaTrack* tr,int fx,int param,double fallback){
  if(param<0||!apiFXParam)return fallback;
  double minVal=0,maxVal=1;
  const double raw=apiFXParam(tr,fx,param,&minVal,&maxVal);
  if(!std::isfinite(raw))return fallback;
  // Read the exact parameter name so every conversion follows the
  // original JUCE processor definition rather than an arbitrary index.
  char name[256]{};
  if(!apiFXName||!apiFXName(tr,fx,param,name,sizeof(name)))return raw;
  const std::string title(name);
  const bool isFrequency=title.find("Frequency")!=std::string::npos;
  const bool isGain=title.find("Gain")!=std::string::npos;
  const bool isQ=title.size()>=2&&title.compare(title.size()-2,2," Q")==0;
  const bool isShape=title.find("Shape")!=std::string::npos||
                     title.find("Filter Type")!=std::string::npos;
  const bool normalized=minVal>=-0.0001&&maxVal<=1.0001;
  if(!normalized)return raw;
  const double v=clamp01(raw);
  if(isFrequency||isGain||isQ){
    // The VST3 formatted value is generated by JUCE from its real units.
    // This is preferred over duplicating the plugin's skew/step logic.
    if(apiFXFormatted){
      char formatted[128]{};
      if(apiFXFormatted(tr,fx,param,formatted,sizeof(formatted))&&formatted[0]){
        char* end=nullptr;
        const double display=std::strtod(formatted,&end);
        if(end!=formatted&&std::isfinite(display)){
          const std::string suffix(end);
          if(isFrequency){
            if(suffix.find("kHz")!=std::string::npos||
               suffix.find("KHz")!=std::string::npos)
              return display*1000.0;
            return display; // Hz
          }
          return display; // dB or Q
        }
      }
    }
    // Fallback to the documented JUCE NormalisableRange values.
    if(isFrequency){
      const double skew=std::log(0.5)/
                         std::log((1000.0-10.0)/(22000.0-10.0));
      return 10.0+21990.0*std::pow(v,1.0/skew);
    }
    if(isQ){
      return 0.3+9.7*std::pow(v,1.0/0.36);
    }
    return title=="EQ Output Gain"?-12.0+24.0*v:-18.0+36.0*v;
  }
  if(isShape){
    const bool filter=title.find("Filter Type")!=std::string::npos;
    return std::lround(v*(filter?1.0:3.0));
  }
  return v;
}
static void paintAIRGraph(HDC dc,MediaTrack* tr,int x,int y,int w,int h){
  if(!tr||w<8||h<8)return;
  const int fx=airEQFX(tr);
  if(fx<0||!apiFXParam||!apiFXNumParams||!apiFXName){
    label(dc,"NO EQ",x,y,w,h,11,rgb(105,124,134),true);
    return;
  }
  AIRParameterMap& m=airEQMap(tr,fx);
  if(m.globalIn<0||m.output<0||m.bands[0].freq<0){
    label(dc,"EQ MAP?",x,y,w,h,11,rgb(234,151,92),true);
    return;
  }
  const bool globalIn=airEQRaw(tr,fx,m.globalIn,1)>=0.5;
  const double output=airEQRaw(tr,fx,m.output,0);
  const double sr=airEQSampleRate();
  std::array<AirEQCoeffs,6> coeffs{};
  for(int band=0;band<6;++band){
    const auto& b=m.bands[band];
    AirEQSettings p{};
    p.hz=airEQRaw(tr,fx,b.freq,1000);
    p.gain=airEQRaw(tr,fx,b.gain,0);
    p.q=airEQRaw(tr,fx,b.q,0.9);
    p.enabled=globalIn&&airEQRaw(tr,fx,b.in,1)>=0.5;
    p.shape=(int)std::lround(airEQRaw(tr,fx,b.shape,0));
    coeffs[(size_t)band]=airEQDesign(p,band,sr);
  }
  // A compact diagnostic pulse for confirming physical parameter values
  // rather than silently assuming normalized VST3 values.
  static DWORD lastDebug=0;
  const DWORD now=GetTickCount();
  if(now-lastDebug>=2000){
    lastDebug=now;
    const auto& b=m.bands[1];
    char logLine[512]{};
    std::snprintf(logLine,sizeof(logLine),
      "[EVO EQ graph] fx=%d params=%d SR=%.0f EQIn=%d output=%.2f "
      "B2 idx=%d/%d/%d/%d/%d Hz=%.2f dB=%.2f Q=%.3f Shape=%.0f In=%.0f\\n",
      fx,m.paramCount,sr,globalIn?1:0,output,
      b.freq,b.gain,b.q,b.in,b.shape,
      airEQRaw(tr,fx,b.freq,0),airEQRaw(tr,fx,b.gain,0),
      airEQRaw(tr,fx,b.q,0),airEQRaw(tr,fx,b.shape,0),
      airEQRaw(tr,fx,b.in,0));
    OutputDebugStringA(logLine);
  }
  const int insetX=std::max(3,w/18),insetY=std::max(3,h/12);
  const int left=x+insetX,right=x+w-insetX;
  const int top=y+insetY,bottom=y+h-insetY;
  if(right<=left||bottom<=top)return;
  const int mid=(top+bottom)/2;
  line(dc,left,mid,right,mid,rgb(58,65,54));
  POINT pts[256]{};
  const int n=std::min(256,right-left+1);
  const double logRange=std::log(2200.0);
  for(int i=0;i<n;++i){
    const double t=(double)i/(n-1);
    const double hz=10.0*std::exp(logRange*t);
    double db=globalIn?output:0.0;
    for(const auto& c:coeffs)db+=airEQMagnitudeDb(c,hz,sr);
    db=std::clamp(db,-24.0,24.0);
    pts[i]={left+(int)std::lround((right-left)*t),
            mid-(int)std::lround(db*(bottom-top)/48.0)};
  }
  const auto old=SelectObject(dc,cachedPen(rgb(238,220,89),2));
  Polyline(dc,pts,n);
  SelectObject(dc,old);
}
// Original Fairlight Dual Controller Filters page: LP then HP.
// Our 6-band AIR EQ implements LP on band 6, HP on band 1.
// One encoder/switch pair per inline page; ALT switches to shelf gain/type.
static int filterBand(){return g_eqPage==0?5:0;}
static const char* filterName(){return g_eqPage==0?"LP":"HP";}
static int filterParam(MediaTrack* tr,int fx,bool alternate,bool switchParam){
  if(fx<0||!apiFXName||!apiFXNumParams)return -1;
  const AIRBandIndex& b=airEQMap(tr,fx).bands[filterBand()];
  if(switchParam)return alternate?b.shape:b.in;
  return alternate?b.gain:b.freq;
}
// Exact host-visible parameter names from our Channel Strip VST3.
struct NuagePreSpec{const char* name;const char* title;const char* press;};
static const NuagePreSpec preSpecs[]={
 {"Pre Low Cut","LC","Pre Low Cut Enabled"},
 {"Pre High Cut","HC","Pre High Cut Enabled"},
 {"Pre Low Cut Slope","LC SLOPE","Pre Low Cut Enabled"},
 {"Pre High Cut Slope","HC SLOPE","Pre High Cut Enabled"},
 {"Pre Gain","GAIN",nullptr},
 {"Pre Polarity Invert","PHASE","Pre Polarity Invert"}
};
static int preIndex(){return std::clamp(g_prePage,0,2);}
static int scanChannelStripFX(MediaTrack*){return -1;}
static int channelStripFX(MediaTrack* tr){
  if(!g_renderingPanel)return scanChannelStripFX(tr);
  auto it=g_renderStripFX.find(tr);if(it!=g_renderStripFX.end())return it->second;
  return g_renderStripFX.emplace(tr,scanChannelStripFX(tr)).first->second;
}
// Channel EQ is the primary PRE/EQ processor, independent of DYN.
// Prefer the original host identity; permit known display variants and the
// bundle filename, but never bind an unrelated EQ based on its name alone.
static bool channelProcessorName(std::string name,bool pre){
  name=lowerParam(name);
  auto trim=[](std::string& s){while(!s.empty()&&std::isspace((unsigned char)s.back()))s.pop_back();size_t i=0;while(i<s.size()&&std::isspace((unsigned char)s[i]))++i;s.erase(0,i);};
  trim(name);
  if(name.rfind("vst3:",0)==0){name.erase(0,5);trim(name);}
  // REAPER may append a channel-count suffix to an installed FX label.
  const auto suffix=name.rfind(" (");
  if(suffix!=std::string::npos&&name.size()>suffix+5&&name.back()==')'){
    auto tail=name.substr(suffix+2,name.size()-suffix-3);
    if(tail.size()>2&&tail.compare(tail.size()-2,2,"ch")==0){
      tail.resize(tail.size()-2);trim(tail);
      if(!tail.empty()&&std::all_of(tail.begin(),tail.end(),[](char c){return c>='0'&&c<='9';}))name.resize(suffix);
    }
  }
  return pre?(name=="channel pre (independent audio tools)"||name=="channel pre"):(name=="channel eq (independent audio tools)"||name=="channel eq");
}
static bool channelProcessorCandidate(MediaTrack* tr,int fx,bool pre){
  char name[1024]{};
  if(apiFXNamedConfig&&apiFXNamedConfig(tr,fx,"original_name",name,sizeof(name))&&name[0]&&channelProcessorName(name,pre))return true;
  // Bundle basename is stable even when an FX is renamed in the chain.
  char ident[2048]{};
  if(apiFXNamedConfig&&apiFXNamedConfig(tr,fx,"fx_ident",ident,sizeof(ident))&&ident[0]){
    std::string s=lowerParam(ident);
    const std::string bundle=pre?"channel pre.vst3":"channel eq.vst3";
    size_t pos=s.find(bundle);
    while(pos!=std::string::npos){
      size_t end=pos+bundle.size();
      if((pos==0||s[pos-1]=='/'||s[pos-1]=='\\')&&(end==s.size()||s[end]=='<'||s[end]=='/'||s[end]=='\\'))return true;
      pos=s.find(bundle,pos+1);
    }
  }
  // Never prefer a user-editable label over a known nonmatching original.
  if(name[0])return false;
  return apiFXGetName&&apiFXGetName(tr,fx,name,sizeof(name))&&channelProcessorName(name,pre);
}
static bool channelEQCandidate(MediaTrack* tr,int fx){return channelProcessorCandidate(tr,fx,false);}
static bool channelPreCandidate(MediaTrack* tr,int fx){return channelProcessorCandidate(tr,fx,true);}
static bool channelSignature(MediaTrack* tr,int fx,bool pre){
  if(!tr||fx<0||!apiFXName||!apiFXNumParams)return false;
  static const char* eq[]={"EQ Enabled","Low Enabled","Low Frequency","Low Gain","Low Q","Low Type",
    "Low Mid Enabled","Low Mid Frequency","Low Mid Gain","Low Mid Q",
    "High Mid Enabled","High Mid Frequency","High Mid Gain","High Mid Q",
    "High Enabled","High Frequency","High Gain","High Q","High Type"};
  static const char* filters[]={"Pre Enabled","Pre Gain","Pre Polarity Invert",
    "Pre High Cut","Pre High Cut Enabled","Pre Low Cut","Pre Low Cut Enabled"};
  const char* const* required=pre?filters:eq;
  const unsigned int size=pre?sizeof(filters)/sizeof(filters[0]):sizeof(eq)/sizeof(eq[0]);
  if(g_renderingPanel){for(unsigned int k=0;k<size;++k)if(renderParam(tr,fx,required[k],false)<0)return false;return true;}
  unsigned int mask=0;
  for(int p=0,n=apiFXNumParams(tr,fx);p<n;++p){
    char name[256]{};if(!apiFXName(tr,fx,p,name,sizeof(name)))continue;
    for(unsigned int k=0;k<size;++k)if(std::strcmp(name,required[k])==0){mask|=1u<<k;break;}
  }
  return mask==((1u<<size)-1u);
}
static bool channelEQSignature(MediaTrack* tr,int fx){return channelSignature(tr,fx,false);}
static bool channelPreSignature(MediaTrack* tr,int fx){return channelSignature(tr,fx,true);}
static int stripConfigInt(MediaTrack* tr,int fx,const std::string& key){
  char b[64]{};if(!apiFXNamedConfig||!apiFXNamedConfig(tr,fx,key.c_str(),b,sizeof(b)))return -1;
  char* end=nullptr;const long n=std::strtol(b,&end,10);
  return end!=b&&!*end&&n>=0&&n<=0x7fffffff?int(n):-1;
}
static int stripContainer(MediaTrack* tr){
  if(!tr||!apiFXCount||!apiFXNamedConfig)return -1;
  int found=-1;
  for(int fx=0,n=apiFXCount(tr);fx<n;++fx){
    char name[256]{};
    if(apiFXNamedConfig(tr,fx,"renamed_name",name,sizeof(name))&&std::strcmp(name,"Evo Dynamics")==0&&stripConfigInt(tr,fx,"container_count")>=0){
      if(found>=0)return -1;found=fx;
    }
  }
  return found;
}
static std::vector<int> stripChildren(MediaTrack* tr,int container){
  std::vector<int> out;if(container<0)return out;
  const int n=stripConfigInt(tr,container,"container_count");if(n<0||n>1024)return out;
  for(int j=0;j<n;++j){int fx=stripConfigInt(tr,container,"container_item."+std::to_string(j));if(fx<0){out.clear();return out;}out.push_back(fx);}
  return out;
}
static std::vector<int> stripAllFX(MediaTrack* tr){
  std::vector<int> out;if(!tr||!apiFXCount)return out;
  for(int j=0,n=apiFXCount(tr);j<n;++j)out.push_back(j);
  const auto children=stripChildren(tr,stripContainer(tr));out.insert(out.end(),children.begin(),children.end());return out;
}
static int stripChildAddress(MediaTrack* tr,int container,int ordinal){
  return 0x2000000+(ordinal+1)*(apiFXCount(tr)+1)+container+1;
}
static int reaConfig(MediaTrack* tr,int fx,const char* key,int band){return stripConfigInt(tr,fx,std::string(key)+std::to_string(band));}
static bool surfaceReaEQ(MediaTrack* tr,int fx){
 if(!tr||fx<0||!apiFXNamedConfig)return false;
 char name[256]{};if(!apiFXNamedConfig(tr,fx,"renamed_name",name,sizeof(name))||std::strcmp(name,"Evo EQ"))return false;
 if(!apiFXNamedConfig(tr,fx,"original_name",name,sizeof(name)))return false;
 std::string low=lowerParam(name);return low.find("reaeq")!=std::string::npos&&reaConfig(tr,fx,"BANDTYPE",5)>=0;
}
static double reaVirtualRead(MediaTrack* tr,int fx,int p){
 if(p>=reaEnableBase&&p<reaEnableBase+6)return reaConfig(tr,fx,"BANDENABLED",p-reaEnableBase)>0?1.:0.;
 if(p>=reaTypeBase&&p<reaTypeBase+4){int t=reaActualType(tr,fx,p-reaTypeBase);return t==2?0.:t==1||t==4?.5:1.;}
 if(p==reaPhase)return apiGetVal?apiGetVal(tr,"B_PHASE"):0.;
 if(p==reaGlobal){for(int i=0;i<4;++i)if(reaConfig(tr,fx,"BANDENABLED",i)>0)return 1.;}
 return 0.;
}
static bool reaSurfaceWrite(MediaTrack* tr,int fx,int p,double v){
 if(!surfaceReaEQ(tr,fx))return false;
 if(reaGainParam(p))return apiFXSetNormalized&&apiFXSetNormalized(tr,fx,p,reaGainToNorm(std::round((v*48.-24.)*2.)/2.));
 if(p==reaPhase)return apiSetVal&&apiSetVal(tr,"B_PHASE",v>=.5?1.:0.);
 if(!apiFXSetConfig)return false;
 if(p>=reaEnableBase&&p<reaEnableBase+6)return apiFXSetConfig(tr,fx,("BANDENABLED"+std::to_string(p-reaEnableBase)).c_str(),v>=.5?"1":"0");
 if(p==reaTypeBase||p==reaTypeBase+3){
  const int b=p-reaTypeBase,k=std::clamp((int)std::lround(v*2),0,2);
  // Verified against REAPER 7.86 six-band ReaEQ probe.
  // Named config IDs differ from TrackFX_GetEQParam type IDs.
  // Surface order remains Bell, Shelf, Pass.
  const int codes[2][3]={{8,0,4},{8,1,3}};
  return apiFXSetConfig(tr,fx,("BANDTYPE"+std::to_string(b)).c_str(),std::to_string(codes[b==3?1:0][k]).c_str());
 }

 return false;
}
static int scanStandaloneChannelEQ(MediaTrack* tr){
  if(!tr||!apiFXCount)return -1;
  int found=-1;
  for(int fx=0,n=apiFXCount(tr);fx<n;++fx)if(surfaceReaEQ(tr,fx)){
    if(found>=0)return -1;
    found=fx;
  }
  return found;
}
static int scanStandaloneChannelPre(MediaTrack* tr){
  if(!tr||!apiFXCount)return -1;
  for(int fx=0,n=apiFXCount(tr);fx<n;++fx)
    if(channelPreCandidate(tr,fx)&&channelPreSignature(tr,fx))return fx;
  return -1;
}
static int scanChannelEQFX(MediaTrack* tr){return scanStandaloneChannelEQ(tr);}
static int channelEQFX(MediaTrack* tr){
  if(!g_renderingPanel)return scanChannelEQFX(tr);
  auto it=g_renderEQFX.find(tr);if(it!=g_renderEQFX.end())return it->second;
  return g_renderEQFX.emplace(tr,scanChannelEQFX(tr)).first->second;
}
static int scanChannelPreFX(MediaTrack* tr){return scanStandaloneChannelEQ(tr);}
static int channelPreFX(MediaTrack* tr){
  if(!g_renderingPanel)return scanChannelPreFX(tr);
  auto it=g_renderPreFX.find(tr);if(it!=g_renderPreFX.end())return it->second;
  return g_renderPreFX.emplace(tr,scanChannelPreFX(tr)).first->second;
}
static int preParam(MediaTrack* tr,int fx,const char* name){
  if(name&&!std::strcmp(name,"Pre Gain")&&isNuageTrim(tr,fx))return 0;
  if(name&&surfaceReaEQ(tr,fx)){
   if(!std::strcmp(name,"Pre Low Cut"))return 12;
   if(!std::strcmp(name,"Pre High Cut"))return 15;
   if(!std::strcmp(name,"Pre Low Cut Enabled"))return reaEnableBase+4;
   if(!std::strcmp(name,"Pre High Cut Enabled"))return reaEnableBase+5;
   if(!std::strcmp(name,"Pre Polarity Invert"))return reaPhase;
   if(!std::strcmp(name,"EQ Enabled"))return reaGlobal;
   const char* bands[]={"Low","Low Mid","High Mid","High"};
   for(int b=0;b<4;++b){std::string prefix=std::string(bands[b])+" ";if(std::string(name).rfind(prefix,0)!=0)continue;std::string k=std::string(name).substr(prefix.size());if(k=="Frequency")return b*3;if(k=="Gain")return b*3+1;if(k=="Q")return b*3+2;if(k=="Enabled")return reaEnableBase+b;if(k=="Type"&&(b==0||b==3))return reaTypeBase+b;}
   return -1;
  }
  return name?renderParam(tr,fx,name,false):-1;
}
// Multi-channel EQ: one page per band, with no Q/type or global bypass
// assignments. Focus mode retains its independent parameter navigation.
static const char* nuageEQNames[]={"Low","Low Mid","High Mid","High"};
static const char* nuageEQShort[]={"LOW","LOW MID","HIGH MID","HIGH"};
static int nuageEQParam(MediaTrack* tr,int fx,int band,const char* suffix){
  if(band<0||band>=4)return -1;
  const std::string name=std::string(nuageEQNames[band])+" "+suffix;
  return preParam(tr,fx,name.c_str());
}
// N8 UserPreferences.xml: mixer-racks.eq (ARGB -14447581).
static COLORREF nuageEQColor(){return rgb(35,140,35);}
static Param nuageEQRead(MediaTrack* tr,int fx,int band,bool freq){
  const std::string title=std::string(nuageEQShort[band])+(freq?" FREQ":" GAIN");
  const int p=nuageEQParam(tr,fx,band,freq?"Frequency":"Gain");
  if(p<0||!apiFXNormalized)return {title,"--",0.0};
  const double v=clamp01(apiFXNormalized(tr,fx,p));
  if(surfaceReaEQ(tr,fx)&&!freq){if(reaActualType(tr,fx,band)==0||reaActualType(tr,fx,band)==5)return {title,"--",.5};char b[80]{};apiFXFormatted(tr,fx,p,b,sizeof(b));return {title,b,v};}
  char value[80]{};
  if(apiFXParam){
    double lo=0,hi=0;const double raw=apiFXParam(tr,fx,p,&lo,&hi);
    if(freq&&hi>1000){
      if(raw>=1000)std::snprintf(value,sizeof(value),"%.2f kHz",raw/1000);
      else std::snprintf(value,sizeof(value),"%.1f Hz",raw);
    }else if(!freq&&hi>1)std::snprintf(value,sizeof(value),"%+.1f dB",raw);
  }
  if(!value[0]&&apiFXFormatted)apiFXFormatted(tr,fx,p,value,sizeof(value));
  return {title,value[0]?value:"--",v};
}
static bool nuageEQBandOn(MediaTrack* tr,int fx,int band){
  const int p=nuageEQParam(tr,fx,band,"Enabled");
  return p>=0&&apiFXNormalized&&apiFXNormalized(tr,fx,p)>=.5;
}
static bool nuageEQGlobalOn(MediaTrack* tr,int fx){
  return surfaceReaEQ(tr,fx)&&apiFXGetEnabled&&apiFXGetEnabled(tr,fx);
}
static Param getInlineEQ(MediaTrack* tr,int unit,int strip){
  const int fx=channelEQFX(tr),band=inlineEQBand(),field=inlineEQField(unit,strip);
  if(field==0||field==1)return nuageEQRead(tr,fx,band,field==1);
  const std::string title=std::string(nuageEQShort[band])+" Q";
  return inlinePanParam(tr,fx,nuageEQParam(tr,fx,band,"Q"),title.c_str());
}
static bool qFXWrite(MediaTrack* tr,int fx,int p,double value,bool absolute=false,const StripXML::Parameter* response=nullptr,int ticks=0,bool fine=false);
static void changeInlineEQ(MediaTrack* tr,int unit,int strip,int ticks){
  const int fx=channelEQFX(tr),band=inlineEQBand(),field=inlineEQField(unit,strip);
  const int p=nuageEQParam(tr,fx,band,eqFieldSuffix(field));
  if(p<0||!apiFXNormalized||!apiFXSetNormalized)return;
  if(field==0&&surfaceReaEQ(tr,fx)&&(reaActualType(tr,fx,band)==0||reaActualType(tr,fx,band)==5))return;
  const double v=clamp01(apiFXNormalized(tr,fx,p));
  qFXWrite(tr,fx,p,clamp01(v+ticks*(field==0?0.5/48.0:.005)));
}
static void qFXEnable(MediaTrack*,int,bool);
static void pressEvoEQ(MediaTrack* tr,int fx,int band,bool second){
  if(!surfaceReaEQ(tr,fx))return;
  if(!second){const int p=nuageEQParam(tr,fx,band,"Enabled");if(p>=0)qFXWrite(tr,fx,p,nuageEQBandOn(tr,fx,band)?0.:1.,true);}
  else if(band==0&&apiFXGetEnabled)qFXEnable(tr,fx,!apiFXGetEnabled(tr,fx));
}
static void pressInlineEQ(MediaTrack* tr,int,int){pressEvoEQ(tr,channelEQFX(tr),inlineEQBand(),isAltHeld());}
static void cycleEvoEQType(MediaTrack* tr,int fx,int band){
  if(!surfaceReaEQ(tr,fx)||!apiFXSetConfig)return;
  // Native ReaEQ config codes: low shelf, bell, notch, high shelf.
  const int codes[]={0,8,6,1};
  const int actual=reaConfig(tr,fx,"BANDTYPE",band);
  int index=-1;for(int i=0;i<4;++i)if(codes[i]==actual)index=i;
  const auto key="BANDTYPE"+std::to_string(band),value=std::to_string(codes[(index+1)%4]);
  apiFXSetConfig(tr,fx,key.c_str(),value.c_str());
}
static Param preRead(MediaTrack* tr,int fx,int index){
  if(index==4&&apiFXNormalized){
    const int trim=trimFX(tr);if(trim>=0)return trimRead(tr,trim,"GAIN");
  }
  const auto& spec=preSpecs[index];
  const int p=preParam(tr,fx,spec.name);
  if(p<0&&fx>=0&&(index==2||index==3)&&(surfaceReaEQ(tr,fx)||preParam(tr,fx,"Pre Enabled")>=0))return {spec.title,"12 dB/Oct",0.};
  if(p<0||!apiFXNormalized)return {spec.title,"--",0.0};
  const double v=clamp01(apiFXNormalized(tr,fx,p));
  if(index==5)return {spec.title,v>=0.5?"180 deg":"0 deg",v};
  char text[64]{};
  if(index==2||index==3){
    const int slopes[]={6,12,24,36,48};
    std::snprintf(text,sizeof(text),"%d dB/Oct",slopes[std::clamp((int)std::lround(v*4),0,4)]);
  }else if(apiFXParam){
    double lo=0,hi=0;const double raw=apiFXParam(tr,fx,p,&lo,&hi);
    // VST3 may expose normalized raw values; prefer formatted text unless
    // the raw range is genuinely in physical units.
    if(index<2&&hi>1000){
      if(raw>=1000)std::snprintf(text,sizeof(text),"%.2f kHz",raw/1000);
      else std::snprintf(text,sizeof(text),"%.1f Hz",raw);
    }else if(index==4&&hi>1)std::snprintf(text,sizeof(text),"%+.1f dB",raw);
  }
  if(!text[0]&&apiFXFormatted)apiFXFormatted(tr,fx,p,text,sizeof(text));
  return {spec.title,text[0]?text:"--",v};
}
static bool preActive(MediaTrack* tr,int fx,int index){
  if(index==4){
    const int trim=trimFX(tr);if(trim>=0)return !apiFXGetEnabled||apiFXGetEnabled(tr,trim);
    if(preParam(tr,fx,"Pre Gain")<0)return false;
  }
  if(fx<0||!apiFXNormalized)return false;
  const int global=preParam(tr,fx,"Pre Enabled");
  if(global>=0&&apiFXNormalized(tr,fx,global)<.5)return false;
  const int p=preParam(tr,fx,preSpecs[index].press);
  return index==4|| (p>=0&&apiFXNormalized(tr,fx,p)>=.5);
}
static int evoFilterParam(MediaTrack* tr,int fx,int page){
  if(!surfaceReaEQ(tr,fx))return -1;
  if(page<2)return (page+4)*3;
  for(const char* n:{"Output Gain","EQ Output Gain","Gain"}){int p=renderParam(tr,fx,n,true);if(p>=18)return p;}
  return -1;
}
static const char* evoFilterTitle(int page){return page==0?"LOW CUT":page==1?"HIGH CUT":"EQ OUTPUT";}
static Param getInlineFilter(MediaTrack* tr){int fx=channelEQFX(tr);return inlinePanParam(tr,fx,evoFilterParam(tr,fx,g_prePage),evoFilterTitle(g_prePage));}
static void changeInlinePre(MediaTrack* tr,int ticks){
  int fx=channelEQFX(tr),p=evoFilterParam(tr,fx,g_prePage);
  if(p>=0&&apiFXNormalized)qFXWrite(tr,fx,p,clamp01(apiFXNormalized(tr,fx,p)+ticks*.005));
}
static void pressInlineFilter(MediaTrack* tr){
  int fx=channelEQFX(tr);if(!surfaceReaEQ(tr,fx))return;
  if(g_prePage<2){int p=reaEnableBase+4+g_prePage;qFXWrite(tr,fx,p,apiFXNormalized(tr,fx,p)>=.5?0.:1.,true);}
  else if(apiFXGetEnabled)qFXEnable(tr,fx,!apiFXGetEnabled(tr,fx));
}
// MCU SEND (0x29): six inline pages for 12 native REAPER sends.
// Pages 1/2 select Aux 1/2, ALT selects Aux 3/4; repeat for 5..12.
// ALT+SEND assigns pan and pre/post to the same six pages.
// Resolve the same fixed logical slots in Sends and Routing.
static int nuageRouteSend(MediaTrack* tr,int slot);
static int auxSendIndex(){
  return (g_cueMode?6:0)+g_auxPage;
}
static bool auxSendValid(MediaTrack* tr,int index){
  return tr&&apiSendCount&&apiSendValue&&index>=0&&index<apiSendCount(tr,0);
}
// P_DESTTRACK is a MediaTrack* returned by GetSetTrackSendInfo, not
// a floating point send parameter. Never reinterpret a double as a pointer.
static std::string auxDestinationName(MediaTrack* source,int send){
  if(!auxSendValid(source,send))return "UNASSIGNED";
  MediaTrack* destination=apiGetSetSendInfo?
    reinterpret_cast<MediaTrack*>(apiGetSetSendInfo(source,0,send,"P_DESTTRACK",nullptr)):
    nullptr;
  if(!destination)return "AUX "+std::to_string(send+1);
  if(isSurfaceMaster(destination))return "MASTER";
  char name[256]{};
  if(apiGetTrackName&&apiGetTrackName(destination,name,sizeof(name))&&name[0])
    return std::string(name);
  return "TRACK "+std::to_string(send+1);
}
static int sendUIIndex(MediaTrack* tr,int send){
 return apiSendCount(tr,1)+send;
}
static double auxValue(MediaTrack* tr,int index,const char* key,double fallback){
 if(!auxSendValid(tr,index))return fallback;
 const int ui=sendUIIndex(tr,index);
 if(apiSendUIRead&&(!strcmp(key,"D_VOL")||!strcmp(key,"D_PAN"))){
  double vol=0.,pan=0.;
  if(apiSendUIRead(tr,ui,&vol,&pan))return !strcmp(key,"D_VOL")?vol:pan;
 }
 if(apiSendUIMute&&!strcmp(key,"B_MUTE")){bool mute=false;if(apiSendUIMute(tr,ui,&mute))return mute?1.:0.;}
 return apiSendValue(tr,0,index,key);
}
static MediaTrack* nuageSendDest(MediaTrack* tr,int send);
struct QSendPeer{MediaTrack* track;int send;double before;};
static std::vector<QSendPeer> qSendPeers(MediaTrack* tr,int logical,int send,const char* key){
  std::vector<QSendPeer> out;
  if(!qLinkActive(tr))return out;
  auto* dest=nuageSendDest(tr,send);
  if(!routeValid(dest))return out;
  for(auto* t:qStructuralTargets(tr)){
    if(!routeValid(t))continue;
    const int s=nuageRouteSend(t,logical);
    if(auxSendValid(t,s)&&nuageSendDest(t,s)==dest)out.push_back({t,s,auxValue(t,s,key,0.)});
  }
  return out;
}
static bool editSendUI(MediaTrack* tr,int logical,int send,bool pan,double value,bool absolute=false){
 if(!auxSendValid(tr,send))return false;
 auto setter=pan?apiSendUIPan:apiSendUIVol;
 if(!setter)return false;
 const char* key=pan?"D_PAN":"D_VOL";
 const double before=auxValue(tr,send,key,0.);
 const auto peers=qSendPeers(tr,logical,send,key);
 // Preserve the automation-aware setter for both source and targets.
 if(!setter(tr,sendUIIndex(tr,send),value,-1))return false;
 auto db=[](double v){return v<=0.?-90.:std::clamp(20.*std::log10(v),-90.,12.);};
 for(const auto& x:peers){
   double next=value;
   if(!g_qAbs&&!absolute){
     if(pan)next=std::clamp(x.before+value-before,-1.,1.);
     else{const double d=std::clamp(db(x.before)+db(value)-db(before),-90.,12.);
       next=d<=-90.?0.:std::pow(10.,d/20.);}
   }
   if(std::abs(auxValue(x.track,x.send,key,0.)-next)>1e-9)
     setter(x.track,sendUIIndex(x.track,x.send),next,-1);
 }
 return true;
}
static std::string auxLevelText(MediaTrack* tr,int send){
  if(!auxSendValid(tr,send))return "-- dB";
  const double volume=std::max(0.0,auxValue(tr,send,"D_VOL",0.));
  if(volume<=0.0)return "-inf dB";
  char text[32]{};
  std::snprintf(text,sizeof(text),"%+.1f dB",20*std::log10(volume));
  return text;
}

static Param getInlineAux(MediaTrack* tr){
  const int logical=auxSendIndex(),send=nuageRouteSend(tr,logical);
  const std::string title=auxSendValid(tr,send)?auxDestinationName(tr,send):"AUX "+std::to_string(logical+1);
  if(!auxSendValid(tr,send))return {title,"--",0.5};
  const bool pan=isAltHeld();
  if(pan){
    const double v=std::clamp(auxValue(tr,send,"D_PAN",0.),-1.0,1.0);
    char buffer[32]{};
    std::snprintf(buffer,sizeof(buffer),"%s%.0f",
      v<0?"L":v>0?"R":"C",std::abs(v)*100.0);
    return {title+" PAN",buffer,(v+1.)*0.5};
  }
  const double volume=std::max(0.0,auxValue(tr,send,"D_VOL",1.0));
  char buffer[32]{};
  if(volume<=0)std::snprintf(buffer,sizeof(buffer),"-inf");
  else std::snprintf(buffer,sizeof(buffer),"%+.1f",20*std::log10(volume));
  // 0 dB near three quarters of the knob travel; encoder works in dB.
  const double db=volume<=0?-90.0:20*std::log10(volume);
  return {title+" LVL",buffer,
          std::clamp((db+90.0)/102.0,0.0,1.0)};
}
static void changeAuxEncoder(MediaTrack* tr,int ticks){
  const int send=nuageRouteSend(tr,auxSendIndex());
  if(!ticks||!auxSendValid(tr,send)||!apiSetSendValue)return;
  if(isAltHeld()){
    const double pan=auxValue(tr,send,"D_PAN",0.);
    editSendUI(tr,auxSendIndex(),send,true,std::clamp(pan+ticks*0.02,-1.0,1.0));
  }else{
    const double vol=std::max(0.0,auxValue(tr,send,"D_VOL",1.0));
    const double db=vol<=0?-90.0:20.0*std::log10(vol);
    const double next=std::clamp(db+ticks*0.5,-90.0,12.0);
    editSendUI(tr,auxSendIndex(),send,false,
      next<=-90.0?0.0:std::pow(10.0,next/20.0));
  }
}
static Param sendRead(MediaTrack* tr,int logical,bool pan){
  const int send=nuageRouteSend(tr,logical);
  if(!auxSendValid(tr,send))return {"","--",0.0};
  if(pan){
    const double v=std::clamp(auxValue(tr,send,"D_PAN",0.),-1.,1.);
    char buf[32]{};std::snprintf(buf,sizeof(buf),"%s%.0f",v<0?"L":v>0?"R":"C",std::abs(v)*100);
    return {"PAN",buf,(v+1)*.5};
  }
  const double vol=std::max(0.,auxValue(tr,send,"D_VOL",0.));
  const double db=vol<=0?-90.:20*std::log10(vol);
  return {"LEVEL",auxLevelText(tr,send),clamp01((db+90)/102.)};
}
static void sendSetNormalized(MediaTrack* tr,int logical,bool pan,double v){
  const int send=nuageRouteSend(tr,logical);
  if(!auxSendValid(tr,send)||!apiSetSendValue)return;
  v=clamp01(v);
  editSendUI(tr,logical,send,pan,pan?v*2-1:v<=0?0.:std::pow(10.,(-90+102*v)/20.));
}
static void toggleSendPre(MediaTrack* tr,int logical){
  const int send=nuageRouteSend(tr,logical);
  if(!auxSendValid(tr,send)||!apiSetSendValue)return;
  if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(nullptr);
  const auto peers=qSendPeers(tr,logical,send,"I_SENDMODE");
  const double next=auxValue(tr,send,"I_SENDMODE",0)==0?2:0;
  if(apiSetSendValue(tr,0,send,"I_SENDMODE",next))
    for(const auto& x:peers)if(auxValue(x.track,x.send,"I_SENDMODE",0)!=next)
      apiSetSendValue(x.track,0,x.send,"I_SENDMODE",next);
  if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(nullptr,"ReaNuage send mode",-1);
  redrawNuageRacks();
}
struct StripSpec {const char* title;const char* enabled;const char* names[2];const char* labels[2];const char* units[2];double lo[2],hi[2],skew[2];const char* meter;};
static const StripSpec stripSpecs[]={
 {"GATE","Noise Gate Enabled",{"GATE Threshold","GATE Release"},{"THR","REL"},{"dB","ms"},{-80,5},{0,2000},{1,.4},"Gate Gain Reduction"},
 {"COMP","Standard Comp Enabled",{"COMP Threshold","COMP Ratio"},{"THR","RATIO"},{"dB",":1"},{-60,1},{0,20},{1,.5},"Comp Gain Reduction"},
 {"TOOLS","De-Esser Enabled",{"TOOLS Threshold","TOOLS Range"},{"THR","RANGE"},{"dB","dB"},{-60,0},{0,24},{1,1},"De-Esser Gain Reduction"},
 {"SAT","Tube Saturation Enabled",{"SAT Drive","SAT Output"},{"DRIVE","OUT"},{"dB","dB"},{0,-24},{30,12},{1,1},nullptr},
 {"LIMIT","TP Brickwall Enabled",{"LIMIT Input","LIMIT Ceiling"},{"IN","CEIL"},{"dB","dBTP"},{-12,-12},{24,0},{1,1},"Limiter Gain Reduction"}
};
static COLORREF stripColor(){return rgb(191,95,47);}
// Use the N8 pre-send blue for all ordinary sends; keep cue colours distinct.
static COLORREF sendColor(bool cue,bool pre){return cue?(pre?rgb(47,191,95):rgb(47,191,167)):rgb(47,119,191);}
#include "strip_runtime.h"
// UI-thread-only gain reduction bindings and shared samples. No FX chain
// enumeration or XML parameter-name/identifier verification on fast ticks
// unless the project changes. Cache indices, never pointers into XML maps.
enum GRSource {GRNone,GRNamed,GRRaw,GRLegacy};
struct GRBinding {
  GRSource source=GRNone;int fx=-1,param=-1,enable=-1;std::string key;
  ULONGLONG sampled=0;double db=-1.;bool bypass=false;
};
struct GRTrackCache {
  int state=-2;ULONGLONG bound=0;std::array<GRBinding,5> modules{};
  std::array<bool,5> resolved{};
};
static std::map<MediaTrack*,GRTrackCache> g_grCache;
static ReaProject* g_grProject=nullptr;
static void clearGRCache(){g_grCache.clear();g_grProject=nullptr;}
static double meterGR(MediaTrack* tr,int role){
  if(!tr||role<0||role>=5)return -1.;
  auto* project=wheelProject();
  if(project!=g_grProject){clearGRCache();g_grProject=project;}
  if(g_grCache.size()>=128&&g_grCache.find(tr)==g_grCache.end())g_grCache.clear();
  const int state=apiProjectChangeCount?apiProjectChangeCount(project):-1;
  const auto now=GetTickCount64();
  auto& track=g_grCache[tr];
  if(track.state!=state||!track.bound||(state<0&&now-track.bound>=250)){
    track=GRTrackCache{};track.state=state;track.bound=now;
  }
  auto& b=track.modules[role];
  if(!track.resolved[role]){
    track.resolved[role]=true;++g_meterPerf.grBinds;
    const auto c=stripResolved(tr);b.fx=c.fx[role]>=0?c.fx[role]:c.legacy;
    if(b.fx>=0){
      const int i=c.model[role];
      if(i>=0&&i<(int)g_stripModels.size()){
        const auto& m=g_stripModels[i];
        if(m.meter=="host_named_config"&&apiFXNamedConfig){b.source=GRNamed;b.key=m.meterKey;}
        else if(m.meter=="parameter"&&fxNativeRaw){
          b.param=stripFindParam(tr,b.fx,m.meterIdent,m.meterName);
          if(b.param>=0)b.source=GRRaw;
        }
      }else{
        b.param=preParam(tr,b.fx,stripSpecs[role].meter);
        b.enable=preParam(tr,b.fx,stripSpecs[role].enabled);
        if(b.param>=0&&apiFXNormalized)b.source=GRLegacy;
      }
    }
  }
  if(b.source==GRNone)return -1.;
  if(b.sampled&&now-b.sampled<=8){++g_meterPerf.grCacheHits;return b.db;}
  const int play=apiPlayState?apiPlayState():0;
  // Do not throttle a live processor during playback, even at zero GR.
  // While stopped, still probe idle/bypassed processors for live monitoring.
  if(b.sampled&&now-b.sampled<48&&(b.bypass||(!(play&5)&&b.db<=0.))){
    ++g_meterPerf.grIdleSkips;return b.db;
  }
  b.sampled=now;b.bypass=apiFXGetEnabled&&!apiFXGetEnabled(tr,b.fx);
  if((b.fx&0x2000000)&&apiFXGetEnabled){const int container=stripResolved(tr).container;if(container>=0&&!apiFXGetEnabled(tr,container))b.bypass=true;}
  if(b.source==GRLegacy&&b.enable>=0&&apiFXNormalized)b.bypass|=apiFXNormalized(tr,b.fx,b.enable)<.5;
  if(b.bypass){b.db=0.;++g_meterPerf.grIdleSkips;return b.db;}
  double db=-1.;++g_meterPerf.grQueries;
  if(b.source==GRNamed){
    char buf[128]{};if(apiFXNamedConfig(tr,b.fx,b.key.c_str(),buf,sizeof(buf))){
      char* end=nullptr;const double v=std::strtod(buf,&end);if(end!=buf&&std::isfinite(v))db=std::abs(v);
    }
  }else if(b.source==GRRaw){
    double lo=0,hi=0;const double v=fxNativeRaw(tr,b.fx,b.param,&lo,&hi);if(std::isfinite(v))db=std::abs(v);
  }else if(b.source==GRLegacy)db=clamp01(apiFXNormalized(tr,b.fx,b.param))*(role==0?80.:24.);
  b.db=db;return db;
}
static bool stripOn(MediaTrack* tr,int fx,int page){
  fx=stripModuleFX(tr,page);if(stripModel(tr,page))return fx>=0&&apiFXGetEnabled&&apiFXGetEnabled(tr,fx);
  int p=preParam(tr,fx,stripSpecs[page].enabled);
  return p>=0&&apiFXNormalized&&apiFXNormalized(tr,fx,p)>=.5;
}
static Param stripRead(MediaTrack* tr,int fx,int page,bool alt){
  fx=stripModuleFX(tr,page);
  if(auto m=stripModel(tr,page)){const auto* p=m->param(m->in[alt?1:0]);return stripMappedRead(tr,fx,p);}
  const auto& sp=stripSpecs[page];const int k=alt?1:0;
  const int p=preParam(tr,fx,sp.names[k]);
  const std::string title=std::string(sp.title)+" "+sp.labels[k];
  if(p<0||!apiFXNormalized)return {title,"--",0};
  const double n=clamp01(apiFXNormalized(tr,fx,p));
  const double v=sp.lo[k]+(sp.hi[k]-sp.lo[k])*std::pow(n,1./sp.skew[k]);
  char b[48]{};std::snprintf(b,sizeof(b),k==1&&page==1?"%.1f%s":"%.1f %s",v,sp.units[k]);
  return {title,b,n};
}
// Names exported by both Channel Strip VST3 variants. Older builds
// have no corresponding parameter; never guess an index.
static const char* compAutoName(bool makeup){return makeup?"Comp Auto Makeup":"Comp Auto Release";}
static int compAutoParam(MediaTrack* tr,int fx,bool makeup){if(auto m=stripModel(tr,1)){for(auto& p:m->params)if(p.second.name==(makeup?"Auto Make Up Gain":"Auto Release"))return stripParam(tr,fx,&p.second);return -1;}return preParam(tr,fx,compAutoName(makeup));}
static bool compAutoOn(MediaTrack* tr,int fx,bool makeup){
  const int p=compAutoParam(tr,fx,makeup);return p>=0&&apiFXNormalized&&apiFXNormalized(tr,fx,p)>=.5;
}
static void toggleCompAuto(MediaTrack* tr,int fx,bool makeup){
  const int p=compAutoParam(tr,fx,makeup);
  if(p>=0&&apiFXNormalized&&apiFXSetNormalized)qFXWrite(tr,fx,p,compAutoOn(tr,fx,makeup)?0.:1.,true);
}
// EVO Comp, Lim and Exp strip XML: four encoders each, flattened into
// twelve inline pages. Unmatched native capabilities remain unavailable.
static const StripXML::Parameter* evoDynProfile(MediaTrack* tr,int role,int index,bool alt){
  const auto* m=stripModel(tr,role);
  if(!m||index<0||index>=4)return nullptr;
  static const char* comp[2][4]={{"0:_Threshold","1:_Ratio","2:_Attack","3:_Release"},{"11:_Wet",nullptr,"14:_Knee","13:_RMS_size"}};
  static const char* lim[2][4]={{"0:_Threshold","2:_Release",nullptr,nullptr},{"1:_Ceiling",nullptr,nullptr,nullptr}};
  static const char* gate[2][4]={{"0:_Threshold","9:_Dry","1:_Attack","2:_Release"},{"10:_Wet",nullptr,"4:_Hold",nullptr}};
  const char* id=role==1?comp[alt][index]:role==4?lim[alt][index]:gate[alt][index];
  return id?m->param(id):nullptr;
}
static Param getInlineStrip(MediaTrack* tr){
  const int role=evoDynRole(g_evoDynFamily),fx=stripModuleFX(tr,role);
  const auto* p=evoDynProfile(tr,role,g_evoDynPage,isAltHeld());
  if(!p)return {stripSpecs[role].title,"--",0.};
  return stripMappedRead(tr,fx,p);
}
static void changeInlineStrip(MediaTrack* tr,int ticks){
  const int role=evoDynRole(g_evoDynFamily),fx=stripModuleFX(tr,role);
  const auto* profile=evoDynProfile(tr,role,g_evoDynPage,isAltHeld());
  const int p=stripParam(tr,fx,profile);
  if(p>=0&&apiFXNormalized&&apiFXSetNormalized)
    qFXWrite(tr,fx,p,stripStep(apiFXNormalized(tr,fx,p),ticks,profile),false,profile,ticks,isShiftHeld());
}
static int evoDetectorParam(MediaTrack* tr,int fx){
  for(const char* n:{"Detector input","Detector Input","SignIn"}){int p=renderParam(tr,fx,n,true);if(p>=0)return p;}return -1;
}
static void toggleEvoDetector(MediaTrack* tr,int role){
  int fx=stripModuleFX(tr,role),p=evoDetectorParam(tr,fx);
  if(p>=0&&apiFXNormalized)qFXWrite(tr,fx,p,apiFXNormalized(tr,fx,p)<.5?1.:0.,true);
}
static void toggleStrip(MediaTrack* tr,int page){
  const int fx=stripModuleFX(tr,page);if(stripModel(tr,page)){if(apiFXGetEnabled)qFXEnable(tr,fx,!apiFXGetEnabled(tr,fx));return;}
  const int p=preParam(tr,fx,stripSpecs[page].enabled);
  if(p>=0&&apiFXNormalized&&apiFXSetNormalized)qFXWrite(tr,fx,p,stripOn(tr,fx,page)?0.:1.,true);
}
// Nuage v0.1: theme-driven GDI renderer, no external artwork.
static COLORREF themeColor(const char* key,COLORREF fallback){
  int c=apiThemeColor?apiThemeColor(key,0):-1;
  return c<0?fallback:(COLORREF)(c&0xffffff);
}
static COLORREF shade(COLORREF c,int d){
  return rgb(std::clamp((int)GetRValue(c)+d,0,255),std::clamp((int)GetGValue(c)+d,0,255),std::clamp((int)GetBValue(c)+d,0,255));
}
// Theme-derived surfaces; bounded band count keeps full-frame GDI work low.
static COLORREF mixColor(COLORREF a,COLORREF b,double t){
  return rgb((int)std::lround(GetRValue(a)*(1-t)+GetRValue(b)*t),
             (int)std::lround(GetGValue(a)*(1-t)+GetGValue(b)*t),
             (int)std::lround(GetBValue(a)*(1-t)+GetBValue(b)*t));
}
static void nuageGradient(HDC dc,int x,int y,int w,int h,COLORREF a,COLORREF b){
  if(w<=0||h<=0)return;
  const int n=std::min(12,h);
  for(int j=0;j<n;++j){const int t=j*h/n,bt=(j+1)*h/n;rect(dc,x,y+t,w,bt-t,mixColor(a,b,n>1?j/double(n-1):0.));}
}
static void nuageFrame(HDC dc,int x,int y,int w,int h,COLORREF edge){
  if(w<2||h<2)return;
  line(dc,x,y,x+w-1,y,edge);line(dc,x,y,x,y+h-1,edge);
  line(dc,x+w-1,y,x+w-1,y+h-1,edge);line(dc,x,y+h-1,x+w,y+h-1,edge);
}
static COLORREF nuageHeader(COLORREF base){
  // The track-name fallback is a useful theme-derived cool console tint.
  const COLORREF themeInk=themeColor("col_main_text2",rgb(174,190,202));
  const COLORREF tint=themeColor("col_tr1_bg",base);
  // The main-window text key can be dark even with a dark mixer theme.
  const COLORREF ink=mixColor(themeInk,contrastInk(base),.70);
  return mixColor(mixColor(base,tint,.30),ink,.63);
}
// Shared Nuage-style bevels, derived from the active theme rather than art.
static void consoleBevel(HDC dc,int x,int y,int w,int h,COLORREF base){
  if(w<4||h<4)return;
  nuageFrame(dc,x,y,w,h,shade(base,-23));
  line(dc,x+1,y+1,x+w-2,y+1,shade(base,18));
  line(dc,x+1,y+1,x+1,y+h-2,shade(base,9));
  line(dc,x+1,y+h-2,x+w-2,y+h-2,shade(base,-32));
}
static void consoleRackHeader(HDC dc,int x,int y,int w,int h,COLORREF head,bool active){
  if(w<4||h<4)return;
  // Matte rack labels: a quiet fill and a single understated divider.
  const COLORREF face=shade(head,active?8:-3);
  rect(dc,x,y,w,h,face);
  line(dc,x,y+h-1,x+w,y+h-1,shade(face,-17));
}
static void consoleOutline(HDC dc,int x,int y,int w,int h,COLORREF color,int radius=5){
  if(w<4||h<4)return;
  if(g_gpuPaintPanel>=0){if(g_gpuRecording)g_gpu[g_gpuPaintPanel].addRound(x,y,w,h,radius*.5f,color);return;}
  auto pen=SelectObject(dc,cachedPen(color,1));
  auto brush=SelectObject(dc,GetStockObject(NULL_BRUSH));
  RoundRect(dc,x,y,x+w,y+h,radius,radius);
  SelectObject(dc,brush);SelectObject(dc,pen);
}
static void consoleSlot(HDC dc,int x,int y,int w,int h,COLORREF bg,COLORREF edge,int radius=3){
  if(w<3||h<3)return;
  if(g_gpuPaintPanel>=0){if(g_gpuRecording)g_gpu[g_gpuPaintPanel].addRound(x,y,w,h,radius*.5f,edge,bg,true);return;}
  auto pen=SelectObject(dc,cachedPen(edge,1));
  auto brush=SelectObject(dc,cachedBrush(bg));
  RoundRect(dc,x,y,x+w,y+h,radius,radius);
  SelectObject(dc,brush);SelectObject(dc,pen);
}
// The section surround is a single bank-wide frame, not eight boxes.
static void consoleSectionFrame(HDC dc,int width,int top,int bottom,COLORREF base,COLORREF header,int radius){
  const int h=bottom-top;
  if(width<12||h<8)return;
  const COLORREF outline=mixColor(base,header,.36);
  consoleOutline(dc,1,top+1,width-2,h-2,outline,radius);
}
static COLORREF stripModuleColor(int slot){
  return slot==0?rgb(48,128,75):slot==1||slot==2?rgb(49,116,151):rgb(142,58,65);
}
// Rack palette is deliberately independent of the fixed Nuage encoder palette.
enum RackTint {TintSendPre,TintSendPost,TintInput,TintDirect,TintFilter,TintGain,TintInsert,TintEQ,TintGate,TintComp,TintTools,TintSat,TintLimit,TintCuePre,TintCuePost,TintVCA,TintMeterTop,TintMeterMid,TintMeterBottom,TintMeterClip,TintCount};
struct RackTintSpec {const char* key;COLORREF fallback;};
static const RackTintSpec rackTintSpecs[TintCount]={
  {"col_env7",rgb(47,119,191)},{"col_env9",rgb(47,119,191)},
  {"col_env11",rgb(133,171,191)},{"col_env12",rgb(31,52,63)},
  {"col_env13",rgb(47,191,47)},{"env_trim_vol",rgb(133,171,191)},
  {"col_env14",rgb(47,191,191)},{"col_env15",rgb(35,140,35)},
  {"env_item_vol",rgb(48,128,75)},{"env_item_pan",rgb(49,116,151)},
  {"env_item_mute",rgb(49,116,151)},{"env_item_pitch",rgb(142,58,65)},{"env_item_sampleedit",rgb(142,58,65)},
  {"col_env8",rgb(47,191,95)},{"col_env10",rgb(47,191,167)},{"col_env16",rgb(133,171,191)},
  {"col_vutop",rgb(255,119,9)},{"col_vumid",rgb(210,96,5)},{"col_vubot",rgb(166,72,0)},{"col_vuclip",rgb(199,39,27)}
};
static std::array<COLORREF,TintCount> g_rackTint=[](){std::array<COLORREF,TintCount> a{};for(int i=0;i<TintCount;++i)a[i]=rackTintSpecs[i].fallback;return a;}();
static unsigned long long g_rackTintRevision=0;
static COLORREF rackTint(RackTint t){return g_rackTint[t];}
static COLORREF rackSendColor(bool cue,bool pre){return rackTint(cue?(pre?TintCuePre:TintCuePost):(pre?TintSendPre:TintSendPost));}
static COLORREF rackPreColor(int i){return i==5?rgb(226,162,39):rackTint(i==4?TintGain:TintFilter);}
static COLORREF rackStripColor(int i){return rackTint((RackTint)(TintGate+std::clamp(i,0,4)));}
static COLORREF contrastInk(COLORREF c){
  return 299*GetRValue(c)+587*GetGValue(c)+114*GetBValue(c)>145000?rgb(18,22,25):rgb(235,239,242);
}
// ReaSurroundPan's input count is independent of the track output width.
struct NuagePanAxes {int x=-1,y=-1,z=-1;};
struct NuagePanMap {
  MediaTrack* track=nullptr;
  int fx=-1,params=-1,inputs=-1;
  DWORD checked=0;
  std::map<int,NuagePanAxes> axes;
};
static NuagePanMap g_nuagePanMaps[17]; // 16 surface strips + independent Master graph
static int nuagePanInputCount(MediaTrack* tr,int fx){
  char value[64]{};
  if(apiFXNamedConfig&&apiFXNamedConfig(tr,fx,"NUMCHANNELS",value,sizeof(value))){
    char* end=nullptr;
    const long n=std::strtol(value,&end,10);
    if(end!=value&&n>=1&&n<=128)return (int)n;
  }
  int inputs=0,outputs=0;
  if(apiFXIOSize&&apiFXIOSize(tr,fx,&inputs,&outputs)>=0&&inputs>=1&&inputs<=128)
    return inputs;
  return -1; // Fall back to the actual complete input parameter groups.
}
static bool nuageInputAxis(const char* name,int& input,char& axis){
  // Exact match: "in 1 X", "in 2 Y", etc. Never match scene X or
  // accidentally match input 1 against input 10.
  std::string low(name);
  for(char& c:low)c=(char)std::tolower((unsigned char)c);
  const char* p=low.c_str();
  if(low.compare(0,3,"in ")!=0||!std::isdigit((unsigned char)p[3]))return false;
  char* end=nullptr;
  const long n=std::strtol(p+3,&end,10);
  if(n<1||n>128||!end||*end!=' ')return false;
  while(*end==' ')++end;
  if(*end!='x'&&*end!='y'&&*end!='z')return false;
  axis=*end++;
  while(*end==' ')++end;
  if(*end!='\0')return false;
  input=(int)n;
  return true;
}
static NuagePanMap& nuagePanMap(int slot,MediaTrack* tr,int fx){
  NuagePanMap& m=g_nuagePanMaps[slot];
  if(!tr||fx<0||!apiFXNumParams||!apiFXName){m=NuagePanMap{};return m;}
  const int params=apiFXNumParams(tr,fx),inputs=nuagePanInputCount(tr,fx);
  const DWORD now=GetTickCount();
  if(m.track==tr&&m.fx==fx&&m.params==params&&m.inputs==inputs&&now-m.checked<1000)
    return m;
  m=NuagePanMap{};
  m.track=tr;m.fx=fx;m.params=params;m.inputs=inputs;m.checked=now;
  for(int p=0;p<params;++p){
    char name[256]{};
    if(!apiFXName(tr,fx,p,name,sizeof(name)))continue;
    int input=0;char axis=0;
    if(!nuageInputAxis(name,input,axis)||(inputs>0&&input>inputs))continue;
    NuagePanAxes& a=m.axes[input];
    if(axis=='x')a.x=p;
    else if(axis=='y')a.y=p;
    else a.z=p;
  }
  return m;
}
// Nuendo 8 reference colors sampled from the user's panner screenshot.
static COLORREF nuageInputColor(int input,int count){
  const COLORREF left=rgb(217,217,32),right=rgb(197,28,28);
  const COLORREF center=rgb(42,194,208),surround=rgb(20,162,103);
  const COLORREF lfe=rgb(125,125,125);
  if(count==1)return center;
  if(input==1)return left;
  if(input==2)return right;
  // Standard REAPER input ordering: L/R/C/LFE/Ls/Rs/Lrs/Rrs.
  // Assume quad for four inputs and 5.0 for five inputs.
  // These are role-color defaults, not inferred from moving coordinates.
  if(count==4)return surround;
  if(input==3)return center;
  if(count==5)return surround;
  if(input==4)return lfe;
  if(input==5||input==6)return surround;
  // Rear and additional immersive inputs use the reference cyan.
  return center;
}
static void nuagePanDot(HDC dc,int gx,int gy,int side,double nx,double ny,COLORREF ink){
  const int radius=std::max(2,std::min(3,side/20)),inset=radius+1;
  const int range=std::max(0,side-2*inset);
  if(g_gpuPaintPanel>=0){
    g_gpu[g_gpuPaintPanel].addEllipse(float(gx+inset+clamp01(nx)*range)+.5f,float(gy+inset+clamp01(ny)*range)+.5f,float(radius)+.5f,ink);return;
  }
  const int px=gx+inset+(int)std::lround(clamp01(nx)*range);
  const int py=gy+inset+(int)std::lround(clamp01(ny)*range);
  auto ob=SelectObject(dc,cachedBrush(ink));
  auto op=SelectObject(dc,GetStockObject(NULL_PEN));
  Ellipse(dc,px-radius,py-radius,px+radius+1,py+radius+1);
  SelectObject(dc,op);SelectObject(dc,ob);
}
// Nuendo 8 UserPreferences.xml: mixer-racks.routing = 0xff85abbf;
// mixer-racks.directRouting = 0xff1f343f. ARGB -> Windows COLORREF.
static COLORREF nuageInputRouteColor(){return rgb(133,171,191);}
static COLORREF nuageOutputRouteColor(){return rgb(31,52,63);}
static std::string nuageAudioInputName(int channel){
  const char* name=apiInputChannelName?apiInputChannelName(channel):nullptr;
  return name&&name[0]?std::string(name):"Input "+std::to_string(channel+1);
}
static std::string nuageInputRoute(MediaTrack* tr){
  if(!tr||!apiGetVal||isSurfaceMaster(tr))return "No Bus";
  const int in=(int)apiGetVal(tr,"I_RECINPUT");
  if(in<0)return "No Bus";
  if(in&4096){
    const int dev=(in>>5)&63,channel=in&31;
    std::string source=dev==63?"All MIDI inputs":"MIDI "+std::to_string(dev+1);
    char name[256]{};
    if(dev!=63&&apiMIDIInputName&&apiMIDIInputName(dev,name,sizeof(name))&&name[0])source=name;
    return source+(channel?" / Ch "+std::to_string(channel):" / All");
  }
  const int channel=in&1023;
  if(in&2048)return nuageAudioInputName(channel)+" / Multichannel";
  if(in&1024)return nuageAudioInputName(channel)+" / "+nuageAudioInputName(channel+1);
  return nuageAudioInputName(channel);
}
// I_SLOT_HINT is REAPER's native sparse mixer send-slot index.
static std::map<int,int> nuageSendSlots(MediaTrack* tr){
  std::map<int,int> slots;
  if(!tr||!apiSendCount||!apiSendValue)return slots;
  const int n=apiSendCount(tr,0);
  std::vector<int> unhinted;
  const bool sparse=apiSendCount(tr,0x10000001)==0x10000000;
  for(int i=0;i<n;++i){
    const int hint=sparse?(int)apiSendValue(tr,0,i,"I_SLOT_HINT"):-1;
    if(hint>=0&&slots.emplace(hint,i).second)continue;
    unhinted.push_back(i);
  }
  int slot=0;
  for(int i:unhinted){while(slots.count(slot))++slot;slots.emplace(slot++,i);}
  return slots;
}
static int nuageRouteSend(MediaTrack* tr,int slot){
  if(g_renderingPanel){
    auto i=g_renderSendSlots.find(tr);
    if(i==g_renderSendSlots.end())i=g_renderSendSlots.emplace(tr,nuageSendSlots(tr)).first;
    auto it=i->second.find(slot);return it==i->second.end()?-1:it->second;
  }
  auto slots=nuageSendSlots(tr);auto it=slots.find(slot);
  return it==slots.end()?-1:it->second;
}
static std::string nuageOutputRoute(MediaTrack* tr,int slot){
  const int send=nuageRouteSend(tr,slot);
  return auxSendValid(tr,send)?auxDestinationName(tr,send):"No Bus";
}
static MediaTrack* nuageSendDest(MediaTrack* tr,int send){
  return auxSendValid(tr,send)&&apiGetSetSendInfo?
    reinterpret_cast<MediaTrack*>(apiGetSetSendInfo(tr,0,send,"P_DESTTRACK",nullptr)):nullptr;
}
static bool routeValid(MediaTrack* tr){
  return tr&&apiValidatePtr2&&apiValidatePtr2(nullptr,tr,"MediaTrack*");
}
static bool routeWouldLoop(MediaTrack* source,MediaTrack* destination){
  std::vector<MediaTrack*> pending{destination},seen;
  while(!pending.empty()){
    MediaTrack* t=pending.back();pending.pop_back();
    if(t==source)return true;
    if(!routeValid(t)||std::find(seen.begin(),seen.end(),t)!=seen.end())continue;
    seen.push_back(t);
    if(apiGetVal&&apiGetVal(t,"B_MAINSEND")>0.5&&apiGetParentTrack){
      MediaTrack* parent=apiGetParentTrack(t);if(parent)pending.push_back(parent);
    }
    for(int i=0;apiSendCount&&i<apiSendCount(t,0);++i)
      if(MediaTrack* d=nuageSendDest(t,i))pending.push_back(d);
  }
  return false;
}
// VCA rack assigns all three native follow flags when a group is selected.
// Only the previous displayed group is cleared; unrelated groups and lead flags remain untouched.
static const char* vcaFlags[]={"VOLUME_VCA_FOLLOW","SOLO_FOLLOW","MUTE_FOLLOW"};
static const char* vcaLabels[]={"VCA FOLLOW","SOLO FOLLOW","MUTE FOLLOW"};
static unsigned int vcaMask(MediaTrack* tr,int flag,int group){
  if(!tr||flag<0||flag>=3||group<1||group>64)return 0;
  auto fn=group>32?apiGroupHigh:apiGroupLow;
  return fn?fn(tr,vcaFlags[flag],0,0):0;
}
static bool vcaOn(MediaTrack* tr,int flag,int group){
  return group>=1&&group<=64&&(vcaMask(tr,flag,group)&(1u<<((group-1)%32)))!=0;
}
static int vcaGroup(MediaTrack* tr){
  if(!tr||isSurfaceMaster(tr))return 0;
  char b[4096]{};
  if(apiTrackString&&apiTrackString(tr,"P_EXT:ReaNuage_VCA_Group",b,false)&&b[0]){
    const int g=std::atoi(b);return g>=1&&g<=64?g:0;
  }
  // If no UI selection has been saved, show the first existing follower group.
  for(int half=0;half<2;++half){
    auto fn=half?apiGroupHigh:apiGroupLow;
    if(!fn)continue;
    unsigned int mask=0;for(const auto* flag:vcaFlags)mask|=fn(tr,flag,0,0);
    for(int i=0;i<32;++i)if(mask&(1u<<i))return half*32+i+1;
  }
  return 0;
}
static std::string vcaGroupName(int group){
  if(group<1||group>64)return "Select group";
  char b[4096]{};
  const std::string key="TRACK_GROUP_NAME:"+std::to_string(group);
  if(apiProjectString&&apiProjectString(nullptr,key.c_str(),b,false)&&b[0])
    return std::to_string(group)+" "+b;
  return "Group "+std::to_string(group);
}
// One track at a time: remove only its own previous displayed follower
// group, preserving unrelated memberships and all lead flags.
static bool selectVCAGroupOne(MediaTrack* tr,int group){
  if(!routeValid(tr)||isSurfaceMaster(tr)||isControlRoomTrack(tr)||!apiTrackString||group<0||group>64)return false;
  const int previous=vcaGroup(tr);
  auto oldFn=previous>32?apiGroupHigh:apiGroupLow;
  auto newFn=group>32?apiGroupHigh:apiGroupLow;
  if((previous>0&&!oldFn)||(group>0&&!newFn))return false;
  char b[32]{};std::snprintf(b,sizeof(b),"%d",group);
  if(!apiTrackString(tr,"P_EXT:ReaNuage_VCA_Group",b,true))return false;
  if(previous>0&&previous!=group){
    const unsigned int bit=1u<<((previous-1)%32);
    for(const auto* flag:vcaFlags)oldFn(tr,flag,bit,0u);
  }
  if(group>0){
    const unsigned int bit=1u<<((group-1)%32);
    for(const auto* flag:vcaFlags)newFn(tr,flag,bit,bit);
  }
  return true;
}
static void selectVCAGroup(MediaTrack* tr,int group){
  if(!routeValid(tr)||isSurfaceMaster(tr)||isControlRoomTrack(tr)||!apiTrackString||group<0||group>64)return;
  // A group choice is a discrete absolute assignment, even in relative
  // Q-Link mode. Snapshot the project-wide selection before any edit.
  const auto peers=qStructuralTargets(tr);
  const bool undo=apiUndoBegin&&apiUndoEnd;
  if(undo)apiUndoBegin(nullptr);
  if(selectVCAGroupOne(tr,group)){
    for(auto* t:peers)selectVCAGroupOne(t,group);
  }
  if(undo)apiUndoEnd(nullptr,"ReaNuage VCA group assignment",-1);
  redrawNuageRacks();
}
static void toggleVCA(MediaTrack* tr,int flag){
  const int group=vcaGroup(tr);
  if(!routeValid(tr)||flag<0||flag>=3||group<1||group>64)return;
  auto fn=group>32?apiGroupHigh:apiGroupLow;if(!fn)return;
  const unsigned int bit=1u<<((group-1)%32);
  if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(nullptr);
  fn(tr,vcaFlags[flag],bit,vcaOn(tr,flag,group)?0u:bit);
  if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(nullptr,"ReaNuage group follow",-1);
  redrawNuageRacks();
}
static Param getInlineVCA(MediaTrack* tr){
  const int group=vcaGroup(tr);
  if(g_vcaPage==0)return {"VCA GROUP",vcaGroupName(group),0.};
  const bool on=vcaOn(tr,g_vcaPage-1,group);
  return {vcaLabels[g_vcaPage-1],group==0?"--":on?"ON":"OFF",on?1.:0.};
}
// Resolve effective native mixer slots rather than compact chain indices.
static int insertSlot(MediaTrack* tr,int fx){
  if(!tr||fx<0||!apiFXCount||fx>=apiFXCount(tr))return -1;
  char b[64]{};
  if(apiFXNamedConfig&&apiFXNamedConfig(tr,fx,"chain_index_to_slot",b,sizeof(b))){
    char* end=nullptr;const long v=std::strtol(b,&end,10);
    if(end!=b&&v>=0&&v<4096)return (int)v;
  }
  // Older REAPER versions expose a compact chain only.
  return fx;
}
static int insertFX(MediaTrack* tr,int slot){
  if(!tr||!apiFXCount||slot<0)return -1;
  for(int i=0,n=apiFXCount(tr);i<n;++i)if(insertSlot(tr,i)==slot)return i;
  return -1;
}
static std::string insertName(MediaTrack* tr,int fx){
  char b[512]{};
  if(fx<0||!apiFXGetName||!apiFXGetName(tr,fx,b,sizeof(b)))return "No Effect";
  std::string name(b);
  const auto colon=name.find(": ");if(colon!=std::string::npos&&colon<8)name.erase(0,colon+2);
  return name;
}
static void qFXEnable(MediaTrack* tr,int fx,bool enabled);
static void toggleInsert(MediaTrack* tr,int slot){
  const int fx=insertFX(tr,slot);
  if(fx<0||!apiFXGetEnabled||!apiFXSetEnabled)return;
  if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(nullptr);
  qFXEnable(tr,fx,!apiFXGetEnabled(tr,fx));
  if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(nullptr,"ReaNuage insert bypass",-1);
  redrawNuageRacks();
}
#include "plugin_edit.h"
static void openInsertEditor(MediaTrack* tr,int slot,int unit=-1){
  const int fx=insertFX(tr,slot);
  if(fx<0)return;
  if(unit>=0){g_flip=false;PluginEdit::open(unit,tr,fx);}
  else if(apiFXShow)apiFXShow(tr,fx,apiFXGetOpen&&apiFXGetOpen(tr,fx)?2:3);
  redrawNuageRacks();
}
static Param getInlineInsert(MediaTrack* tr){
  const int fx=insertFX(tr,g_insertPage);
  return {"INSERT "+std::to_string(g_insertPage+1),insertName(tr,fx),
          fx>=0&&apiFXGetEnabled&&apiFXGetEnabled(tr,fx)?1.:0.};
}
struct RouteOption{std::string name;int input=-1;MediaTrack* dest=nullptr;std::string fxName;};
struct RouteMenu{
  bool open=false;int panel=0,strip=0,slot=0,rack=RackRouting,selected=0,first=0,state=-1;bool focus=false;
  MediaTrack* track=nullptr;
  ReaProject* stripProject=nullptr;SelectionIdentity stripTrack;std::string stripTargetGuid;
  std::vector<RouteOption> options;
};
static RouteMenu g_routeMenu;
static std::string g_routeNotice;
static DWORD g_routeNoticeUntil=0;
static void routeNotice(const char* message){
  g_routeNotice=message;g_routeNoticeUntil=GetTickCount()+4500;redrawNuageRacks();
}
static void closeRouteMenu(){g_routeMenu=RouteMenu{};redrawNuageRacks();}
static bool routeMenuValid(){
  const auto& m=g_routeMenu;
  if(!m.open||!routeValid(m.track)||
    !(m.focus?unitFocusTrack(m.panel)==m.track:!unitFocused(m.panel)&&trackAt(g_bank+m.panel*8+m.strip)==m.track))return false;
  if(m.rack==RackStrip){
    // Automation writes can increment the project state while the strip menu
    // is open. Only invalidate this menu if the actual target changes.
    if(m.stripProject!=wheelProject()||m.stripTrack.get()!=m.track)return false;
    const int fx=stripModuleFX(m.track,m.slot);
    return (fx>=0?stripGuid(m.track,fx):std::string{})==m.stripTargetGuid;
  }
  return !apiProjectChangeCount||apiProjectChangeCount(nullptr)==m.state;
}
static constexpr int PanOutputMenuRack=100;
static void openPanOutputMenu(int panel,int strip){
  closeRouteMenu();MediaTrack* tr=unitFocused(panel)?unitFocusTrack(panel):trackAt(g_bank+panel*8+strip);
  const int fx=surroundPanFX(tr);if(!routeValid(tr)||fx<0||!apiFXSetConfig)return;
  RouteMenu m;m.open=true;m.focus=unitFocused(panel);m.panel=panel;m.strip=strip;m.rack=PanOutputMenuRack;m.track=tr;
  m.state=apiProjectChangeCount?apiProjectChangeCount(nullptr):-1;
  for(int i=0;i<PanLayoutCount;++i)m.options.push_back({panLayouts[i].label,i,nullptr});
  m.selected=std::max(0,panOutputIndex(tr,fx));g_routeMenu=std::move(m);redrawNuageRacks();
}
static void openVCAMenu(int panel,int strip){
  closeRouteMenu();
  MediaTrack* tr=unitFocused(panel)?unitFocusTrack(panel):trackAt(g_bank+panel*8+strip);
  if(!routeValid(tr)||isSurfaceMaster(tr))return;
  RouteMenu m;m.open=true;m.focus=unitFocused(panel);m.panel=panel;m.strip=strip;m.rack=RackVCA;m.track=tr;
  m.state=apiProjectChangeCount?apiProjectChangeCount(nullptr):-1;
  const int current=vcaGroup(tr);
  m.options.push_back({"No VCA",0,nullptr});
  for(int g=1;g<=64;++g)m.options.push_back({vcaGroupName(g),g,nullptr});
  m.selected=current;
  g_routeMenu=std::move(m);redrawNuageRacks();
}
static bool insertProtected(MediaTrack* tr,int fx);
static void openInsertMenu(int panel,int strip,int slot,bool replace=false){
  closeRouteMenu();
  MediaTrack* tr=unitFocused(panel)?unitFocusTrack(panel):trackAt(g_bank+panel*8+strip);
  if(!routeValid(tr)||slot<0||slot>=16)return;
  RouteMenu m;m.open=true;m.focus=unitFocused(panel);m.panel=panel;m.strip=strip;m.rack=RackInserts;m.slot=slot;m.track=tr;
  m.state=apiProjectChangeCount?apiProjectChangeCount(nullptr):-1;
  const int fx=insertFX(tr,slot);
  if(replace&&fx<0)return;
  m.options.push_back({fx>=0?"Keep "+insertName(tr,fx):"Cancel",-1,nullptr});
  if(fx<0||(!insertProtected(tr,fx)&&apiFXDelete&&apiFXGUID))m.options.push_back({"No Effect",-8,nullptr});
  const auto pinned=m.options.size();
  if(fx>=0&&!replace){
    m.options.push_back({"Open plug-in editor",-2,nullptr});
    m.options.push_back({"Select in FX chain",-3,nullptr});
    m.options.push_back({apiFXGetEnabled&&apiFXGetEnabled(tr,fx)?"Bypass":"Enable",-4,nullptr});
    if(apiEnumFX&&apiFXAdd&&apiFXDelete&&apiFXGUID)m.options.push_back({"Replace plug-in...",-6,nullptr});
  }else if(apiEnumFX&&apiFXAdd){
    for(int i=0;i<16384;++i){
      const char* name=nullptr;const char* ident=nullptr;
      if(!apiEnumFX(i,&name,&ident))break;
      if(name&&*name)m.options.push_back({name,replace?-7:-5,nullptr,name});
    }
    std::stable_sort(m.options.begin()+pinned,m.options.end(),[](const RouteOption& a,const RouteOption& b){return a.name<b.name;});
  }
  g_routeMenu=std::move(m);redrawNuageRacks();
}
static bool insertProtected(MediaTrack* tr,int fx){
  return fx>=0&&(fx==stripContainer(tr)||fx==channelStripFX(tr)||fx==channelEQFX(tr)||fx==channelPreFX(tr)||stripModuleRole(tr,fx)>=0||fx==surroundPanFX(tr));
}
// Explicit installation, never during paint, banking, or project load.
// Existing EQs, old Channel Strips and their automation stay in place.
static void installChannelEQSelected(){
  if(!apiCountTracks||!apiGetTrack||!apiGetVal||!apiFXCount||!apiFXAdd||!apiFXDelete||!apiUndoBegin||!apiUndoEnd||!apiFXIOSize){
    routeNotice("Channel Pre/EQ installation APIs unavailable");return;
  }
  if(apiPlayState&&apiPlayState()!=0){routeNotice("Stop playback before installing Channel Pre/EQ");return;}
  auto* project=wheelProject();if(!project)return;
  bool undo=false;int added=0,existing=0,legacy=0,incompatible=0,failed=0;
  for(int i=0,n=apiCountTracks(project);i<n;++i){
    auto* tr=apiGetTrack(project,i);if(!routeValid(tr)||isControlRoomTrack(tr)||apiGetVal(tr,"I_SELECTED")<.5)continue;
    int eq=scanStandaloneChannelEQ(tr),pre=scanStandaloneChannelPre(tr);
    bool old=channelStripFX(tr)>=0,conflict=false;
    for(int f=0,count=apiFXCount(tr);f<count;++f){
      if(channelEQCandidate(tr,f)){
        if(channelPreSignature(tr,f))old=true;
        else if(!channelEQSignature(tr,f)||f!=eq)conflict=true;
      }
      if(channelPreCandidate(tr,f)&&(!channelPreSignature(tr,f)||f!=pre))conflict=true;
    }
    if(old){++legacy;continue;}
    if(conflict){++incompatible;continue;}
    if(eq>=0&&pre>=0){++existing;continue;}
    int channels=(int)apiGetVal(tr,"I_NCHAN");
    const int pan=surroundPanFX(tr);
    if(pan>=0){int input=nuagePanInputCount(tr,pan);if(input>0)channels=input;}
    if(channels<1||channels>16){++incompatible;continue;}
    if(!undo){apiUndoBegin(project);undo=true;}
    int newPre=-1,newEQ=-1;
    auto add=[&](bool isPre,int pos,int& created){
      const int count=apiFXCount(tr);
      const int f=apiFXAdd(tr,isPre?"VST3: Channel Pre (Independent Audio Tools)":"VST3: Channel EQ (Independent Audio Tools)",false,-1000-pos);
      if(f<0||apiFXCount(tr)!=count+1)return false;
      int ins=0,outs=0;
      if(f!=pos||!(isPre?channelPreCandidate(tr,f)&&channelPreSignature(tr,f):channelEQCandidate(tr,f)&&channelEQSignature(tr,f)&&!channelPreSignature(tr,f))||
         apiFXIOSize(tr,f,&ins,&outs)<0||ins<channels||outs<channels){
        apiFXDelete(tr,f);return false;
      }
      created=f;return true;
    };
    if(pre<0){
      if(!add(true,0,newPre)){++failed;continue;}
      pre=newPre;if(eq>=0)++eq;
    }
    if(eq<0&&!add(false,pre+1,newEQ)){
      if(newPre>=0)apiFXDelete(tr,newPre);
      ++failed;continue;
    }
    ++added;
  }
  if(undo)apiUndoEnd(project,"ReaNuage: Install Channel Pre and Channel EQ on selected tracks",-1);
  g_renderEQFX.clear();g_renderPreFX.clear();g_renderStripFX.clear();g_renderParams.clear();g_stripCache.clear();clearGRCache();
  std::string report="Channel Pre/EQ: "+std::to_string(added)+" provisioned, "+std::to_string(existing)+" existing, "+std::to_string(legacy)+" legacy kept, "+std::to_string(incompatible)+" incompatible, "+std::to_string(failed)+" failed";
  routeNotice(report.c_str());if(stripConsole)stripConsole((report+"\n").c_str());
  redrawNuageRacks();
}
static bool addInsertOne(MediaTrack* tr,int slot,const std::string& name){
  if(!routeValid(tr)||!apiFXCount||!apiFXAdd||!apiFXDelete||name.empty()||insertFX(tr,slot)>=0)return false;
  const int pan=surroundPanFX(tr);
  if(pan>=0&&insertSlot(tr,pan)<slot){routeNotice("Insert must precede the surround panner");return false;}
  const int n=apiFXCount(tr);int pos=n;
  for(int i=0;i<n;++i)if(insertSlot(tr,i)>slot){pos=i;break;}
  // Do not permit a sparse add on hosts lacking native slot hint support.
  if(pos!=slot&&!apiFXSetConfig){routeNotice("Indexed FX slots unavailable");return false;}
  const int fx=apiFXAdd(tr,name.c_str(),false,-1000-pos);
  if(fx<0){routeNotice("Could not instantiate FX");return false;}
  if(apiFXSetConfig)apiFXSetConfig(tr,fx,"slot_hint",std::to_string(slot).c_str());
  if(insertSlot(tr,fx)!=slot){apiFXDelete(tr,fx);routeNotice("Could not place FX in requested slot");return false;}
  return true;
}
static std::string insertIdentity(MediaTrack* tr,int fx){
  if(fx<0)return {};
  char b[2048]{};
  if(apiFXNamedConfig&&apiFXNamedConfig(tr,fx,"fx_ident",b,sizeof(b))&&b[0])return std::string("id:")+b;
  b[0]=0;
  return apiFXGetName&&apiFXGetName(tr,fx,b,sizeof(b))&&b[0]?std::string("name:")+b:std::string{};
}
// Never link surround panners, including edits via the universal FX editor.
static bool qExcludedFX(MediaTrack* tr,int fx){
  if(fx<0||fx==surroundPanFX(tr))return true;
  return lowerParam(insertIdentity(tr,fx)).find("reasurroundpan")!=std::string::npos||
         lowerParam(insertName(tr,fx)).find("reasurroundpan")!=std::string::npos;
}
static int qMatchingFX(MediaTrack* source,int fx,MediaTrack* target,const std::string& identity){
  if(routeValid(target)&&fx>=0&&isNuageTrim(source,fx)&&fx==trimFX(source))return trimFX(target);
  if(identity.empty()||!routeValid(target))return -1;
  const int role=stripModuleRole(source,fx);
  const int peer=role>=0?stripModuleFX(target,role):fx==channelStripFX(source)?channelStripFX(target):fx==channelPreFX(source)&&fx!=channelEQFX(source)?channelPreFX(target):fx==channelEQFX(source)?channelEQFX(target):insertFX(target,insertSlot(source,fx));
  return peer>=0&&!qExcludedFX(target,peer)&&insertIdentity(target,peer)==identity?peer:-1;
}
static int qMatchingParam(MediaTrack* tr,int fx,const PluginEdit::Slot& slot){
  if(!apiFXNumParams)return -1;
  const int n=apiFXNumParams(tr,fx);
  if(!slot.ident.empty()&&PluginEdit::fromIdent){
    const int p=PluginEdit::fromIdent(tr,fx,slot.ident.c_str());
    if(p>=0&&p<n)return p;
  }
  if(slot.name.empty())return -1;
  if(slot.index>=0&&slot.index<n&&PluginEdit::describe(tr,fx,slot.index).name==slot.name)return slot.index;
  int match=-1;
  for(int p=0;p<n;++p)if(PluginEdit::describe(tr,fx,p).name==slot.name){if(match>=0)return -1;match=p;}
  return match;
}
struct QFXGesture {SelectionIdentity track;GUID fx{};int param=-1;DWORD touched=0;ReaProject* project=nullptr;};
static std::vector<QFXGesture> g_qFXGestures;
static void qFXGestureTouch(MediaTrack* tr,int fx,int p){
  if(!PluginEdit::endEdit||!apiFXGUID)return;
  const GUID* id=apiFXGUID(tr,fx);if(!id)return;
  for(auto& g:g_qFXGestures)if(g.track.track==tr&&g.param==p&&!std::memcmp(&g.fx,id,sizeof(GUID))&&g.project==wheelProject()){
    g.touched=GetTickCount();return;
  }
  QFXGesture g;g.track.set(tr);g.fx=*id;g.param=p;g.touched=GetTickCount();g.project=wheelProject();g_qFXGestures.push_back(std::move(g));
}
static void qFXGestureService(bool all=false){
  const DWORD now=GetTickCount();
  for(auto it=g_qFXGestures.begin();it!=g_qFXGestures.end();){
    if(it->project!=wheelProject()||all||now-it->touched>=250){
      if(it->project==wheelProject()&&PluginEdit::endEdit&&apiFXGUID&&apiFXCount){
        if(auto* t=it->track.get())for(int fx:stripAllFX(t)){
          const GUID* id=apiFXGUID(t,fx);
          if(id&&!std::memcmp(id,&it->fx,sizeof(GUID))){
            if(apiFXNumParams&&it->param<apiFXNumParams(t,fx))PluginEdit::endEdit(t,fx,it->param);
            break;
          }
        }
      }
      it=g_qFXGestures.erase(it);
    }else ++it;
  }
}
static bool qFXWrite(MediaTrack* tr,int fx,int p,double value,bool absolute,const StripXML::Parameter* response,int ticks,bool fine){
  if(!routeValid(tr)||fx<0||p<0||!apiFXSetNormalized||!apiFXNormalized)return false;
  value=clamp01(value);
  if(p==0&&isNuageTrim(tr,fx)&&fx==trimFX(tr)){
    const double next=std::round(value*480.)/480.,delta=next-apiFXNormalized(tr,fx,0);
    const auto peers=qStructuralTargets(tr);
    if(!apiFXSetNormalized(tr,fx,0,next))return false;
    if(!absolute)qFXGestureTouch(tr,fx,0);
    for(auto* t:peers){
      if(!routeValid(t))continue;
      const int other=trimFX(t);if(other<0)continue;
      const double n=absolute||g_qAbs?next:clamp01(apiFXNormalized(t,other,0)+delta);
      if(apiFXSetNormalized(t,other,0,n))qFXGestureTouch(t,other,0);
    }
    return true;
  }
  if(surfaceReaEQ(tr,fx)&&(reaGainParam(p)||reaVirtual(p))){
    const double before=apiFXNormalized(tr,fx,p);
    if(!reaSurfaceWrite(tr,fx,p,value))return false;
    if(qLinkActive(tr))for(auto* t:qStructuralTargets(tr)){int peer=channelEQFX(t);if(!surfaceReaEQ(t,peer))continue;double next=absolute||g_qAbs||reaVirtual(p)?value:clamp01(apiFXNormalized(t,peer,p)+value-before);if(reaSurfaceWrite(t,peer,p,next)&&!reaVirtual(p))qFXGestureTouch(t,peer,p);}
    return true;
  }
  if(!qLinkActive(tr)||qExcludedFX(tr,fx))return apiFXSetNormalized(tr,fx,p,value);
  const auto identity=insertIdentity(tr,fx);
  const auto param=PluginEdit::describe(tr,fx,p);
  const double before=apiFXNormalized(tr,fx,p);
  double step=0,smallStep=0,largeStep=0;bool toggle=false;
  if(apiFXSteps)apiFXSteps(tr,fx,p,&step,&smallStep,&largeStep,&toggle);
  struct Peer{MediaTrack* track;int fx,param;double before;};
  std::vector<Peer> peers;
  for(auto* t:qStructuralTargets(tr)){
    const int peer=qMatchingFX(tr,fx,t,identity);
    if(peer<0)continue;
    const int k=qMatchingParam(t,peer,param);
    if(k>=0)peers.push_back({t,peer,k,apiFXNormalized(t,peer,k)});
  }
  if(!apiFXSetNormalized(tr,fx,p,value))return false;
  for(const auto& x:peers){
    double next=g_qAbs||absolute||toggle?value:StripXML::curved(response)?(ticks?StripXML::encoderStep(x.before,ticks,fine,response):StripXML::nativePosition(StripXML::displayPosition(x.before,response)+StripXML::displayPosition(value,response)-StripXML::displayPosition(before,response),response)):clamp01(x.before+value-before);
    if(std::abs(apiFXNormalized(x.track,x.fx,x.param)-next)>1e-9&&apiFXSetNormalized(x.track,x.fx,x.param,next))
      qFXGestureTouch(x.track,x.fx,x.param);
  }
  return true;
}
static void qFXEnable(MediaTrack* tr,int fx,bool enabled){
  if(!apiFXSetEnabled)return;
  if(!qLinkActive(tr)||qExcludedFX(tr,fx)){apiFXSetEnabled(tr,fx,enabled);return;}
  const auto identity=insertIdentity(tr,fx);
  std::vector<std::pair<MediaTrack*,int>> peers;
  for(auto* t:qStructuralTargets(tr)){
    const int peer=qMatchingFX(tr,fx,t,identity);
    if(peer>=0)peers.emplace_back(t,peer);
  }
  apiFXSetEnabled(tr,fx,enabled);
  for(const auto& x:peers)if(!apiFXGetEnabled||apiFXGetEnabled(x.first,x.second)!=enabled)apiFXSetEnabled(x.first,x.second,enabled);
}
// Collective bypass. The track owns the recall list so undo, project changes
// and saving a bypassed session do not depend on the lifetime of a surface.
namespace RackBypass {
static bool (*sendString)(MediaTrack*,int,int,const char*,char*,bool)=nullptr;
static void (*newGuid)(GUID*)=nullptr;
static const char* key(int rack){
 switch(rack){
  case RackPre:return "P_EXT:ReaNuage_Bypass_Pre";
  case RackEQ:return "P_EXT:ReaNuage_Bypass_EQ";
  case RackStrip:return "P_EXT:ReaNuage_Bypass_Dyn";
  case RackInserts:return "P_EXT:ReaNuage_Bypass_Inserts";
  case RackSends:return "P_EXT:ReaNuage_Bypass_Sends";
  case RackCues:return "P_EXT:ReaNuage_Bypass_Cues";
  default:return nullptr;
 }
}
static constexpr size_t capacity=16384;
static std::string read(MediaTrack* t,int rack){
 if(!t||!apiTrackString||!key(rack))return {};
 char buf[capacity];buf[0]=0;
 if(!apiTrackString(t,key(rack),buf,false))return {};
 buf[capacity-1]=0;return buf;
}
static bool active(MediaTrack* t,int rack){return read(t,rack).rfind("v1|",0)==0;}
static bool save(MediaTrack* t,int rack,std::string data){
 if(data.size()>=capacity-1||!apiTrackString)return false;
 apiTrackString(t,key(rack),data.data(),true);
 return read(t,rack)==data;
}
// A route replaced in-place, even with the same destination, must never
// inherit an unmute. Tag only active sends at the moment we bypass them.
static std::string sendId(MediaTrack* t,int send,bool create){
 if(!sendString)return {};
 constexpr auto name="P_EXT:ReaNuage_BypassRoute";
 char buf[128]{};
 if(create){
  if(!newGuid)return {};
  GUID g{};newGuid(&g);const auto* bytes=reinterpret_cast<const unsigned char*>(&g);
  for(int i=0;i<16;++i)std::snprintf(buf+2*i,3,"%02x",unsigned(bytes[i]));
  if(!sendString(t,0,send,name,buf,true))return {};
  buf[0]=0;
 }
 if(!sendString(t,0,send,name,buf,false)||std::strlen(buf)!=32)return {};
 return buf;
}
enum Kind {Effect,Parameter,Band,Polarity,Send};
struct Member {Kind kind;int index,param;std::string id;};
static bool on(MediaTrack* t,const Member& m){
 switch(m.kind){
  case Effect:return apiFXGetEnabled(t,m.index);
  case Parameter:return nativeFXNormalized(t,m.index,m.param)>=.5;
  case Band:return reaConfig(t,m.index,"BANDENABLED",m.param)>0;
  case Polarity:return apiGetVal(t,"B_PHASE")>.5;
  case Send:return auxValue(t,m.index,"B_MUTE",1.)<.5;
 }
 return false;
}
static bool set(MediaTrack* t,const Member& m,bool enable){
 if(on(t,m)==enable)return true;
 switch(m.kind){
  case Effect:apiFXSetEnabled(t,m.index,enable);break;
  case Parameter:
   if(!apiFXSetNormalized(t,m.index,m.param,enable?1.:0.))return false;
   if(PluginEdit::endEdit)PluginEdit::endEdit(t,m.index,m.param);
   break;
  case Band:if(!reaSurfaceWrite(t,m.index,reaEnableBase+m.param,enable?1.:0.))return false;break;
  case Polarity:if(!apiSetVal(t,"B_PHASE",enable?1.:0.))return false;break;
  case Send:apiToggleSendUIMute(t,sendUIIndex(t,m.index));break;
 }
 return on(t,m)==enable;
}
// Resolve current members by identity, never by a previously cached FX index.
// Only the enable switches changed by this command belong in its recall list.
static std::vector<Member> collect(MediaTrack* t,int rack,bool restore,int& failed){
 std::vector<Member> out;
 auto fxMember=[&](Kind kind,int fx,int p=-1){
  if(fx<0)return;
  if(kind==Effect&&(!apiFXGetEnabled||!apiFXSetEnabled))return;
  if(kind==Parameter&&(p<0||!nativeFXNormalized||!apiFXSetNormalized))return;
  if(kind==Band&&(!apiFXSetConfig||reaConfig(t,fx,"BANDENABLED",p)<0))return;
  if(kind==Polarity&&(!apiGetVal||!apiSetVal))return;
  auto id=stripGuid(t,fx);if(id.empty())return;
  id+="."+std::to_string(int(kind))+"."+std::to_string(p);
  Member m{kind,fx,p,id};
  if(restore||on(t,m))out.push_back(m);
 };
 if(rack==RackInserts&&apiFXCount){
  const auto strip=stripResolved(t);
  const int eq=channelEQFX(t),pre=channelPreFX(t),pan=surroundPanFX(t),trim=trimFX(t);
  for(int fx=0,n=apiFXCount(t);fx<n;++fx){
   if(fx==strip.container||fx==strip.legacy||fx==eq||fx==pre||fx==pan||fx==trim||
      std::find(strip.fx.begin(),strip.fx.end(),fx)!=strip.fx.end())continue;
   if(lowerParam(insertIdentity(t,fx)).find("reasurroundpan")!=std::string::npos||
      lowerParam(insertName(t,fx)).find("reasurroundpan")!=std::string::npos)continue;
   fxMember(Effect,fx);
  }
 }else if(rack==RackStrip){
  // The managed container can also contain the EQ. Leave its parent enabled.
  const auto strip=stripResolved(t);
  for(int role=0;role<5;++role){
   if(strip.fx[role]>=0)fxMember(Effect,strip.fx[role]);
   else if(strip.legacy>=0)fxMember(Parameter,strip.legacy,preParam(t,strip.legacy,stripSpecs[role].enabled));
  }
 }else if(rack==RackEQ||rack==RackPre){
  const bool eq=rack==RackEQ;const int fx=eq?channelEQFX(t):channelPreFX(t);
  if(!eq)fxMember(Effect,trimFX(t));
  if(fx>=0&&surfaceReaEQ(t,fx)){
   for(int i=eq?0:4;i<(eq?4:6);++i)fxMember(Band,fx,i);
   if(!eq)fxMember(Polarity,fx);
  }else if(fx>=0)fxMember(Parameter,fx,preParam(t,fx,eq?"EQ Enabled":"Pre Enabled"));
 }else if((rack==RackSends||rack==RackCues)&&apiToggleSendUIMute){
  const int first=rack==RackCues?8:0,last=rack==RackCues?12:8;
  for(auto [slot,send]:nuageSendSlots(t)){
   if(slot<first||slot>=last||!auxSendValid(t,send))continue;
   auto* dest=nuageSendDest(t,send);if(!routeValid(dest))continue;
   const auto guid=focusGuid(dest);if(guid.empty())continue;
   Member m{Send,send,slot,{}};
   if(!restore&&!on(t,m))continue;
   const auto id=sendId(t,send,!restore);if(id.empty()){if(!restore)++failed;continue;}
   m.id=id+"."+guid;out.push_back(m);
  }
 }
 return out;
}
static void toggle(MediaTrack* track,int rack){
 if(!key(rack)||!routeValid(track)||isSurfaceMaster(track)||!apiTrackString)return;
 if((rack==RackSends||rack==RackCues)&&(!sendString||!newGuid||!apiToggleSendUIMute)){
  routeNotice("Rack bypass: send support unavailable");return;
 }
 auto tracks=qStructuralTargets(track);tracks.insert(tracks.begin(),track);
 // A mixed Q-Link selection recalls outstanding snapshots first. Never
 // invert another channel's existing bypass or copy the leader's settings.
 bool restore=false;
 for(auto* t:tracks)if(active(t,rack)){restore=true;break;}
 const bool undo=apiUndoBegin&&apiUndoEnd;
 if(undo)apiUndoBegin(nullptr);
 int done=0,failed=0,missing=0;
 {
  JogRefreshScope guard;
  for(auto* t:tracks){
   if(!routeValid(t)||isSurfaceMaster(t))continue;
   const auto old=read(t,rack);
   if(restore&&old.empty())continue;
   if(!old.empty()&&old.rfind("v1|",0)!=0){++failed;continue;}
   auto members=collect(t,rack,restore,failed);
   if(!restore){
    if(members.empty())continue;
    std::string data="v1|";
    for(const auto& m:members)data+=m.id+"|";
    if(!save(t,rack,data)){++failed;continue;}
   }
   std::string pending="v1|";int matched=0;
   for(const auto& m:members){
    if(restore&&old.find("|"+m.id+"|")==std::string::npos)continue;
    ++matched;
    const bool ok=set(t,m,restore);
    if(ok)++done;else ++failed;
    if(ok!=restore)pending+=m.id+"|";
   }
   if(restore){
    missing+=std::max(0,int(std::count(old.begin(),old.end(),'|'))-1-matched);
   }
   // Keep only changes we made, or the subset that still needs restoring.
   if(pending=="v1|")pending.clear();
   if((restore||pending!=read(t,rack))&&!save(t,rack,pending))++failed;
  }
 }
 if(undo)apiUndoEnd(nullptr,restore?"ReaNuage: Restore rack":"ReaNuage: Bypass rack",-1);
 if(failed)routeNotice("Rack bypass: some changes failed. Check the rack or undo.");
 else if(missing)routeNotice("Rack restored. Removed or replaced items skipped.");
 else if(!done&&!restore)routeNotice("No active rack items to bypass");
 redrawNuageRacks();
}
static bool shortcut(int rack){
 if(!isShiftHeld()||!key(rack))return false;
 MediaTrack* t=channelSettingsSelection();
 if(!routeValid(t))routeNotice("Select a channel for rack bypass");
 else toggle(t,rack);
 return true;
}
} // namespace RackBypass

static void qStructuralNotice(const char* operation,int done,int skipped){
  if(!skipped)return;
  const auto message=std::string("Q-Link ")+operation+": "+std::to_string(done)+" applied, "+std::to_string(skipped)+" skipped";
  routeNotice(message.c_str());
}
#include "strip_selector.h"
static void addInsert(MediaTrack* tr,int slot,const std::string& name){
  if(!routeValid(tr))return;
  const auto peers=qStructuralTargets(tr);
  if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(nullptr);
  if(addInsertOne(tr,slot,name)){
    int done=1,skipped=0;
    const auto wanted=insertIdentity(tr,insertFX(tr,slot));
    for(auto* t:peers){
      if(!routeValid(t)){++skipped;continue;}
      const int occupied=insertFX(t,slot);
      if(occupied>=0){
        // An identical existing instance already satisfies the assignment.
        // Never replace another FX as a side effect of adding an insert.
        if(!wanted.empty()&&insertIdentity(t,occupied)==wanted)++done;else ++skipped;
      }else if(addInsertOne(t,slot,name))++done;else ++skipped;
    }
    qStructuralNotice("inserts",done,skipped);
  }
  if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(nullptr,peers.empty()?"ReaNuage add insert":"ReaNuage Q-Link add inserts",-1);
  redrawNuageRacks();
}
// Instantiate first, then remove the old instance only when the new
// instance is confirmed in the requested chain position. One undo block.
static bool replaceInsertOne(MediaTrack* tr,int slot,const std::string& name){
  if(!routeValid(tr)||!apiFXCount||!apiFXAdd||!apiFXDelete||!apiFXGUID||name.empty())return false;
  const int old=insertFX(tr,slot),count=apiFXCount(tr);
  if(old<0||insertProtected(tr,old))return false;
  const GUID* oldId=apiFXGUID(tr,old);if(!oldId)return false;
  const GUID oldGuid=*oldId;
  const bool enabled=!apiFXGetEnabled||apiFXGetEnabled(tr,old);
  const int added=apiFXAdd(tr,name.c_str(),false,-1000-old);
  bool success=false;
  if(added>=0&&apiFXCount(tr)==count+1){
    const GUID* id=apiFXGUID(tr,added);
    if(id&&std::memcmp(id,&oldGuid,sizeof(GUID))!=0){
      const GUID newGuid=*id;
      auto findGuid=[&](const GUID& g){
        for(int i=0,n=apiFXCount(tr);i<n;++i){const GUID* p=apiFXGUID(tr,i);if(p&&std::memcmp(p,&g,sizeof(GUID))==0)return i;}
        return -1;
      };
      const int original=findGuid(oldGuid);
      if(added==old&&original==old+1){
        if(apiFXSetConfig)apiFXSetConfig(tr,added,"slot_hint",std::to_string(slot).c_str());
        if(apiFXSetEnabled)apiFXSetEnabled(tr,added,false);
        if(insertSlot(tr,added)==slot&&apiFXDelete(tr,original)){
          const int now=findGuid(newGuid);
          if(now>=0){
            if(apiFXSetConfig)apiFXSetConfig(tr,now,"slot_hint",std::to_string(slot).c_str());
            if(apiFXSetEnabled)apiFXSetEnabled(tr,now,enabled);
            success=now==old&&insertSlot(tr,now)==slot;
            if(!success)routeNotice("FX replaced; slot changed. Undo to restore.");
          }
        }else{
          const int now=findGuid(newGuid);if(now>=0)apiFXDelete(tr,now);
          routeNotice("Could not preserve insert slot; old FX kept");
        }
      }else{
        const int now=findGuid(newGuid);if(now>=0)apiFXDelete(tr,now);
        routeNotice("Could not preserve FX chain position; old FX kept");
      }
    }
  }else routeNotice("Could not instantiate replacement FX");
  return success;
}
static void replaceInsert(MediaTrack* tr,int slot,const std::string& name){
  if(!routeValid(tr))return;
  const int old=insertFX(tr,slot);
  if(insertProtected(tr,old)){routeNotice("Managed Channel Pre / EQ / Strip / Surround Panner is protected");return;}
  const auto original=insertIdentity(tr,old);
  const auto peers=qStructuralTargets(tr);
  if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(nullptr);
  const bool success=replaceInsertOne(tr,slot,name);
  if(success){
    int done=1,skipped=0;
    const auto wanted=insertIdentity(tr,insertFX(tr,slot));
    for(auto* t:peers){
      if(!routeValid(t)){++skipped;continue;}
      const int fx=insertFX(t,slot);
      if(fx<0){if(addInsertOne(t,slot,name))++done;else ++skipped;}
      else if(insertProtected(t,fx)){++skipped;}
      else if(!wanted.empty()&&insertIdentity(t,fx)==wanted){++done;}
      else if(!original.empty()&&insertIdentity(t,fx)==original&&replaceInsertOne(t,slot,name)){++done;}
      else ++skipped;
    }
    qStructuralNotice("inserts",done,skipped);
  }
  if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(nullptr,peers.empty()?"ReaNuage replace insert":"ReaNuage Q-Link replace inserts",-1);
  redrawNuageRacks();
}
// Remove only the requested instance. Preserve sparse slot hints for
// surviving FX by GUID rather than relying on old compact chain indices.
static bool removeInsertOne(MediaTrack* tr,int slot,bool& slotShift){
  if(!routeValid(tr)||!apiFXDelete||!apiFXCount||!apiFXGUID)return false;
  const int fx=insertFX(tr,slot);if(fx<0)return true;
  if(insertProtected(tr,fx))return false;
  struct SavedSlot{GUID guid;int slot;};
  std::vector<SavedSlot> keep;
  for(int i=0,n=apiFXCount(tr);i<n;++i){
    if(i==fx)continue;
    const GUID* id=apiFXGUID(tr,i);if(!id)return false;
    keep.push_back({*id,insertSlot(tr,i)});
  }
  for(int u=0;u<2;++u)if(PluginEdit::active(u)&&PluginEdit::units[u].track==tr&&PluginEdit::resolve(u)==fx)PluginEdit::close(u,true);
  if(!apiFXDelete(tr,fx))return false;
  auto find=[&](const GUID& guid){
    for(int i=0,n=apiFXCount(tr);i<n;++i){const GUID* id=apiFXGUID(tr,i);if(id&&!std::memcmp(id,&guid,sizeof(GUID)))return i;}
    return -1;
  };
  if(apiFXSetConfig)for(auto it=keep.rbegin();it!=keep.rend();++it){
    const int i=find(it->guid);
    if(i>=0&&it->slot>=0&&insertSlot(tr,i)!=it->slot)
      apiFXSetConfig(tr,i,"slot_hint",std::to_string(it->slot).c_str());
  }
  for(const auto& k:keep){const int i=find(k.guid);if(i<0||insertSlot(tr,i)!=k.slot)slotShift=true;}
  return true;
}
static void removeInsert(MediaTrack* tr,int slot){
  if(!routeValid(tr))return;
  const int old=insertFX(tr,slot);if(old<0)return;
  if(insertProtected(tr,old)){routeNotice("Managed Channel Pre / EQ / Strip / Surround Panner is protected");return;}
  const auto identity=insertIdentity(tr,old);
  const auto peers=qStructuralTargets(tr);
  const bool undo=apiUndoBegin&&apiUndoEnd;if(undo)apiUndoBegin(nullptr);
  bool shifted=false;
  const bool success=removeInsertOne(tr,slot,shifted);
  if(success){
    int done=1,skipped=0;
    for(auto* t:peers){
      if(!routeValid(t)){++skipped;continue;}
      const int fx=insertFX(t,slot);
      if(fx<0){++done;continue;}
      if(!insertProtected(t,fx)&&!identity.empty()&&insertIdentity(t,fx)==identity&&removeInsertOne(t,slot,shifted))++done;
      else ++skipped;
    }
    qStructuralNotice("remove inserts",done,skipped);
  }
  if(undo)apiUndoEnd(nullptr,peers.empty()?"ReaNuage remove insert":"ReaNuage Q-Link remove inserts",-1);
  if(!success)routeNotice("Could not remove insert");
  else if(shifted)routeNotice("FX removed; host changed surviving slots. Undo to restore.");
  redrawNuageRacks();
}
static int logicalRouteSlot(int rack,int slot){return rack==RackRouting?slot+7:rack==RackCues?slot+6:slot;}
static void openRouteMenu(int panel,int strip,int slot,int rack=RackRouting){
  closeRouteMenu();
  MediaTrack* tr=unitFocused(panel)?unitFocusTrack(panel):trackAt(g_bank+panel*8+strip);
  if(!routeValid(tr)||isSurfaceMaster(tr))return;
  RouteMenu m;m.open=true;m.focus=unitFocused(panel);m.panel=panel;m.strip=strip;m.slot=slot;m.rack=rack;m.track=tr;
  m.state=apiProjectChangeCount?apiProjectChangeCount(nullptr):-1;
  m.options.push_back({"No Bus",-1,nullptr});
  if(rack==RackRouting&&slot==0){
    const int current=(int)apiGetVal(tr,"I_RECINPUT");
    const int n=apiNumAudioInputs?std::clamp(apiNumAudioInputs(),0,512):0;
    auto add=[&](std::string name,int value){
      if(current==value)m.selected=(int)m.options.size();
      m.options.push_back({name,value,nullptr});
    };
    for(int i=0;i<n;++i)add(nuageAudioInputName(i),i);
    for(int i=0;i+1<n;++i)add(nuageAudioInputName(i)+" / "+nuageAudioInputName(i+1),1024+i);
    const int channels=(int)apiGetVal(tr,"I_NCHAN");
    if(channels>2)for(int i=0;i+channels<=n;++i)
      add(nuageAudioInputName(i)+" / "+std::to_string(channels)+" ch",2048+i);
    add("All MIDI inputs / All",4096+(63<<5));
    add("Virtual MIDI keyboard / All",4096+(62<<5));
    for(int i=0;apiMIDIInputs&&i<std::min(62,apiMIDIInputs());++i){
      char name[256]{};
      if(apiMIDIInputName&&apiMIDIInputName(i,name,sizeof(name))&&name[0])
        add(std::string(name)+" / All",4096+(i<<5));
    }
    if(current>=0&&m.selected==0)add(nuageInputRoute(tr),current);
  }else{
    const int send=nuageRouteSend(tr,logicalRouteSlot(rack,slot));
    MediaTrack* current=nuageSendDest(tr,send);
    const int n=apiCountTracks?apiCountTracks(nullptr):0;
    for(int i=0;i<n;++i){
      MediaTrack* t=apiGetTrack(nullptr,i);
      if(t==tr||!routeValid(t))continue;
      if(t!=current&&routeWouldLoop(tr,t))continue;
      if(t==current)m.selected=(int)m.options.size();
      m.options.push_back({trackName(t,i),-1,t});
    }
  }
  g_routeMenu=std::move(m);redrawNuageRacks();
}
static void moveRouteMenu(int ticks){
  if(!routeMenuValid()){closeRouteMenu();return;}
  g_routeMenu.selected=std::clamp(g_routeMenu.selected+ticks,0,(int)g_routeMenu.options.size()-1);
  redrawNuageRacks();
}
static bool setRouteDestinationOne(MediaTrack* tr,int slot,MediaTrack* dest){
  if(!routeValid(tr)||isSurfaceMaster(tr))return false;
  if(!apiCreateSend||!apiRemoveSend||!apiSetSendValue||!apiSendCount||
     apiSendCount(tr,0x10000001)!=0x10000000){
    routeNotice("Sparse send slots unavailable");return false;
  }
  auto slots=nuageSendSlots(tr);
  const auto it=slots.find(slot);const int old=it==slots.end()?-1:it->second;
  if(nuageSendDest(tr,old)==dest)return true;
  if(dest&&(!routeValid(dest)||routeWouldLoop(tr,dest))){routeNotice("Feedback route blocked");return false;}
  // Pin every current send to its logical slot before removing anything.
  // This preserves holes and existing neighbours after native indices shift.
  for(const auto& kv:slots)
    if(!apiSetSendValue(tr,0,kv.second,"I_SLOT_HINT",kv.first)){
      routeNotice("Could not assign send slot");return false;
    }
  if(!dest){
    if(old<0||apiRemoveSend(tr,0,old))return true;
    routeNotice("Could not disconnect send");return false;
  }
  const int created=apiCreateSend(tr,dest);
  if(created<0){routeNotice("Could not create send");return false;}
  // Account for native insertion before the old route, if applicable.
  const int oldNow=old>=0&&created<=old?old+1:old;
  // Keep the new path muted until all attributes are configured.
  bool ok=apiSetSendValue(tr,0,created,"B_MUTE",1.0);
  const char* attrs[]={"B_PHASE","B_MONO","D_VOL","D_PAN","D_PANLAW","I_SENDMODE","I_AUTOMODE","I_SRCCHAN","I_DSTCHAN","I_MIDIFLAGS"};
  const double mute=oldNow>=0?apiSendValue(tr,0,oldNow,"B_MUTE"):0.0;
  if(oldNow>=0){
    for(const char* key:attrs)
      ok=apiSetSendValue(tr,0,created,key,apiSendValue(tr,0,oldNow,key))&&ok;
  }else{
    const int width=slot>=16?2:std::clamp(std::min((int)apiGetVal(tr,"I_NCHAN"),(int)apiGetVal(dest,"I_NCHAN")),2,128);
    ok=apiSetSendValue(tr,0,created,"I_SRCCHAN",width>2?(width/2)<<10:0)&&ok;
    ok=apiSetSendValue(tr,0,created,"I_DSTCHAN",0)&&ok;
    ok=apiSetSendValue(tr,0,created,"D_VOL",slot>=8&&slot<16?1.0:0.0)&&ok;
    ok=apiSetSendValue(tr,0,created,"I_SENDMODE",slot>=16?2:0)&&ok;
    ok=apiSetSendValue(tr,0,created,"I_MIDIFLAGS",31)&&ok;
  }
  ok=apiSetSendValue(tr,0,created,"I_SLOT_HINT",slot)&&ok;
  if(!ok){apiRemoveSend(tr,0,created);routeNotice("Could not configure send");return false;}
  if(oldNow>=0&&!apiRemoveSend(tr,0,oldNow)){
    apiRemoveSend(tr,0,created);routeNotice("Could not replace send");return false;
  }
  const int index=created-(oldNow>=0&&oldNow<created?1:0);
  if(!apiSetSendValue(tr,0,index,"B_MUTE",mute)){routeNotice("New send remains muted");return false;}
  return true;
}
// Caller owns the undo block. Preserve per-channel gain, pan and mode when
// changing a destination; validate each route against the live graph.
static bool setRouteDestination(MediaTrack* tr,int slot,MediaTrack* dest){
  if(!routeValid(tr))return false;
  const auto peers=qStructuralTargets(tr);
  if(!setRouteDestinationOne(tr,slot,dest))return false;
  int done=1,skipped=0;
  for(auto* t:peers){
    if(!routeValid(t)||t==dest||(dest&&routeWouldLoop(t,dest)&&nuageSendDest(t,nuageRouteSend(t,slot))!=dest)){
      ++skipped;continue;
    }
    if(setRouteDestinationOne(t,slot,dest))++done;else ++skipped;
  }
  qStructuralNotice("routing",done,skipped);
  return skipped==0;
}
static void confirmRouteMenu(){
  if(!routeMenuValid()){closeRouteMenu();return;}
  const RouteMenu& m=g_routeMenu;const RouteOption choice=m.options[m.selected];
  MediaTrack* tr=m.track;const int slot=m.slot,rack=m.rack,panel=m.panel,strip=m.strip;
  closeRouteMenu();
  if(rack==PanOutputMenuRack){if(!setPanConfig(tr,surroundPanFX(tr),true,choice.input))routeNotice("Panner output layout unavailable");redrawNuageRacks();return;}
  if(rack==RackStrip){selectStrip(tr,slot,choice.fxName);return;}
  if(rack==RackVCA){selectVCAGroup(tr,choice.input);redrawNuageRacks();return;}
  if(rack==RackInserts){
    const int fx=insertFX(tr,slot);
    if(choice.input==-2){openInsertEditor(tr,slot,panel);}
    else if(choice.input==-3){if(fx>=0&&apiFXShow)apiFXShow(tr,fx,1);}
    else if(choice.input==-4)toggleInsert(tr,slot);
    else if(choice.input==-5)addInsert(tr,slot,choice.fxName);
    else if(choice.input==-6)openInsertMenu(panel,strip,slot,true);
    else if(choice.input==-7)replaceInsert(tr,slot,choice.fxName);
    else if(choice.input==-8)removeInsert(tr,slot);
    return;
  }
  if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(nullptr);
  if(rack==RackRouting&&slot==0){
    if(!apiSetVal||!apiSetVal(tr,"I_RECINPUT",choice.input))routeNotice("Could not set input");
  }else setRouteDestination(tr,logicalRouteSlot(rack,slot),choice.dest);
  if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(nullptr,"ReaNuage routing",-1);
  redrawNuageRacks();
}
static void toggleRouteMute(MediaTrack* tr,int slot){
  const int send=nuageRouteSend(tr,slot);
  if(!auxSendValid(tr,send)||!apiToggleSendUIMute)return;
  if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(nullptr);
  const auto peers=qSendPeers(tr,slot,send,"B_MUTE");
  const bool next=auxValue(tr,send,"B_MUTE",0)<.5;
  if(apiToggleSendUIMute(tr,sendUIIndex(tr,send)))
    for(const auto& x:peers)if((auxValue(x.track,x.send,"B_MUTE",0)>=.5)!=next)
      apiToggleSendUIMute(x.track,sendUIIndex(x.track,x.send));
  if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(nullptr,"ReaNuage output mute",-1);
  redrawNuageRacks();
}
struct RouteMenuLayout{int x=0,y=0,w=0,row=0,count=0;};
static RouteMenuLayout routeMenuLayout(int width,int height){
  RouteMenuLayout l;
  l.row=std::max(15,(int)std::lround(height*23.0/768.0));
  l.w=std::min(width-8,std::max(220,width/4));
  l.x=std::clamp(g_routeMenu.strip*width/8+4,4,std::max(4,width-l.w-4));
  l.count=std::min((int)g_routeMenu.options.size(),std::max(1,(height-16)/l.row));
  const int want=(int)std::lround((rackHeaderTop(g_routeMenu.rack)+20+(g_routeMenu.rack==RackInserts?g_routeMenu.slot%8:g_routeMenu.slot)*21+19)*height/768.0);
  l.y=std::clamp(want,4,std::max(4,height-l.count*l.row-4));
  g_routeMenu.first=std::clamp(g_routeMenu.first,0,std::max(0,(int)g_routeMenu.options.size()-l.count));
  if(g_routeMenu.selected<g_routeMenu.first)g_routeMenu.first=g_routeMenu.selected;
  if(g_routeMenu.selected>=g_routeMenu.first+l.count)g_routeMenu.first=g_routeMenu.selected-l.count+1;
  return l;
}
static bool routeMenuClick(int panel,int x,int y,int width,int height){
  if(!g_routeMenu.open)return false;
  if(!routeMenuValid()){closeRouteMenu();return true;}
  if(panel==g_routeMenu.panel){
    auto l=routeMenuLayout(width,height);
    if(x>=l.x&&x<l.x+l.w&&y>=l.y&&y<l.y+l.row*l.count){
      g_routeMenu.selected=g_routeMenu.first+(y-l.y)/l.row;
      confirmRouteMenu();return true;
    }
  }
  closeRouteMenu();return true;
}
static int routeSlotHit(int y,int height){
  if(g_openRack!=RackRouting||height<1)return -1;
  auto Y=[height](int p){return (int)std::lround(p*height/768.0);};
  for(int slot=0;slot<9;++slot){const int start=rackHeaderTop(RackRouting)+20+slot*21;
    if(y>=Y(start)&&y<Y(start+19))return slot;}
  return -1;
}

static bool pathSwitchAvailable(MediaTrack* tr){
  return routeValid(tr)&&!isSurfaceMaster(tr)&&apiGetVal&&apiSetVal;
}
static bool pathSwitchState(MediaTrack* tr,bool main){
  return pathSwitchAvailable(tr)&&apiGetVal(tr,main?"B_MAINSEND":"B_PHASE")>.5;
}
static void pressPath(MediaTrack* tr,bool main){
  if(!pathSwitchAvailable(tr))return;
  const char* key=main?"B_MAINSEND":"B_PHASE";
  const double next=pathSwitchState(tr,main)?0.:1.;
  const auto peers=qStructuralTargets(tr);
  apiSetVal(tr,key,next);
  for(auto* peer:peers)if(pathSwitchAvailable(peer))apiSetVal(peer,key,next);
  redrawNuageRacks();
}
static std::string vcaGroupName(int);
static int vcaGroup(MediaTrack*);
static Param getInlineRouting(MediaTrack* tr,bool pathPage=true){
  if(pathPage&&g_routingPage==1)return {"VCA GROUP",vcaGroupName(vcaGroup(tr)),0.};
  if(isAltHeld())return {"MAIN/PARENT",pathSwitchAvailable(tr)?(pathSwitchState(tr,true)?"ON":"OFF"):"--",pathSwitchState(tr,true)?1.:0.};
  const int fx=trimFX(tr);
  return fx>=0&&apiFXNormalized?trimRead(tr,fx,"TRIM"):Param{"TRIM","--",0.};
}
static void changePath(MediaTrack* tr,int ticks){
  if(!routeValid(tr)||isAltHeld()||!apiFXNormalized)return;
  const int fx=trimFX(tr);
  if(fx>=0)qFXWrite(tr,fx,0,clamp01(apiFXNormalized(tr,fx,0)+ticks*(isShiftHeld()?.1:.5)/48.));
}

// Response math synchronized with Channel Strip Source/EQCore.h and cutStages.
namespace nuageCurve {
constexpr int bands=4, channels=16;
constexpr double pi=3.14159265358979323846;
enum class Type { Bell, LowShelf, HighShelf, HighPass, LowPass };
struct Band {bool enabled=false; double hz=1000, db=0, q=.707; Type type=Type::Bell;};
struct Coeff {double b0=1,b1=0,b2=0,a1=0,a2=0;};
inline Coeff design(Band p,double sr,double nativeBW=-1.) {
 if(!p.enabled) return {};
 sr=std::max(sr,1000.0); const double f=std::clamp(p.hz,10.0,sr*.49), q=std::clamp(p.q,.0001,100000.0), A=std::pow(10.,std::clamp(p.db,-24.,24.)/40.), w=2*pi*f/sr,c=std::cos(w),s=std::sin(w); double alpha=s/(2*q);
 if(nativeBW>=0.){
   const double bw=std::max(.01,nativeBW);
   if(p.type==Type::LowShelf||p.type==Type::HighShelf){const double slope=std::clamp(1./(bw*bw),.01,1.2);alpha=.5*s*std::sqrt(std::max(0.,(A+1./A)*(1./slope-1.)+2.));}
   else alpha=s*std::sinh(.34657359027997265*bw*(w>=pi/2?pi/2:w/s));
 }
 double b0,b1,b2,a0,a1,a2;
 switch(p.type){
 case Type::Bell: b0=1+alpha*A;b1=-2*c;b2=1-alpha*A;a0=1+alpha/A;a1=-2*c;a2=1-alpha/A;break;
 case Type::HighPass: b0=(1+c)/2;b1=-(1+c);b2=b0;a0=1+alpha;a1=-2*c;a2=1-alpha;break;
 case Type::LowPass: b0=(1-c)/2;b1=1-c;b2=b0;a0=1+alpha;a1=-2*c;a2=1-alpha;break;
 case Type::LowShelf:{const double t=2*std::sqrt(A)*alpha;b0=A*((A+1)-(A-1)*c+t);b1=2*A*((A-1)-(A+1)*c);b2=A*((A+1)-(A-1)*c-t);a0=(A+1)+(A-1)*c+t;a1=-2*((A-1)+(A+1)*c);a2=(A+1)+(A-1)*c-t;break;}
 default:{const double t=2*std::sqrt(A)*alpha;b0=A*((A+1)+(A-1)*c+t);b1=-2*A*((A-1)+(A+1)*c);b2=A*((A+1)+(A-1)*c-t);a0=(A+1)-(A-1)*c+t;a1=2*((A-1)-(A+1)*c);a2=(A+1)-(A-1)*c-t;break;}
 }
 return {b0/a0,b1/a0,b2/a0,a1/a0,a2/a0};
}
inline double response(Coeff c,double hz,double sr){auto z=std::polar(1.,-2*pi*std::min(hz,sr*.499)/sr);auto z2=z*z;return 20*std::log10(std::max(1e-12,std::abs((c.b0+c.b1*z+c.b2*z2)/(1.+c.a1*z+c.a2*z2))));}
inline void approach(Coeff& a,const Coeff& b,double t){a.b0+=(b.b0-a.b0)*t;a.b1+=(b.b1-a.b1)*t;a.b2+=(b.b2-a.b2)*t;a.a1+=(b.a1-a.a1)*t;a.a2+=(b.a2-a.a2)*t;}
struct State {double x1=0,x2=0,y1=0,y2=0;double tick(double x,Coeff c){double y=c.b0*x+c.b1*x1+c.b2*x2-c.a1*y1-c.a2*y2;x2=x1;x1=x;y2=y1;y1=y;return y;}};
inline double xToHz(double x){return 20.*std::pow(1000.,std::clamp(x,0.,1.));}
inline double hzToX(double hz){return std::clamp(std::log(std::max(20.,hz)/20.)/std::log(1000.),0.,1.);}
}

static std::array<nuageCurve::Coeff,4> cutStages(bool on,bool highPass,double hz,double sr,int choice){
  std::array<nuageCurve::Coeff,4> c{};if(!on)return c;
  sr=std::max(1000.,sr);hz=std::clamp(hz,10.,sr*.49);
  const int orders[]={1,2,4,6,8};const int n=orders[std::clamp(choice,0,4)];
  if(n==1){const double k=std::tan(nuageCurve::pi*hz/sr),a=(k-1)/(k+1),b=highPass?1/(1+k):k/(1+k);c[0]={b,highPass?-b:b,0,a,0};return c;}
  for(int i=0;i<n/2;++i){const double q=1/(2*std::cos(nuageCurve::pi*(2*i+1)/(2*n)));
   c[i]=nuageCurve::design({true,hz,0,q,highPass?nuageCurve::Type::HighPass:nuageCurve::Type::LowPass},sr);}
  return c;
 }

static double nuageGraphValue(MediaTrack* tr,int fx,int param,double fallback,double lo,double hi,double skew=1.0){
  if(param<0||!apiFXNormalized)return fallback;
  if(surfaceReaEQ(tr,fx)&&reaGainParam(param))return reaNormToDB(nativeFXNormalized(tr,fx,param));
  if(surfaceReaEQ(tr,fx)&&param<18&&param%3==2){char b[64]{};if(apiFXFormatted&&apiFXFormatted(tr,fx,param,b,sizeof(b))){double oct=std::strtod(b,nullptr);if(oct>=0){double a=std::pow(2.,std::max(.0001,oct)*.5);return a/(a*a-1.);}}return fallback;}
  if(apiFXParam){
    double mn=0,mx=0;const double raw=apiFXParam(tr,fx,param,&mn,&mx);
    if((mn<-.0001||mx>1.0001)&&std::isfinite(raw))return raw;
  }
  if(apiFXFormatted){
    char buf[100]{};if(apiFXFormatted(tr,fx,param,buf,sizeof(buf))){
      char* end=nullptr;const double raw=std::strtod(buf,&end);
      if(end!=buf&&std::isfinite(raw)){
        const std::string suffix(end);
        return raw*(suffix.find("kHz")!=std::string::npos||suffix.find("KHz")!=std::string::npos?1000.:1.);
      }
    }
  }
  return lo+(hi-lo)*std::pow(clamp01(apiFXNormalized(tr,fx,param)),1./skew);
}
// ReaEQ enforces a minimum editor height. Do not force its children.
static void resizeFocusEQEditor(HWND w,int x,int y,int width,int height){
 if(!IsWindow(w))return;
 MINMAXINFO limits{};SendMessage(w,WM_GETMINMAXINFO,0,reinterpret_cast<LPARAM>(&limits));
 width=std::max(width,(int)limits.ptMinTrackSize.x);
 height=std::max(height,(int)limits.ptMinTrackSize.y);
 SetWindowPos(w,HWND_TOP,x,y,width,height,SWP_NOACTIVATE);
}
struct FocusEQWindow {SelectionIdentity track;GUID guid{};HWND hwnd=nullptr;RECT original{};RECT requested{};bool owned=false;DWORD opened=0;};
static FocusEQWindow focusEQWindow[2];
static void closeFocusEQ(int u){
 auto& a=focusEQWindow[u];auto* t=a.track.get();
 if(t&&apiFXGUID&&apiFXShow)for(int f:stripAllFX(t)){const GUID* g=apiFXGUID(t,f);if(g&&!std::memcmp(g,&a.guid,sizeof(GUID))){
   if(a.owned)apiFXShow(t,f,2);
   else if(a.hwnd&&IsWindow(a.hwnd)&&a.original.right>a.original.left)resizeFocusEQEditor(a.hwnd,a.original.left,a.original.top,a.original.right-a.original.left,a.original.bottom-a.original.top);
   break;
 }}
 a=FocusEQWindow{};
}
// Shared native EQ Focus geometry, in 768-high design coordinates.
static RECT focusEQBounds(int width,int height){
 auto Y=[height](int n){return (int)std::lround(n*height/768.);};
 int cw=std::min(width*3/4,Y(840)),cx=(width-cw)/2;
 return RECT{cx,Y(275),cx+cw,Y(655)};
}
static void serviceFocusEQ(){
 if(!g_autoFocusEQEditor){
   // Close only editors opened by this focus session; restore a manually
   // opened editor's original position instead of closing it.
   for(int u=0;u<2;++u)if(focusEQWindow[u].track.track)closeFocusEQ(u);
   return;
 }
 if(!PluginEdit::floating||!apiFXShow||!apiFXGUID)return;
 for(int u=0;u<2;++u){
  auto& a=focusEQWindow[u];auto* t=unitFocusTrack(u);
  int fx=t&&unitFocused(u)&&(g_unitFocus[u].rack==RackEQ||g_unitFocus[u].rack==RackPre)&&!PluginEdit::active(u)?channelEQFX(t):-1;
  const GUID* g=surfaceReaEQ(t,fx)?apiFXGUID(t,fx):nullptr;
  if(!g||!g_windows[u]||!IsWindowVisible(g_windows[u])){if(a.track.track)closeFocusEQ(u);continue;}
  if(a.track.get()!=t||std::memcmp(g,&a.guid,sizeof(GUID))){
   GUID id=*g;closeFocusEQ(u);a.track.set(t);a.guid=id;a.hwnd=PluginEdit::floating(t,fx);a.owned=!a.hwnd;a.opened=GetTickCount();
   if(a.hwnd)GetWindowRect(a.hwnd,&a.original);else apiFXShow(t,fx,3);
  }
  HWND w=PluginEdit::floating(t,fx);if(!w)continue;
  if(a.hwnd!=w){a.hwnd=w;a.requested={};a.opened=GetTickCount();if(!a.owned)GetWindowRect(w,&a.original);}
  if(GetTickCount()-a.opened<150)continue;
  RECT rc{};GetClientRect(g_windows[u],&rc);int width=rc.right,height=rc.bottom;
  const RECT bounds=focusEQBounds(width,height);
  POINT pt{bounds.left,bounds.top};ClientToScreen(g_windows[u],&pt);
  int ww=bounds.right-bounds.left,hh=bounds.bottom-bounds.top;if(ww<100||hh<100)continue;
  RECT desired{pt.x,pt.y,pt.x+ww,pt.y+hh};
  // Do not continually fight a minimum size enforced by ReaEQ.
  if(!EqualRect(&a.requested,&desired)){
   a.requested=desired;
   resizeFocusEQEditor(w,pt.x,pt.y,ww,hh);
  }
 }
}
// Use the same cached premultiplied raster in both display backends.
static bool evoArt(HDC dc,const char* name,int x,int y,int w,int h,int step=-1,int cropH=0){
  if(w<1||h<1)return false;
  EvoArt::initialize(g_dll);
  if(g_gpuPaintPanel>=0){
    if(!g_gpuRecording)return EvoArt::get(name)!=nullptr;
    return g_gpu[g_gpuPaintPanel].addBitmap(EvoArt::raster(name,w,h,step,cropH),x,y,w,h,NuageGPU::bounds(x,y,w,h));
  }
  return EvoArt::draw(dc,name,x,y,w,h,step,cropH);
}
static bool evoArtRegion(HDC dc,const char* name,int sx,int sy,int sw,int sh,int x,int y,int w,int h){
  if(w<1||h<1||sw<1||sh<1||w>2048||h>2048)return false;
  EvoArt::initialize(g_dll);
  const auto* im=EvoArt::get(name);if(!im||sx<0||sy<0||sx+sw>im->w||sy+sh>im->h)return false;
  const std::string id=std::string(name)+"#"+std::to_string(sx)+","+std::to_string(sy)+","+std::to_string(sw)+","+std::to_string(sh);
  const EvoArt::Key key{id,w,h,-1,0};
  auto it=EvoArt::rasterCache.find(key);
  if(it==EvoArt::rasterCache.end()){
    if(EvoArt::rasterCache.size()>=192){EvoArt::rasterCache.clear();EvoArt::gdiCache.clear();}
    auto pixels=std::make_shared<std::vector<uint32_t>>(size_t(w)*h);
    for(int j=0;j<h;++j)for(int k=0;k<w;++k)(*pixels)[size_t(j)*w+k]=ThemeArt::premultiply(im->pixel(sx+k*sw/w,sy+j*sh/h));
    it=EvoArt::rasterCache.emplace(key,pixels).first;
  }
  if(g_gpuPaintPanel>=0){if(!g_gpuRecording)return true;return g_gpu[g_gpuPaintPanel].addBitmap(it->second,x,y,w,h,NuageGPU::bounds(x,y,w,h));}
  BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
  return StretchDIBits(dc,x,y,w,h,0,0,w,h,it->second->data(),&info,DIB_RGB_COLORS,SRCCOPY)!=GDI_ERROR;
}
static void paintNuageEQGraph(HDC dc,MediaTrack* tr,int fx,int x,int y,int w,int h,bool preOnly=false,bool evoSkin=false,bool channelMode=false,bool externalPlot=false){
  if(w<8||h<8)return;
  const COLORREF bg=rgb(17,21,24),grid=rgb(43,51,56),zero=rgb(65,78,70);
  if(!externalPlot)rect(dc,x,y,w,h,bg);
  int gx=x+3,gy=y+3,gw=w-6,gh=h-6;
  const double range=channelMode?20.:24.;
  auto hzToX=[&](double hz){return channelMode?clamp01(std::log(std::max(10.,hz)/10.)/std::log(2000.)):nuageCurve::hzToX(hz);};
  auto xToHz=[&](double n){return channelMode?10.*std::pow(2000.,clamp01(n)):nuageCurve::xToHz(n);};
  if(channelMode){
    const auto frame=EvoChannel::fit({x,y,w,h},251,203);
    const auto plot=EvoChannel::sub(frame,251,203,27,19,192,161);
    evoArt(dc,"ILP2 ChannelMode EQ Background.png",frame.x,frame.y,frame.w,frame.h);
    gx=plot.x;gy=plot.y;gw=plot.w;gh=plot.h;
  }
  if(gw<2||gh<2)return;
  const bool skinned=channelMode?evoArt(dc,"ILP2 EQ background.png",gx,gy,gw,gh):evoSkin&&evoArt(dc,"ILP2 EQ background small.bmp",gx,gy,gw,gh);
  if(!skinned&&!externalPlot)for(double hz:{20.,100.,1000.,10000.,20000.}){
    const int xx=gx+(int)std::lround(hzToX(hz)*(gw-1));
    line(dc,xx,gy,xx,gy+gh-1,grid);
  }
  if(!skinned&&!externalPlot)for(int db=-int(range);db<=int(range);db+=channelMode?5:12){
    const int yy=gy+(int)std::lround((.5-db/(range*2.))*(gh-1));
    line(dc,gx,yy,gx+gw-1,yy,db==0?zero:grid);
  }
  const int pf=channelPreFX(tr);
  if(!tr||(preOnly?pf<0:fx<0&&pf<0)){label(dc,preOnly?"NO PRE":"NO EQ",x,y,w,h,10,rgb(103,118,128),true);return;}
  const double sr=airEQSampleRate();
  const double freqSkew=std::log(.5)/std::log((632.4555-20.)/19980.);
  auto val=[&](const char* name,double fallback,double lo,double hi,double skew=1.){
    return nuageGraphValue(tr,pf,preParam(tr,pf,name),fallback,lo,hi,skew);
  };
  auto on=[&](const char* name){
    const int p=preParam(tr,pf,name);
    return p>=0&&apiFXNormalized&&apiFXNormalized(tr,pf,p)>=.5;
  };
  std::array<nuageCurve::Coeff,12> c{};
  const bool fxOn=fx>=0&&(!apiFXGetEnabled||apiFXGetEnabled(tr,fx));
  const bool preOn=pf>=0&&(!apiFXGetEnabled||apiFXGetEnabled(tr,pf));
  // Native ReaEQ has six bands, including its own cut resonance.
  // Read the bandwidth in octaves, not the old plug-in Q parameter.
  const int nativeFX=surfaceReaEQ(tr,fx)?fx:surfaceReaEQ(tr,pf)?pf:-1;
  if(nativeFX>=0){
    if(!apiFXGetEnabled||apiFXGetEnabled(tr,nativeFX))for(int b=preOnly?4:0;b<6;++b){
      if(reaConfig(tr,nativeFX,"BANDENABLED",b)<=0)continue;
      const int ty=reaActualType(tr,nativeFX,b);
      using T=nuageCurve::Type;T shape=T::Bell;
      switch(ty){case 0:shape=T::HighPass;break;case 1:shape=T::LowShelf;break;case 2:shape=T::Bell;break;case 4:shape=T::HighShelf;break;case 5:shape=T::LowPass;break;default:continue;}
      const double hz=nuageGraphValue(tr,nativeFX,b*3,1000,20,24000);
      const double gain=b<4?reaNormToDB(nativeFXNormalized(tr,nativeFX,b*3+1)):0.;
      char buf[64]{};double bw=1.;
      if(apiFXFormatted&&apiFXFormatted(tr,nativeFX,b*3+2,buf,sizeof(buf))){char* end=nullptr;double v=std::strtod(buf,&end);if(end!=buf&&std::isfinite(v)&&v>=0.)bw=v;}
      c[b]=nuageCurve::design({true,hz,gain,.707,shape},sr,bw);
    }
  }else{
  if(preOn&&on("Pre Enabled")){
    const int lp=preParam(tr,pf,"Pre Low Cut Slope"),hp=preParam(tr,pf,"Pre High Cut Slope");
    const int ls=lp>=0&&apiFXNormalized?(int)std::lround(apiFXNormalized(tr,pf,lp)*4):1;
    const int hs=hp>=0&&apiFXNormalized?(int)std::lround(apiFXNormalized(tr,pf,hp)*4):1;
    const auto lc=cutStages(on("Pre Low Cut Enabled"),true,val("Pre Low Cut",20,20,20000,freqSkew),sr,ls);
    const auto hc=cutStages(on("Pre High Cut Enabled"),false,val("Pre High Cut",20000,20,20000,freqSkew),sr,hs);
    for(int j=0;j<4;++j){c[j]=lc[j];c[4+j]=hc[j];}
  }
  if(!preOnly&&fxOn&&nuageEQGlobalOn(tr,fx))for(int band=0;band<4;++band){
    const int tp=nuageEQParam(tr,fx,band,"Type");
    const int type=tp>=0&&apiFXNormalized?(int)std::lround(apiFXNormalized(tr,fx,tp)*2):0;
    const auto shape=type==0?nuageCurve::Type::Bell:type==1?(band==0?nuageCurve::Type::LowShelf:nuageCurve::Type::HighShelf):(band==0?nuageCurve::Type::HighPass:nuageCurve::Type::LowPass);
    c[8+band]=nuageCurve::design({nuageEQBandOn(tr,fx,band),
      nuageGraphValue(tr,fx,nuageEQParam(tr,fx,band,"Frequency"),1000,20,20000,freqSkew),
      nuageGraphValue(tr,fx,nuageEQParam(tr,fx,band,"Gain"),0,-24,24),
      nuageGraphValue(tr,fx,nuageEQParam(tr,fx,band,"Q"),.707,.1,10,.45),shape},sr);
  }
  }
  // Recompute only when the actual coefficients, sample rate or graph
  // resolution change. Limit sampling to 512 points even on wide displays.
  struct CurveCache {std::array<nuageCurve::Coeff,12> coeff{};double sr=0.;int count=0;std::vector<double> samples;};
  static std::map<std::tuple<MediaTrack*,int,bool>,CurveCache> caches;
  if(caches.size()>64)caches.clear();
  auto& cache=caches[{tr,preOnly?-2:fx,channelMode}];
  const int n=std::min(gw,512);
  bool changed=cache.count!=n||cache.sr!=sr;
  for(size_t j=0;j<c.size()&&!changed;++j){
    const auto& a=c[j];const auto& b=cache.coeff[j];
    changed=a.b0!=b.b0||a.b1!=b.b1||a.b2!=b.b2||a.a1!=b.a1||a.a2!=b.a2;
  }
  if(changed){
    cache.coeff=c;cache.sr=sr;cache.count=n;cache.samples.resize(n);
    for(int i=0;i<n;++i){
      const double hz=xToHz((double)i/(n-1));double db=0;
      for(const auto& k:c)if(k.b0!=1.||k.b1!=0.||k.b2!=0.||k.a1!=0.||k.a2!=0.)
        db+=nuageCurve::response(k,hz,sr);
      cache.samples[i]=.5-std::clamp(db,-range,range)/(2.*range);
    }
  }
  if(g_gpuPaintPanel>=0){
    std::vector<D2D1_POINT_2F> path;path.reserve(n);
    for(int i=0;i<n;++i)path.push_back(D2D1::Point2F(float(gx+i*(gw-1.)/(n-1)),float(gy+cache.samples[i]*(gh-1))));
    const COLORREF accent=rgb(255,224,55);
    if(g_gpu[g_gpuPaintPanel].addCurve(path,NuageGPU::bounds(gx,gy,gw,gh),
        mixColor(accent,rgb(240,240,240),.25),1.2f,!externalPlot,mixColor(bg,accent,.34),float(gy+gh/2)))return;
    // Allocation/geometry failure: draw the same graph into the GDI backdrop.
  }
  std::vector<POINT> points;points.reserve(n+2);
  for(int i=0;i<n;++i)points.push_back({gx+(LONG)std::lround(i*(gw-1.)/(n-1)),gy+(LONG)std::lround(cache.samples[i]*(gh-1))});
  // Batched GDI path instead of hundreds of individual line/pen selections.
  points.push_back({gx+gw-1,gy+gh/2});points.push_back({gx,gy+gh/2});
  const COLORREF accent=rgb(255,224,55);
  auto oldBrush=SelectObject(dc,cachedBrush(mixColor(bg,accent,.34)));
  auto oldPen=SelectObject(dc,GetStockObject(NULL_PEN));
  if(!externalPlot)Polygon(dc,points.data(),(int)points.size());
  SelectObject(dc,oldBrush);SelectObject(dc,cachedPen(mixColor(accent,rgb(240,240,240),.25),1));
  Polyline(dc,points.data(),n);SelectObject(dc,oldPen);
}
// Each parameter has one recessed slot, a full-width proportional fill,
 // and transparent foreground text. The label never reserves bar travel.
static void slotText(HDC dc,const std::string& value,int x,int y,int w,int h,int px,COLORREF ink,bool right=false){
  if(w<1||h<1||value.empty())return;
  if(g_gpuPaintPanel>=0){g_gpu[g_gpuPaintPanel].addText(value,x,y,w,h,px,ink,right?2:1);return;}
  auto old=SelectObject(dc,cachedFont(px,false));SetBkMode(dc,TRANSPARENT);SetTextColor(dc,ink);
  RECT r{x,y,x+w,y+h};
  DrawTextA(dc,value.c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX|(right?DT_RIGHT:DT_LEFT));
  SelectObject(dc,old);
}
static bool themeArt(HDC dc,const char* name,int x,int y,int w,int h,COLORREF tint=CLR_INVALID,int clipX=0,int clipW=0){
  if(w<1||h<1)return false;
  const bool clipped=clipW>0;
  if(g_gpuPaintPanel>=0){
    if(!g_gpuRecording)return ThemeArt::get(name)!=nullptr;
    return g_gpu[g_gpuPaintPanel].addBitmap(ThemeArt::raster(name,w,h,tint),x,y,w,h,clipped?NuageGPU::bounds(clipX,y+1,clipW,std::max(0,h-2)):NuageGPU::bounds(x,y,w,h));
  }
  if(clipped){const int saved=SaveDC(dc);if(!saved)return false;IntersectClipRect(dc,clipX,y+1,clipX+clipW,y+h-1);
    const bool ok=ThemeArt::draw(dc,name,x,y,w,h,tint);RestoreDC(dc,saved);return ok;}
  return ThemeArt::draw(dc,name,x,y,w,h,tint);
}
static void paintSlotFill(HDC dc,const Param& p,int x,int y,int w,int h,bool bipolar,bool on,COLORREF accent,bool sendAsset=false){
  if(w<2||h<2)return;
  const COLORREF base=themeColor("col_main_bg2",rgb(52,57,63)),bg=shade(base,-20);
  const char* emptyAsset=sendAsset?"mcp_sendlist_empty.png":"mcp_fxlist_empty.png";
  const char* activeAsset=sendAsset?(on?"mcp_sendlist_norm.png":"mcp_sendlist_mute.png"):(on?"mcp_fxlist_norm.png":"mcp_fxlist_byp.png");
  const bool themed=themeArt(dc,emptyAsset,x,y,w,h);
  if(!themed)consoleSlot(dc,x,y,w,h,bg,shade(base,-31));
  if(p.value!="--"){
    const int pos=std::clamp((int)std::lround(clamp01(p.norm)*(w-2)),0,w-2),origin=bipolar?(w-2)/2:0;
    const COLORREF fill=mixColor(bg,accent,on?.82:.10);
    const int l=std::max(1,1+std::min(pos,origin)),r=std::min(w-1,1+std::max(pos,origin));
    if(r>l&&!themeArt(dc,activeAsset,x,y,w,h,fill,x+l,r-l))rect(dc,x+l,y+1,r-l,h-2,fill);
    if(bipolar)line(dc,x+1+origin,y+1,x+1+origin,y+h-1,shade(bg,45));
  }
  if(!themed)consoleOutline(dc,x,y,w,h,shade(base,-9),3);
}
static void paintEQSlider(HDC dc,const Param& p,int x,int y,int w,int h,bool bipolar,bool on,int fontSize,COLORREF accent=rgb(35,140,35),const std::string& name="",bool sendAsset=false){
  paintSlotFill(dc,p,x,y,w,h,bipolar,on,accent,sendAsset);
  const COLORREF base=themeColor("col_main_bg2",rgb(52,57,63)),bg=shade(base,-20);
  const COLORREF inkBase=mixColor(themeColor("col_main_text2",contrastInk(bg)),contrastInk(bg),.84);
  const COLORREF ink=on?inkBase:mixColor(inkBase,bg,.20);
  if(name.empty())slotText(dc,p.value,x+3,y,w-6,h,fontSize,ink,true);
  else{
    const int valueW=std::min(w-6,std::max(w*42/100,(int)p.value.size()*fontSize*55/100+4));
    slotText(dc,name,x+3,y,w-valueW-8,h,fontSize,ink);
    slotText(dc,p.value,x+w-valueW-3,y,valueW,h,fontSize,ink,true);
  }
}
static int eqFieldTop(int field){return field*NuageEQFieldH;}
static int eqFieldHeight(int field){return field==0?NuageEQFieldH:NuageEQFieldH-1;}
struct EQSliderDrag {HWND hwnd=nullptr;MediaTrack* track=nullptr;int panel=0,strip=0,fx=-1,band=0,x=0;bool freq=false,undo=false;double start=0;int rack=RackEQ;MediaTrack* dest=nullptr;bool q=false;int stripParam=-1;std::string profileId;bool focusStrip=false;};
static bool beginStripBody(HWND hwnd,int panel,int px,int py,bool focus);
static EQSliderDrag g_eqDrag;
static void finishEQDrag(bool release=true){
  if(!g_eqDrag.hwnd)return;
  const HWND hwnd=g_eqDrag.hwnd;const bool undo=g_eqDrag.undo;g_eqDrag=EQSliderDrag{};
  if(undo&&apiUndoEnd)apiUndoEnd(nullptr,"ReaNuage rack adjustment",-1);
  if(release&&GetCapture()==hwnd)ReleaseCapture();
  redrawNuageRacks();
}
static bool eqDragValid(){
  if(!g_eqDrag.hwnd||!routeValid(g_eqDrag.track))return false;
  if(g_eqDrag.focusStrip)return unitFocused(g_eqDrag.panel)&&g_unitFocus[g_eqDrag.panel].rack==RackStrip&&unitFocusTrack(g_eqDrag.panel)==g_eqDrag.track&&stripModuleFX(g_eqDrag.track,g_eqDrag.band)==g_eqDrag.fx;
  if(g_openRack!=g_eqDrag.rack||trackAt(g_bank+g_eqDrag.panel*8+g_eqDrag.strip)!=g_eqDrag.track)return false;
  if(g_eqDrag.rack==RackEQ)return channelEQFX(g_eqDrag.track)==g_eqDrag.fx;
  if(g_eqDrag.rack==RackPre)return trimFX(g_eqDrag.track)==g_eqDrag.fx&&!g_eqDrag.profileId.empty()&&stripGuid(g_eqDrag.track,g_eqDrag.fx)==g_eqDrag.profileId;
  if(g_eqDrag.rack==RackStrip)return stripModuleFX(g_eqDrag.track,g_eqDrag.band)==g_eqDrag.fx;
  const int send=nuageRouteSend(g_eqDrag.track,logicalRouteSlot(g_eqDrag.rack,g_eqDrag.band));
  return g_eqDrag.dest&&nuageSendDest(g_eqDrag.track,send)==g_eqDrag.dest;
}
static bool beginEQSlider(HWND hwnd,int panel,int px,int py,int width,int height){
  if(g_openRack!=RackEQ||width<=0||height<=0||px<0||px>=width||panel<0||panel>1)return false;
  auto Y=[height](int v){return (int)std::lround(v*height/768.0);};
  const int top=rackHeaderTop(RackEQ)+20+NuageEQGraphH;
  int band=-1;
  int field=-1;
  for(int i=0;i<4;++i)for(int j=0;j<4;++j){const int start=top+i*NuageEQBandH+eqFieldTop(j);if(py>=Y(start)&&py<Y(start+eqFieldHeight(j))){band=3-i;field=j;break;}}
  if(band<0)return false;
  int strip=0;while(strip<7&&px>=(strip+1)*width/8)++strip;
  MediaTrack* tr=trackAt(g_bank+panel*8+strip);
  const int fx=channelEQFX(tr);
  if(fx<0||!apiFXNormalized||!apiFXSetNormalized)return true;
  const int x=strip*width/8,w=(strip+1)*width/8-x;
  if(px<x+4||px>=x+w-4)return true;
  if(field==0){
    const int p=nuageEQParam(tr,fx,band,"Enabled");
    if(p>=0){if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(nullptr);
      qFXWrite(tr,fx,p,nuageEQBandOn(tr,fx,band)?0.:1.,true);
      if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(nullptr,"ReaNuage EQ band",-1);}
    redrawNuageRacks();return true;
  }
  const bool freq=field==2,q=field==3;
  const int p=nuageEQParam(tr,fx,band,q?"Q":freq?"Frequency":"Gain");if(p<0)return true;
  finishEQDrag();
  g_eqDrag={hwnd,tr,panel,strip,fx,band,px,freq,false,clamp01(apiFXNormalized(tr,fx,p))};g_eqDrag.q=q;
  SetCapture(hwnd);return true;
}
static void updateEQDrag(int px){
  if(!eqDragValid()){finishEQDrag();return;}
  const bool sendMode=g_eqDrag.rack==RackSends||g_eqDrag.rack==RackCues;
  const int p=sendMode?-1:g_eqDrag.rack==RackPre?0:g_eqDrag.rack==RackStrip?g_eqDrag.stripParam:nuageEQParam(g_eqDrag.track,g_eqDrag.fx,g_eqDrag.band,g_eqDrag.q?"Q":g_eqDrag.freq?"Frequency":"Gain");
  if(!sendMode&&p<0){finishEQDrag();return;}
  if(px==g_eqDrag.x&&!g_eqDrag.undo)return;
  if(!g_eqDrag.undo&&apiUndoBegin&&apiUndoEnd){apiUndoBegin(nullptr);g_eqDrag.undo=true;}
  const double span=(GetKeyState(VK_SHIFT)&0x8000)?800.:160.;
  double v=clamp01(g_eqDrag.start+(px-g_eqDrag.x)/span);
  const auto* model=g_eqDrag.rack==RackStrip?stripModel(g_eqDrag.track,g_eqDrag.band):nullptr;
  const auto* response=model?model->param(g_eqDrag.profileId):nullptr;
  if(g_eqDrag.rack==RackStrip&&model&&(!response||stripParam(g_eqDrag.track,g_eqDrag.fx,response)!=p)){finishEQDrag();return;}
  if(response&&response->choices>1)v=std::clamp((int)std::lround(v*(response->choices-1)),response->minChoice,response->choices-1)/(double)(response->choices-1);
  if(sendMode)sendSetNormalized(g_eqDrag.track,logicalRouteSlot(g_eqDrag.rack,g_eqDrag.band),g_eqDrag.freq,v);
  else qFXWrite(g_eqDrag.track,g_eqDrag.fx,p,StripXML::nativePosition(v,response),false,response);
  redrawNuageRacks();
}
struct SendRow {int muteX,preX,nameX,nameW,levelX,levelW;};
static SendRow sendRowGeometry(int x,int w){
  const int controls=std::min(17,std::max(10,w/10)),left=x+4;
  const int remain=std::max(2,w-12-2*controls),name=remain*55/100;
  return {left,left+controls+1,left+2*controls+2,name,left+2*controls+4+name,remain-name};
}
struct StripOrderHit {RECT r{};MediaTrack* tr=nullptr;int role=-1;};
static std::vector<StripOrderHit> g_stripOrderHits[2];
struct StripOrderDrag {HWND hwnd=nullptr;SelectionIdentity track;int panel=-1,role=-1,x=0,y=0;bool move=false,menu=false;};
static StripOrderDrag g_stripOrderDrag;
static const StripOrderHit* stripOrderHit(int panel,int x,int y){
  if(panel<0||panel>1)return nullptr;POINT pt{x,y};
  for(const auto& h:g_stripOrderHits[panel])if(PtInRect(&h.r,pt)&&routeValid(h.tr))return &h;
  return nullptr;
}
static bool startStripOrderDrag(HWND hwnd,int panel,int x,int y){
  auto* hit=stripOrderHit(panel,x,y);if(!hit)return false;
  if(PluginEdit::active(panel)||(!unitFocused(panel)&&g_openRack!=RackStrip)||(unitFocused(panel)&&(g_unitFocus[panel].rack!=RackStrip||unitFocusTrack(panel)!=hit->tr)))return false;
  if(!unitFocused(panel)){RECT b{};GetClientRect(hwnd,&b);int strip=std::clamp(x*8/std::max(1,(int)b.right),0,7);if(trackAt(g_bank+panel*8+strip)!=hit->tr)return false;}
  g_stripOrderDrag={};g_stripOrderDrag.hwnd=hwnd;g_stripOrderDrag.track.set(hit->tr);g_stripOrderDrag.panel=panel;g_stripOrderDrag.role=hit->role;g_stripOrderDrag.x=x;g_stripOrderDrag.y=y;g_stripOrderDrag.menu=x>=hit->r.right-22;
  SetCapture(hwnd);return true;
}
static void finishStripOrderDrag(HWND hwnd,int x,int y,bool cancel){
  const auto drag=g_stripOrderDrag;g_stripOrderDrag={};if(GetCapture()==hwnd)ReleaseCapture();
  if(cancel)return;auto* tr=drag.track.get();if(!routeValid(tr))return;
  const auto* hit=stripOrderHit(drag.panel,x,y);
  if(drag.move||std::abs(x-drag.x)>5||std::abs(y-drag.y)>5){
    if(hit&&hit->tr==tr&&hit->role!=drag.role)reorderStrip(tr,drag.role,hit->role);
    return;
  }
  if(!hit||hit->tr!=tr||hit->role!=drag.role)return;
  if(drag.role==5){
    const int fx=channelEQFX(tr);if(fx<0)return;
    if(drag.menu&&apiFXShow)apiFXShow(tr,fx,3);
    else if(surfaceReaEQ(tr,fx)||RackBypass::active(tr,RackEQ))RackBypass::toggle(tr,RackEQ);
    else{const int p=preParam(tr,fx,"EQ Enabled");if(p>=0&&apiFXNormalized){if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(nullptr);qFXWrite(tr,fx,p,apiFXNormalized(tr,fx,p)<.5?1.:0.,true);if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(nullptr,"ReaNuage EQ enable",-1);}}
  }else{
    const int role=drag.role,fx=stripModuleFX(tr,role);
    if(drag.menu||fx<0){
      RECT r{};GetClientRect(hwnd,&r);const int strip=std::clamp(drag.x*8/std::max(1,(int)r.right),0,7);
      openStripMenu(drag.panel,strip,role);
    }else{if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(nullptr);toggleStrip(tr,role);if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(nullptr,"ReaNuage strip enable",-1);}
  }
  redrawNuageRacks();
}
static bool beginExtraRack(HWND hwnd,int panel,int px,int py,int width,int height){
  const int rack=g_openRack;
  if((rack!=RackPre&&rack!=RackStrip&&rack!=RackSends&&rack!=RackCues&&rack!=RackVCA&&rack!=RackInserts)||panel<0||panel>1||width<=0||height<=0||px<0||px>=width)return false;
  auto Y=[height](int v){return (int)std::lround(v*height/768.0);};
  const int top=rackHeaderTop(rack)+20;
  int strip=0;while(strip<7&&px>=(strip+1)*width/8)++strip;
  MediaTrack* tr=trackAt(g_bank+panel*8+strip);if(!routeValid(tr))return true;
  int slot=-1,sub=0,y0=top;const auto order=rack==RackStrip?stripOrder(tr):std::array<int,6>{{0,1,5,2,3,4}};
  for(int i=0;i<rackSlots(rack);++i){
    const int role=rack==RackStrip?order[i]:i,sy=y0,sh=rackRowHeight(rack,role);y0+=sh;
    if(py>=Y(sy)&&py<Y(sy+sh-2)){slot=role;sub=py-Y(sy);break;}
  }
  if(slot<0)return false;
  const int x=strip*width/8,w=(strip+1)*width/8-x;
  if(rack==RackPre){
    if(slot!=4||px<x+4||px>=x+w-4)return false;
    const int fx=trimFX(tr);if(fx<0||!apiFXNormalized)return false;
    finishEQDrag();g_eqDrag={hwnd,tr,panel,strip,fx,slot,px,false,false,apiFXNormalized(tr,fx,0),rack};
    g_eqDrag.profileId=stripGuid(tr,fx);SetCapture(hwnd);return true;
  }
  if(rack==RackVCA){
    if(slot==0)openVCAMenu(panel,strip);else toggleVCA(tr,slot-1);
    return true;
  }
  if(rack==RackInserts){
    const int logical=(g_insertPage/8)*8+slot,fx=insertFX(tr,logical);
    if(px<x+24&&fx>=0)toggleInsert(tr,logical);
    else if(px>=x+w-24&&fx>=0)openInsertEditor(tr,logical,panel);
    else openInsertMenu(panel,strip,logical);
    return true;
  }
  if(rack==RackStrip){
    if(slot==5)return true;
    const int fx=stripModuleFX(tr,slot);
    if(sub<Y(18)&&(px>=x+w-24||fx<0)){openStripMenu(panel,strip,slot);return true;}
    if(fx<0)return true;
    if(sub<Y(18)){if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(nullptr);toggleStrip(tr,slot);if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(nullptr,"ReaNuage strip enable",-1);redrawNuageRacks();return true;}
    if(!g_stripMode||slot!=g_stripPage)return true;
    beginStripBody(hwnd,panel,px,py,false);return true;
  }
  const auto row=sendRowGeometry(x,w);const int logical=logicalRouteSlot(rack,slot);
  if(rack==RackCues&&sub>=Y(19)){
    const int send=nuageRouteSend(tr,logical);
    if(!auxSendValid(tr,send)){openRouteMenu(panel,strip,slot,rack);return true;}
    const Param p=sendRead(tr,logical,true);
    finishEQDrag();g_eqDrag={hwnd,tr,panel,strip,-1,slot,px,true,false,p.norm,rack,nuageSendDest(tr,send)};
    SetCapture(hwnd);return true;
  }
  if(px<row.preX){toggleRouteMute(tr,logical);return true;}
  if(px<row.nameX){toggleSendPre(tr,logical);return true;}
  if(px<row.levelX){openRouteMenu(panel,strip,slot,rack);return true;}
  const int send=nuageRouteSend(tr,logical);if(!auxSendValid(tr,send)){openRouteMenu(panel,strip,slot,rack);return true;}
  const bool pan=rack!=RackCues&&isAltHeld();const Param p=sendRead(tr,logical,pan);
  finishEQDrag();g_eqDrag={hwnd,tr,panel,strip,-1,slot,px,pan,false,p.norm,rack,nuageSendDest(tr,send)};
  SetCapture(hwnd);return true;
}
struct EncoderSwitch {std::string label;bool available=false,on=false;};
static EncoderSwitch evoEQSwitch(MediaTrack* tr,int fx,int band,bool second){
  if(!surfaceReaEQ(tr,fx))return {};
  if(!second)return {"IN",true,nuageEQBandOn(tr,fx,band)};
  return band==0?EncoderSwitch{"EQ IN",true,nuageEQGlobalOn(tr,fx)}:EncoderSwitch{};
}
static EncoderSwitch encoderSwitch(MediaTrack* tr,int panel,int strip){
  if(!tr||unitFocused(panel))return {};
  const bool menu=g_routeMenu.open&&g_routeMenu.panel==panel&&g_routeMenu.strip==strip;
  if(g_routingMode&&g_routingPage==1)return {"GROUP",true,menu||vcaGroup(tr)>0};
  if(g_routingMode)return {isAltHeld()?"MAIN":"PHASE",pathSwitchAvailable(tr),pathSwitchState(tr,isAltHeld())};
  if(g_vcaMode){
    const int group=vcaGroup(tr);
    if(g_vcaPage==0)return {"GROUP",!isSurfaceMaster(tr),menu||group>0};
    return {"FOLLOW",group>0,vcaOn(tr,g_vcaPage-1,group)};
  }
  if(g_insertMode){
    const int fx=insertFX(tr,g_insertPage);
    if(isShiftHeld()||fx<0)return {"SELECT",true,menu};
    if(isAltHeld())return {"EDIT",apiFXShow!=nullptr,apiFXGetOpen&&apiFXGetOpen(tr,fx)};
    return {"ON",apiFXGetEnabled!=nullptr,apiFXGetEnabled&&apiFXGetEnabled(tr,fx)};
  }
  if(g_stripMode){
    const int role=evoDynRole(g_evoDynFamily),fx=stripModuleFX(tr,role);
    if(isAltHeld())return {};
    if(g_evoDynPage==1&&role!=4){int p=evoDetectorParam(tr,fx);return {"SIGN IN",p>=0,p>=0&&apiFXNormalized(tr,fx,p)>=.5};}
    if(g_evoDynPage)return {};
    return {"IN",stripAvailable(tr,fx,role),stripOn(tr,fx,role)};
  }
  if(g_auxMode){
    const int send=nuageRouteSend(tr,auxSendIndex());
    const bool valid=auxSendValid(tr,send);
    if(isShiftHeld())return {"SELECT",true,menu};
    if(isAltHeld()){
      const bool pre=valid&&auxValue(tr,send,"I_SENDMODE",0)!=0;
      return {pre?"PRE":"POST",valid,pre};
    }
    return {"ON",valid,valid&&auxValue(tr,send,"B_MUTE",0)<.5};
  }
  if(g_filterMode){
    int fx=channelEQFX(tr),p=reaEnableBase+4+g_prePage;
    if(!surfaceReaEQ(tr,fx))return {};
    return g_prePage<2?EncoderSwitch{"IN",true,apiFXNormalized(tr,fx,p)>=.5}:EncoderSwitch{"EQ IN",true,nuageEQGlobalOn(tr,fx)};
  }
  if(g_eqMode)return evoEQSwitch(tr,channelEQFX(tr),inlineEQBand(),inlineEQFreqPage());
  if(g_panMode){
    const int fx=surroundPanFX(tr),p=inlinePanSwitchParam(tr,fx);
    if(fx<0){
      if(inlineNativePanModeSlot())return {"MODE",nativePanModeAvailable(tr),nativePanState(tr).mode==6};
      const auto c=nativePanControl(tr,g_panPage,isAltHeld()?1:0);return {"RESET",nativePanWritable(tr,c),false};
    }
    if(g_panPage==1)return {isAltHeld()?"SELECT":"RESET",fx>=0&&apiFXSetConfig,isAltHeld()&&menu};
    if(g_panPage==8&&isAltHeld())return {"SHAPE",panShapeSteps(tr,fx)>1,false};
    return {"DEFEAT",p>=0,p>=0&&apiFXNormalized&&apiFXNormalized(tr,fx,p)>=.5};
  }
  return {};
}
// Focus assignments are explicitly resolved by name, not generic FX-index
// arithmetic. All sixteen encoders address one REAPER-selected track.
enum FocusKind {FocusNone,FocusFX,FocusSend,FocusRoute,FocusInsert,FocusGroup,FocusPan,FocusModule};
struct FocusCell {
  FocusKind kind=FocusNone;int fx=-1,param=-1,toggle=-1,slot=-1,rack=-1,steps=0,dir=1;
  bool pan=false;std::string title,button,fixedValue;int minChoice=0;
};
// Nuage DYN layout; fixed processor types and actual exported parameters.
struct DynCellSpec {const char* label=nullptr;const char* param=nullptr;const char* toggle=nullptr;const char* button=nullptr;const char* fixed=nullptr;};
static const DynCellSpec dynCells[5][8]={
 {{"GATE TYPE",nullptr,"Noise Gate Enabled","IN","Noise Gate"},{"THRESHOLD","GATE Threshold"},{"RELEASE","GATE Release"},{"ATTACK","GATE Attack"},{"RANGE","GATE Range"},{"HOLD","GATE Hold"},{},{}},
 {{"COMP TYPE",nullptr,"Standard Comp Enabled","IN","Standard Comp"},{"THRESHOLD","COMP Threshold","Comp External Sidechain","SC"},{"RATIO","COMP Ratio","Comp High Ratio","HR"},{"ATTACK","COMP Attack"},{"RELEASE","COMP Release","Comp Auto Release","AR"},{"MAKEUP","COMP Makeup","Comp Auto Makeup","AM"},{"HOLD","COMP Hold"},{"KNEE","COMP Knee","Comp Soft Knee","SK"}},
 {{"TOOLS TYPE",nullptr,"De-Esser Enabled","IN","De-Esser"},{"REDUCTION","TOOLS Range"},{"RELEASE","TOOLS Release"},{"THRESHOLD","TOOLS Threshold"},{"FREQ","TOOLS Frequency"},{"ATTACK","TOOLS Attack"},{},{}},
 {{"SAT TYPE",nullptr,"Tube Saturation Enabled","IN","Tube Saturation"},{"DRIVE","SAT Drive"},{"OUTPUT","SAT Output"},{"MIX","SAT Mix"},{},{},{},{}},
 {{"LIMIT TYPE",nullptr,"TP Brickwall Enabled","IN","TP Brickwall"},{"INPUT","LIMIT Input"},{"CEILING","LIMIT Ceiling"},{"RELEASE","LIMIT Release"},{},{},{},{}}
};
static DynCellSpec dynSpec(int mod,int i,bool alt){
  if(mod<0||mod>=5||i<0||i>=8)return {};
  if(mod==1&&alt&&i==6)return {"ANALYSIS","COMP Analysis"};
  if(mod==1&&alt&&i==7)return {"DRY MIX","COMP DryMix"};
  return dynCells[mod][i];
}
static DynCellSpec mappedDynSpec(MediaTrack* tr,int mod,int i,bool alt){
  if(auto m=stripModel(tr,mod)){
    if(i==0)return {"MODULE TYPE",nullptr,nullptr,"IN",m->name.c_str()};
    bool altMapped=false;for(auto& e:m->alt)if(!e.param.empty())altMapped=true;
    const auto& e=(alt&&altMapped?m->alt:m->normal)[i];
    const auto* p=m->param(e.param);const auto* sw=m->param(e.push);
    if(!p)return {};
    if(!sw&&p->kind=="toggle")sw=p;
    return {p->label.c_str(),p->id.c_str(),sw?sw->id.c_str():nullptr,sw?sw->label.c_str():nullptr,nullptr};
  }
  if(stripResolved(tr).legacy<0)return i==0?DynCellSpec{"MODULE TYPE",nullptr,nullptr,nullptr,"No Module"}:DynCellSpec{};
  return dynSpec(mod,i,alt);
}
static int dynParam(MediaTrack* tr,int fx,int mod,const char* id){
  if(!id)return -1;if(auto m=stripModel(tr,mod))return stripParam(tr,fx,m->param(id));
  return preParam(tr,fx,id);
}
static const StripXML::Parameter* dynProfile(MediaTrack* tr,int mod,const char* id){
  if(auto m=stripModel(tr,mod))return id?m->param(id):nullptr;return nullptr;
}
static Param mappedDynRead(MediaTrack* tr,int fx,int mod,const DynCellSpec& d){
  if(!d.label)return {"","--",0.};
  if(d.fixed)return {d.label,d.fixed,0.};
  return stripMappedRead(tr,fx,dynProfile(tr,mod,d.param));
}
static Param dynRead(MediaTrack* tr,int fx,const DynCellSpec& d){
  if(!d.label)return {"","--",0.};
  if(d.fixed)return {d.label,preParam(tr,fx,d.toggle)>=0?d.fixed:"--",0.};
  return inlinePanParam(tr,fx,preParam(tr,fx,d.param),d.label);
}
static FocusCell focusCell(MediaTrack* tr,int unit,int index){
  FocusCell c;if(!tr||!unitFocused(unit)||index<0||index>=8)return c;
  const auto& f=g_unitFocus[unit];const int rack=f.rack;
  const int fx=rack==RackPre?preControlFX(tr,channelPreFX(tr),index):rack==RackEQ?channelEQFX(tr):channelStripFX(tr);
  auto fxCell=[&](const char* title,const char* name,const char* toggle,int steps=0){
    FocusCell v;v.kind=FocusFX;v.fx=fx;v.title=title;v.param=preParam(tr,fx,name);
    v.toggle=preParam(tr,fx,toggle);v.steps=steps;v.button=v.toggle>=0?"IN":"";return v;
  };
  if(rack==RackPre){
    if(index>=3)return c;
    c.kind=FocusFX;c.rack=RackPre;c.slot=index;c.fx=channelEQFX(tr);c.title=evoFilterTitle(index);
    c.param=evoFilterParam(tr,c.fx,index);c.toggle=index<2?reaEnableBase+4+index:-1;c.button="IN";return c;
  }else if(rack==RackEQ){
    const int band=index/2,k=index%2?(isAltHeld()?3:1):0;
    c.kind=FocusFX;c.fx=fx;c.rack=RackEQ;c.slot=band;c.title=std::string(nuageEQShort[band])+" "+eqFieldLabel(k);
    c.param=nuageEQParam(tr,fx,band,eqFieldSuffix(k));return c;
  }else if(rack==RackStrip){
    if(index>=(g_evoDynFamily==1?2:4))return c;
    const int role=evoDynRole(g_evoDynFamily);
    c.fx=stripModuleFX(tr,role);c.rack=RackStrip;c.slot=role;
    const auto* p=evoDynProfile(tr,role,index,isAltHeld());
    c.kind=FocusFX;c.title=p?p->label:stripSpecs[role].title;
    c.param=stripParam(tr,c.fx,p);
    if(p){c.steps=p->choices;c.minChoice=p->minChoice;}
    return c;
  }else if(rack==RackSends||rack==RackCues){
    const int n=f.page?4:8;
    if(index>=n)return c;
    c.kind=FocusSend;c.rack=RackSends;c.slot=index+f.page*8;c.pan=isAltHeld();
    const int logical=logicalRouteSlot(c.rack,c.slot),send=nuageRouteSend(tr,logical);
    c.title=(auxSendValid(tr,send)?auxDestinationName(tr,send):"AUX "+std::to_string(logical+1))+(c.pan?" PAN":" LVL");
    return c;
  }else if(rack==RackRouting){
    if(index==1){c.kind=FocusGroup;c.slot=0;c.title="VCA GROUP";return c;}
    if(index!=0)return c;
    c.kind=FocusRoute;c.rack=RackRouting;c.slot=0;c.title=isAltHeld()?"MAIN/PARENT":"TRIM";return c;
  }else if(rack==RackInserts){
    index+=8*f.page;c.kind=FocusInsert;c.slot=index;c.title="INSERT "+std::to_string(index+1);return c;
  }else if(rack==RackVCA){
    if(index>=4)return c;c.kind=FocusGroup;c.slot=index;c.title=index==0?"VCA GROUP":vcaLabels[index-1];return c;
  }else if(rack<0){
    const int page=index,layer=isAltHeld()?1:0;
    if(page>=4)return c;
    const auto& p=panSpecs[page][layer];c.kind=FocusPan;c.fx=surroundPanFX(tr);c.title=p.title;c.dir=p.direction;c.slot=page*2+layer;
    if(c.fx<0){c.title=focusNativePanModeSlot(c.slot)?"PAN MODE":nativePanTitle(nativePanControl(tr,page,layer));c.dir=1;return c;}
    c.param=panParameter(tr,c.fx,page,layer);
    if(page==8&&layer)c.steps=panShapeSteps(tr,c.fx);
    if(page==0&&layer==0){c.toggle=exactPanParam(tr,c.fx,"pan defeat");c.button="DEFEAT";}
    return c;
  }
  return c;
}
static Param focusRead(MediaTrack* tr,const FocusCell& c){
  if(c.kind==FocusPan){
    if(c.fx<0&&focusNativePanModeSlot(c.slot))return nativePanModeRead(tr);
    return panRead(tr,c.fx,c.slot/2,c.slot%2);
  }
  if(c.kind==FocusModule)return {c.title,c.fixedValue,0.};
  if(c.kind==FocusFX){
    if(!c.fixedValue.empty())return {c.title,c.toggle>=0?c.fixedValue:"--",0.};
    // The current plugin's two mid bands are fixed Bell filters. Display
    // their actual fixed shape without inventing an adjustable parameter.
    if(c.param<0&&c.toggle>=0&&c.fx>=0&&
       (c.title=="LOW MID TYPE"||c.title=="HIGH MID TYPE"))
      return {c.title,"Bell",0.};
    auto p=inlinePanParam(tr,c.fx,c.param,c.title.c_str());
    if(c.rack==RackStrip&&p.value!="--")p.norm=StripXML::displayPosition(p.norm,stripResponse(tr,c.fx,c.slot,c.param));
    return p;
  }
  if(c.kind==FocusSend){auto p=sendRead(tr,logicalRouteSlot(c.rack,c.slot),c.pan);p.title=c.title;return p;}
  if(c.kind==FocusRoute)return getInlineRouting(tr,false);
  if(c.kind==FocusInsert){int fx=insertFX(tr,c.slot);return {c.title,insertName(tr,fx),fx>=0&&apiFXGetEnabled&&apiFXGetEnabled(tr,fx)?1.:0.};}
  if(c.kind==FocusGroup){
    const int g=vcaGroup(tr);if(c.slot==0)return {c.title,vcaGroupName(g),0.};
    const bool on=vcaOn(tr,c.slot-1,g);return {c.title,g==0?"--":on?"ON":"OFF",on?1.:0.};
  }
  return {"","--",0};
}
static int focusShapeChoice(MediaTrack* tr,int panel,int strip){
  if(!unitFocused(panel)||g_unitFocus[panel].rack>=0||g_unitFocus[panel].page!=2||strip<0||strip>=8)return -1;
  const int fx=surroundPanFX(tr),steps=panShapeSteps(tr,fx),p=panParameter(tr,fx,8,1);
  if(steps<2||p<0||!apiFXNormalized)return -1;
  const int active=std::clamp((int)std::lround(apiFXNormalized(tr,fx,p)*(steps-1)),0,steps-1);
  const int choice=(active/8)*8+strip;return choice<steps?choice:-1;
}
static EncoderSwitch focusSwitch(MediaTrack* tr,const FocusCell& c,int panel,int strip){
  const bool menu=g_routeMenu.open&&g_routeMenu.panel==panel&&g_routeMenu.strip==strip;
  const int shape=focusShapeChoice(tr,panel,strip);
  if(shape>=0){
    const int fx=surroundPanFX(tr),steps=panShapeSteps(tr,fx),p=panParameter(tr,fx,8,1);
    const int active=(int)std::lround(apiFXNormalized(tr,fx,p)*(steps-1));
    return {std::to_string(shape+1),true,shape==active};
  }
  if(c.kind==FocusPan&&c.fx<0){
    if(focusNativePanModeSlot(c.slot))return {"MODE",nativePanModeAvailable(tr),nativePanState(tr).mode==6};
    return {"RESET",nativePanWritable(tr,nativePanControl(tr,c.slot/2,c.slot%2)),false};
  }


  if(c.kind==FocusFX&&c.rack==RackEQ)return strip%2?EncoderSwitch{"TYPE",surfaceReaEQ(tr,c.fx),false}:evoEQSwitch(tr,c.fx,c.slot,false);
  if(c.kind==FocusFX&&c.rack==RackStrip){
    if(isAltHeld())return {};
    if(strip==1&&c.slot!=4){int p=evoDetectorParam(tr,c.fx);return {"SIGN IN",p>=0,p>=0&&apiFXNormalized(tr,c.fx,p)>=.5};}
    if(strip!=0)return {};
    return {"IN",stripAvailable(tr,c.fx,c.slot),stripOn(tr,c.fx,c.slot)};
  }
  if(c.kind==FocusFX&&c.rack==RackPre&&c.slot==2)return {"EQ IN",surfaceReaEQ(tr,c.fx),nuageEQGlobalOn(tr,c.fx)};
  if(c.kind==FocusModule)return {c.fx<0||isShiftHeld()?"SELECT":"IN",true,c.fx>=0&&stripOn(tr,c.fx,c.slot)};
  if(c.kind==FocusFX||c.kind==FocusPan)return {c.button,c.toggle>=0,c.toggle>=0&&apiFXNormalized&&apiFXNormalized(tr,c.fx,c.toggle)>=.5};
  if(c.kind==FocusSend){
    const int send=nuageRouteSend(tr,logicalRouteSlot(c.rack,c.slot));const bool valid=auxSendValid(tr,send);
    if(isShiftHeld())return {"SELECT",true,menu};
    if(isAltHeld()){const bool pre=valid&&auxValue(tr,send,"I_SENDMODE",0)!=0;return {pre?"PRE":"POST",valid,pre};}
    return {"ON",valid,valid&&auxValue(tr,send,"B_MUTE",0)<.5};
  }
  if(c.kind==FocusRoute)return {isAltHeld()?"MAIN":"PHASE",pathSwitchAvailable(tr),pathSwitchState(tr,isAltHeld())};
  if(c.kind==FocusInsert){
    const int fx=insertFX(tr,c.slot);if(isShiftHeld()||fx<0)return {"SELECT",true,menu};
    if(isAltHeld())return {"EDIT",apiFXShow!=nullptr,apiFXGetOpen&&apiFXGetOpen(tr,fx)};
    return {"ON",apiFXGetEnabled!=nullptr,apiFXGetEnabled&&apiFXGetEnabled(tr,fx)};
  }
  if(c.kind==FocusGroup){const int group=vcaGroup(tr);return c.slot==0?EncoderSwitch{"GROUP",true,menu||group>0}:EncoderSwitch{"FOLLOW",group>0,vcaOn(tr,c.slot-1,group)};}
  return {};
}
// Resolve FLIP through exactly the same assignment functions used by the
// encoder layer. Menu-only / unavailable cells never write any parameter.
struct FlipBinding {
  MediaTrack* track=nullptr;MediaTrack* dest=nullptr;
  int fx=-1,param=-1,slot=-1,steps=0,dir=1;
  bool pan=false,hasGuid=false;GUID guid{};
  std::string title;int minChoice=0,responseRole=-1;
  NativePanControl native=NativeNone;
  bool valid()const{return track&&(param>=0||slot>=0||native!=NativeNone);}
};
static FlipBinding flipBinding(int unit,int strip){
  FlipBinding b;
  MediaTrack* tr=unitFocused(unit)?unitFocusTrack(unit):trackAt(g_bank+unit*8+strip);
  if(!routeValid(tr))return b;
  b.track=tr;
  if(unitFocused(unit)){
    const auto c=focusCell(tr,unit,strip);b.title=c.title;
    if(c.kind==FocusPan&&c.fx<0)b.native=nativePanControl(tr,c.slot/2,c.slot%2);
    else if(c.kind==FocusFX||c.kind==FocusPan){if(c.kind==FocusPan&&(c.slot==1||c.slot==6))return b;b.fx=c.fx;b.param=c.param;b.steps=c.steps;b.dir=c.dir;b.minChoice=c.minChoice;if(c.rack==RackStrip)b.responseRole=c.slot;}
    else if(c.kind==FocusSend){b.slot=logicalRouteSlot(c.rack,c.slot);b.pan=c.pan;}
    else if(c.kind==FocusRoute&&!isAltHeld()){b.fx=trimFX(tr);b.param=b.fx>=0?0:-1;}
  }else if(g_routingMode&&!isAltHeld()){
    b.fx=trimFX(tr);b.param=b.fx>=0?0:-1;b.title="TRIM";
  }else if(g_stripMode){
    const int role=evoDynRole(g_evoDynFamily);
    const auto* p=evoDynProfile(tr,role,g_evoDynPage,isAltHeld());
    b.fx=stripModuleFX(tr,role);b.param=stripParam(tr,b.fx,p);
    b.title=p?p->label:stripSpecs[role].title;b.responseRole=role;
    if(p){b.steps=p->choices;b.minChoice=p->minChoice;}
  }else if(g_auxMode){
    b.slot=auxSendIndex();b.pan=isAltHeld();b.title="AUX "+std::to_string(auxSendIndex()+1)+(b.pan?" PAN":" LVL");
  }else if(g_filterMode){
    const int i=preIndex();b.fx=channelEQFX(tr);b.param=evoFilterParam(tr,b.fx,i);b.title=evoFilterTitle(i);
  }else if(g_eqMode){
    const int band=inlineEQBand(),field=inlineEQField(unit,strip);
    b.fx=channelEQFX(tr);b.param=nuageEQParam(tr,b.fx,band,eqFieldSuffix(field));
    b.title=std::string(nuageEQShort[band])+" "+eqFieldLabel(field);
  }else if(g_panMode){
    if(surroundPanFX(tr)>=0&&((g_panPage==0&&isAltHeld())||(g_panPage==3&&!isAltHeld())))return b;
    const auto& spec=panSpecs[g_panPage][isAltHeld()?1:0];
    b.fx=surroundPanFX(tr);b.param=nuageInlinePanParam(tr,b.fx);b.dir=spec.direction;b.title=spec.title;
    if(b.fx<0){b.native=nativePanControl(tr,g_panPage,isAltHeld()?1:0);b.title=nativePanTitle(b.native);b.dir=1;}
  }
  if(b.native!=NativeNone&&!nativePanWritable(tr,b.native))b.native=NativeNone;
  if(b.slot>=0){
    const int send=nuageRouteSend(tr,b.slot);
    b.dest=nuageSendDest(tr,send);
    if(!auxSendValid(tr,send)||!b.dest||!apiSetSendValue)b.slot=-1;
  }
  if(b.param>=0){
    if(b.fx<0||!apiFXNumParams||(b.param>=apiFXNumParams(tr,b.fx)&&!(surfaceReaEQ(tr,b.fx)&&reaVirtual(b.param)))||!apiFXNormalized||!apiFXSetNormalized)b.param=-1;
    else if(apiFXGUID){if(const GUID* g=apiFXGUID(tr,b.fx)){b.guid=*g;b.hasGuid=true;}}
  }
  return b;
}
static bool sameFlipBinding(const FlipBinding& a,const FlipBinding& b){
  return a.valid()&&b.valid()&&a.track==b.track&&a.dest==b.dest&&a.fx==b.fx&&a.param==b.param&&a.slot==b.slot&&a.native==b.native&&a.pan==b.pan&&a.steps==b.steps&&a.minChoice==b.minChoice&&a.responseRole==b.responseRole&&a.dir==b.dir&&a.title==b.title&&a.hasGuid==b.hasGuid&&(!a.hasGuid||std::memcmp(&a.guid,&b.guid,sizeof(GUID))==0);
}
static double flipNorm(const FlipBinding& b){
  if(!b.valid())return 0.;
  if(b.native!=NativeNone)return nativePanRead(b.track,b.native).norm;
  if(b.param>=0){const double n=StripXML::displayPosition(apiFXNormalized(b.track,b.fx,b.param),stripResponse(b.track,b.fx,b.responseRole,b.param));return b.dir<0?1.-n:n;}
  return sendRead(b.track,b.slot,b.pan).norm;
}
static std::string flipValue(const FlipBinding& b){
  if(!b.valid())return "--";
  if(b.native!=NativeNone)return nativePanRead(b.track,b.native).value;
  return b.param>=0?inlinePanParam(b.track,b.fx,b.param,b.title.c_str()).value:sendRead(b.track,b.slot,b.pan).value;
}
static void setFlipNorm(const FlipBinding& b,double n){
  if(!b.valid())return;
  n=clamp01(n);
  if(b.native!=NativeNone){nativePanWrite(b.track,b.native,n*2.-1.);return;}
  if(b.param>=0){
    if(b.dir<0)n=1.-n;
    if(b.steps>1)n=std::clamp((int)std::lround(n*(b.steps-1)),b.minChoice,b.steps-1)/(double)(b.steps-1);
    const auto* response=stripResponse(b.track,b.fx,b.responseRole,b.param);
    qFXWrite(b.track,b.fx,b.param,StripXML::nativePosition(n,response),b.steps==2,response);
  }else sendSetNormalized(b.track,b.slot,b.pan,n);
}
// Use the same live assignment as encoder rotation. Ctrl is consumed even
// for blank cells and selectors, so reset cannot toggle or confirm a menu.
namespace EncoderReset {
struct Undo {
 bool enabled=apiUndoBegin&&apiUndoEnd;
 Undo(){if(enabled)apiUndoBegin(nullptr);}
 ~Undo(){if(enabled)apiUndoEnd(nullptr,"ReaNuage: Reset encoder parameter",-1);}
};
static bool reported(MediaTrack* t,int fx,int p,double& out){
 if(!apiFXNamedConfig)return false;
 char text[128]{};
 const auto key="param."+std::to_string(p)+".default_value";
 if(!apiFXNamedConfig(t,fx,key.c_str(),text,sizeof(text)))return false;
 char* end=nullptr;double value=std::strtod(text,&end);
 if(end==text||!std::isfinite(value)||value<0.||value>1.)return false;
 while(*end&&std::isspace(static_cast<unsigned char>(*end)))++end;
 if(*end)return false;
 out=value;return true;
}
// Some ReaEQ builds omit defaults. Search the formatter without sending
// intermediate values to the plug-in or its automation envelope.
static bool eqFallback(MediaTrack* t,int fx,int p,double& out){
 if(!fxFormatNormalized||p<0||p>=18||p%3==1)return false;
 const double hz[]={100.,400.,2500.,10000.,20.,20000.};
 const double target=p%3==2?2.:hz[p/3]; // bandwidth in octaves
 double lo=0.,hi=1.,error=target;
 for(int i=0;i<24;++i){
  const double n=.5*(lo+hi);
  char text[128]{};
  if(!fxFormatNormalized(t,fx,p,n,text,sizeof(text)))return false;
  char* end=nullptr;double value=std::strtod(text,&end);
  if(end==text||!std::isfinite(value))return false;
  if(p%3==0&&lowerParam(end).find("khz")!=std::string::npos)value*=1000.;
  if(std::abs(value-target)<error){error=std::abs(value-target);out=n;}
  if(value<target)lo=n;else hi=n;
 }
 return error<=target*.005;
}
static bool fxDefault(MediaTrack* t,int fx,int p,double& out){
 if(fx<0||p<0||!apiFXNumParams)return false;
 if(p==0&&isNuageTrim(t,fx)){out=.5;return true;}
 const bool eq=surfaceReaEQ(t,fx);
 if(eq){
  if(reaGainParam(p)){out=.5;return true;} // 0 dB in surface space
  if(p==reaPhase){out=0.;return true;}
  if(p==reaTypeBase||p==reaTypeBase+3){out=.5;return true;} // outer shelf
 }
 if(p>=apiFXNumParams(t,fx))return false;
 if(reported(t,fx,p,out))return true;
 if(eq)return eqFallback(t,fx,p,out);
 if(fx==channelPreFX(t)&&p==preParam(t,fx,"Pre Gain")){out=.5;return true;}
 return false;
}
static void resetFX(MediaTrack* t,int fx,const std::vector<int>& params){
 if(!routeValid(t)||fx<0||params.empty())return;
 std::vector<double> defaults;
 for(int p:params){
  double value=0.;
  if(!fxDefault(t,fx,p,value)){routeNotice("No default available for this parameter");return;}
  defaults.push_back(value);
 }
 Undo undo;
 for(size_t i=0;i<params.size();++i){
  const int p=params[i];
  if(!qFXWrite(t,fx,p,defaults[i],true)){routeNotice("Could not reset this parameter");break;}
  if(!reaVirtual(p)&&PluginEdit::endEdit)PluginEdit::endEdit(t,fx,p);
 }
 redrawNuageRacks();
}
static void press(int unit,int strip){
 if(unit<0||unit>=2||strip<0||strip>=8)return;
 markAltUsed();
 if(PluginEdit::active(unit)){
  const int fx=PluginEdit::resolve(unit);if(fx<0)return;
  const int p=PluginEdit::index(unit,strip,fx);if(p<0)return;
  auto& editor=PluginEdit::units[unit];PluginEdit::sharedOwner=unit;
  if(editor.gestures.erase(p)&&PluginEdit::endEdit)PluginEdit::endEdit(editor.track,fx,p);
  resetFX(editor.track,fx,{p});return;
 }
 if(g_routeMenu.open)return;
 if(g_flip){
  auto* t=trackAt(g_bank+unit*8+strip);if(!routeValid(t)||!apiSetVal)return;
  Undo undo;
  const auto peers=qStructuralTargets(t);
  if(apiSetVal(t,"D_VOL",1.))for(auto* peer:peers)if(routeValid(peer))apiSetVal(peer,"D_VOL",1.);
  redrawNuageRacks();return;
 }
 const bool focused=unitFocused(unit);
 if(!focused&&(g_rackPreviewMode||g_vcaMode||g_insertMode))return;
 const auto b=flipBinding(unit,strip);
 if(!routeValid(b.track))return;
 if(b.native!=NativeNone){resetNativePan(b.track,b.native);return;}
 if(b.slot>=0){
  const int send=nuageRouteSend(b.track,b.slot);
  if(!auxSendValid(b.track,send)||nuageSendDest(b.track,send)!=b.dest)return;
  Undo undo;
  if(!editSendUI(b.track,b.slot,send,b.pan,b.pan?0.:1.,true))routeNotice("Could not reset this send");
  redrawNuageRacks();return;
 }
 const bool pan=focused?g_unitFocus[unit].rack<0:g_panMode;
 if(pan&&b.fx>=0){
  const int slot=focused?g_unitFocus[unit].page*8+strip:g_panPage*2+(isAltHeld()?1:0);
  if(slot==7){resetFX(b.track,b.fx,panLFEParams(b.track,b.fx));return;}
 }
 if(b.param<0)return;
 if(surfaceReaEQ(b.track,b.fx)&&reaGainParam(b.param)){
  const int type=reaActualType(b.track,b.fx,b.param/3);
  if(type==0||type==5)return; // gain is unavailable on pass filters
 }
 resetFX(b.track,b.fx,{b.param});
}
} // namespace EncoderReset

static void turnFocus(int panel,int strip,int ticks){
  MediaTrack* tr=unitFocusTrack(panel);if(!routeValid(tr))return;
  const auto c=focusCell(tr,panel,strip);
  if(c.kind==FocusPan){stepPanParameter(tr,c.fx,c.slot/2,c.slot%2,ticks);}
  else if(c.kind==FocusModule){openStripMenu(panel,strip,c.slot);if(g_routeMenu.open)moveRouteMenu(ticks);}
  else if(c.kind==FocusFX&&c.param>=0&&apiFXNormalized&&apiFXSetNormalized){
    if(c.rack==RackEQ&&strip%2==0&&surfaceReaEQ(tr,c.fx)&&(reaActualType(tr,c.fx,c.slot)==0||reaActualType(tr,c.fx,c.slot)==5))return;
    double v=clamp01(apiFXNormalized(tr,c.fx,c.param));
    const StripXML::Parameter* response=nullptr;
    if(c.rack==RackStrip)response=stripResponse(tr,c.fx,c.slot,c.param);
    if(c.rack==RackPre&&c.slot==4)v=clamp01(v+ticks*(isShiftHeld()?.1:.5)/48.);
    else if(StripXML::curved(response))v=StripXML::encoderStep(v,ticks*c.dir,isShiftHeld(),response);
    else if(c.steps>1)v=std::clamp((int)std::lround(v*(c.steps-1))+ticks*c.dir,c.minChoice,c.steps-1)/(double)(c.steps-1);
    else v=clamp01(v+ticks*c.dir*(c.rack==RackEQ&&strip%2==0?0.5/48.:(isShiftHeld()?.001:.005)));
    qFXWrite(tr,c.fx,c.param,v,false,response,ticks*c.dir,isShiftHeld());
  }else if(c.kind==FocusSend){
    const int logical=logicalRouteSlot(c.rack,c.slot);
    const auto p=sendRead(tr,logical,c.pan);if(p.value!="--")sendSetNormalized(tr,logical,c.pan,clamp01(p.norm+ticks*(c.pan?.01:.5/102.)));
  }else if(c.kind==FocusRoute){changePath(tr,ticks);}
  else if(c.kind==FocusInsert){openInsertMenu(panel,strip,c.slot);if(g_routeMenu.open)moveRouteMenu(ticks);}
  else if(c.kind==FocusGroup&&c.slot==0){openVCAMenu(panel,strip);if(g_routeMenu.open)moveRouteMenu(ticks);}
  redrawNuageRacks();
}
static void pressFocus(int panel,int strip){
  MediaTrack* tr=unitFocusTrack(panel);if(!routeValid(tr))return;
  const auto c=focusCell(tr,panel,strip);
  if(c.kind==FocusFX&&c.rack==RackStrip){
    if(strip==0&&!isAltHeld())toggleStrip(tr,c.slot);
    else if(strip==1&&!isAltHeld()&&c.slot!=4)toggleEvoDetector(tr,c.slot);
    redrawNuageRacks();return;
  }
  if(c.kind==FocusFX&&c.rack==RackPre&&c.slot==2){
    if(surfaceReaEQ(tr,c.fx)&&apiFXGetEnabled)qFXEnable(tr,c.fx,!apiFXGetEnabled(tr,c.fx));
    redrawNuageRacks();return;
  }
  if(c.kind==FocusFX&&c.rack==RackEQ){
    if(strip%2)cycleEvoEQType(tr,c.fx,c.slot);else pressEvoEQ(tr,c.fx,c.slot,false);redrawNuageRacks();return;
  }
  const int shape=focusShapeChoice(tr,panel,strip);
  if(shape>=0){
    const int fx=surroundPanFX(tr),steps=panShapeSteps(tr,fx),p=panParameter(tr,fx,8,1);
    if(p>=0&&steps>1&&apiFXSetNormalized)apiFXSetNormalized(tr,fx,p,shape/(double)(steps-1));
  }else if(c.kind==FocusPan&&c.fx<0){
    if(focusNativePanModeSlot(c.slot))toggleNativePanMode(tr);
    else resetNativePan(tr,nativePanControl(tr,c.slot/2,c.slot%2));
  }

  else if(c.kind==FocusPan&&c.slot==17)stepPanParameter(tr,c.fx,8,1,1);
  else if(c.kind==FocusModule){if(c.fx<0||isShiftHeld())openStripMenu(panel,strip,c.slot);else toggleStrip(tr,c.slot);}
  else if((c.kind==FocusFX||c.kind==FocusPan)&&c.toggle>=0&&apiFXNormalized&&apiFXSetNormalized)
    qFXWrite(tr,c.fx,c.toggle,apiFXNormalized(tr,c.fx,c.toggle)>=.5?0.:1.,true);
  else if(c.kind==FocusSend){
    const int logical=logicalRouteSlot(c.rack,c.slot);
    if(isShiftHeld())openRouteMenu(panel,strip,c.slot,c.rack);
    else if(isAltHeld())toggleSendPre(tr,logical);
    else toggleRouteMute(tr,logical);
  }else if(c.kind==FocusRoute){
    pressPath(tr,isAltHeld());
  }else if(c.kind==FocusInsert){
    if(isShiftHeld()||insertFX(tr,c.slot)<0)openInsertMenu(panel,strip,c.slot);
    else if(isAltHeld())openInsertEditor(tr,c.slot,panel);else toggleInsert(tr,c.slot);
  }else if(c.kind==FocusGroup){
    if(c.slot==0)openVCAMenu(panel,strip);else toggleVCA(tr,c.slot-1);
  }
  redrawNuageRacks();
}
static const char* focusModeName(int unit){
  const auto& f=g_unitFocus[unit];
  if(f.rack==RackStrip)return stripSpecs[evoDynRole(g_evoDynFamily)].title;
  return f.rack>=0&&f.rack<RackCount?g_rackNames[f.rack]:"PAN";
}
// N8 UserPreferences.xml mixer-racks.* palette. Use actual assignment
// rather than the currently expanded rack, including pre/post send state.
static COLORREF encoderAccent(int unit,int strip){
  if(PluginEdit::active(unit))return rgb(47,191,191);
  const bool focus=unitFocused(unit);
  MediaTrack* tr=focus?unitFocusTrack(unit):trackAt(g_bank+unit*8+strip);
  const int r=focus?g_unitFocus[unit].rack:currentInlineRack();
  if(r<0)return rgb(191,47,47); // Nuage PAN: red assignment accent.
  if(r==RackEQ)return rgb(231,214,89);
  if(r==RackStrip)return stripColor();
  if(r==RackInserts)return rgb(47,191,191);
  if(r==RackPre){
    const int i=focus?strip:preIndex();
    return rgb(224,205,95);
  }
  if(r==RackSends||r==RackCues){
    int logical=auxSendIndex();
    if(focus){const auto c=focusCell(tr,unit,strip);if(c.kind==FocusSend)logical=logicalRouteSlot(c.rack,c.slot);else return sendColor(r==RackCues,false);}
    const int send=nuageRouteSend(tr,logical);
    const bool pre=auxSendValid(tr,send)&&auxValue(tr,send,"I_SENDMODE",0)!=0;
    return sendColor(r==RackCues,pre);
  }
  if(r==RackRouting){
    const int slot=focus?focusCell(tr,unit,strip).slot:g_routingPage;
    return slot>0?nuageOutputRouteColor():nuageInputRouteColor();
  }
  return rgb(133,171,191);
}
static COLORREF focusAccent(int unit){return encoderAccent(unit,0);}
// Static processor response previews use the same equations as the
// Channel Strip VST3 (StripDSP.h / ChannelStrip.cpp). The GR meters, in
// contrast, read actual measured attenuation exported by the plug-in.
static double stripCompReduction(double level,double threshold,double ratio,double knee){
  const double over=level-threshold,slope=1.-1./std::max(1.,ratio);
  if(knee<=0.)return std::max(0.,over)*slope;
  if(over<=-knee*.5)return 0.;
  if(over>=knee*.5)return over*slope;
  const double v=over+knee*.5;return slope*v*v/(2.*knee);
}
// The persistent back buffer keeps the slow rack/graph layer. Fast ticks
// repaint only the dynamic meter rectangles, including plugin GR.
struct LiveGR {
  MediaTrack* tr=nullptr;int module=0,x=0,y=0,w=0,h=0;
  bool vertical=false;int tx=0,ty=0,tw=0,th=0,font=10;
  COLORREF bg=0,fill=0,textBg=0,ink=0;
  int lastPixels=-1,lastText=-2;
};
static std::vector<LiveGR> g_liveGR[2];
static std::vector<LiveGR> g_masterLiveGR;
static bool paintLiveGR(HDC dc,LiveGR& m){
  const double db=routeValid(m.tr)?meterGR(m.tr,m.module):-1.;
  const bool available=db>=0.;
  const double n=available?clamp01(db/(m.module==0?80.:24.)):0.;
  const int pixels=(int)std::lround((m.vertical?m.h:m.w)*n);
  const int tenth=available?(int)std::lround(db*10.):-1;
  const bool barChanged=pixels!=m.lastPixels,textChanged=m.vertical&&tenth!=m.lastText;
  if(!barChanged&&!textChanged){++g_meterPerf.grSkips;return false;}
  if(g_gpuPaintPanel>=0){
    if(m.lastPixels<0){
      rect(dc,m.x,m.y,m.w,m.h,m.bg);
      if(m.vertical)rect(dc,m.tx,m.ty,m.tw,m.th,m.textBg);
    }
    m.lastPixels=pixels;m.lastText=tenth;++g_meterPerf.grDraws;return true;
  }
  if(barChanged){
    const int old=std::max(0,m.lastPixels);
    if(m.lastPixels<0)rect(dc,m.x,m.y,m.w,m.h,m.bg);
    const int lo=std::min(old,pixels),hi=std::max(old,pixels);
    const COLORREF color=pixels>old?m.fill:m.bg;
    if(m.vertical)rect(dc,m.x,m.y+lo,m.w,hi-lo,color);
    else rect(dc,m.x+m.w-hi,m.y,hi-lo,m.h,color);
  }
  if(textChanged){
    rect(dc,m.tx,m.ty,m.tw,m.th,m.textBg);
    char buf[32]{};
    if(available)std::snprintf(buf,sizeof(buf),"GR %.1f dB",tenth/10.);
    else std::snprintf(buf,sizeof(buf),"GR --");
    label(dc,buf,m.tx,m.ty,m.tw,m.th,m.font,m.ink,true,true);
  }
  m.lastPixels=pixels;m.lastText=tenth;++g_meterPerf.grDraws;return true;
}
// Reuse the legacy transfer preview without inventing curves for arbitrary FX.
static void paintStripResponse(HDC dc,MediaTrack* tr,int m,int gx,int gy,int gw,int gh,COLORREF base,COLORREF ink,bool evoSkin=false){
  if(gw<8||gh<8)return;
  const int fx=channelStripFX(tr),moduleFX=stripModuleFX(tr,m);
  const auto* model=stripModel(tr,m);
  const bool available=stripAvailable(tr,moduleFX,m),enabled=available&&stripOn(tr,moduleFX,m)&&(!apiFXGetEnabled||apiFXGetEnabled(tr,moduleFX));
  const COLORREF bg=shade(base,-25),grid=mixColor(bg,ink,.15),axis=mixColor(bg,ink,.30),muted=mixColor(bg,ink,.60),accent=rackStripColor(m);
  const int tickFont=std::clamp(gh/7,8,11);
  const bool sat=m==3;const double minDB=m==0?-80.:-60.,maxDB=0.;
  auto value=[&](const char* name,double def,double lo,double hi,double skew=1.){return nuageGraphValue(tr,fx,preParam(tr,fx,name),def,lo,hi,skew);};
  auto plotX=[&](double n){return gx+(int)std::lround(clamp01(n)*(gw-1));};
  auto plotY=[&](double n){return gy+(int)std::lround((1.-clamp01(n))*(gh-1));};
  rect(dc,gx,gy,gw,gh,bg);
  const bool skinned=evoSkin&&evoArt(dc,"ILP2 Dynamics background small.bmp",gx,gy,gw,gh);
  if(!skinned){for(int i=0;i<=4;++i){const int xx=plotX(i/4.),yy=plotY(i/4.);line(dc,xx,gy,xx,gy+gh-1,grid);line(dc,gx,yy,gx+gw-1,yy,grid);}
  line(dc,gx,gy+gh-1,gx+gw-1,gy,axis);}
    if(!available){
      label(dc,"NO MODULE",gx,gy,gw,gh,tickFont,muted,true,true);
    }else if(model){
      if(!skinned)rect(dc,gx,gy,gw,gh,bg);label(dc,"PLUGIN CURVE UNAVAILABLE",gx,gy,gw,gh,tickFont,muted,true,true);
    }else{
      double threshold=0,range=0,ratio=1,knee=0,makeup=0,drive=1,mix=1,outGain=1,inputGain=0,ceiling=0,dry=0;
      if(m==0){threshold=value("GATE Threshold",-45,-80,0);range=value("GATE Range",60,0,80);}
      else if(m==1){
        threshold=value("COMP Threshold",-18,-60,0);ratio=value("COMP Ratio",4,1,20,.5);knee=value("COMP Knee",6,0,24);makeup=value("COMP Makeup",0,-12,24);
        const int hr=preParam(tr,fx,"Comp High Ratio"),sk=preParam(tr,fx,"Comp Soft Knee");
        if(hr>=0&&apiFXNormalized&&apiFXNormalized(tr,fx,hr)>=.5)ratio=20.;
        if(sk>=0&&apiFXNormalized&&apiFXNormalized(tr,fx,sk)<.5)knee=0.;
        dry=clamp01(value("COMP DryMix",0,0,100)/100.);
        if(compAutoOn(tr,fx,true))makeup+=.5*stripCompReduction(0.,threshold,ratio,knee);
      }
      else if(m==2){threshold=value("TOOLS Threshold",-25,-60,0);range=value("TOOLS Range",12,0,24);}
      else if(m==3){drive=std::pow(10.,value("SAT Drive",6,0,30)/20.);mix=clamp01(value("SAT Mix",100,0,100)/100.);outGain=std::pow(10.,value("SAT Output",0,-24,12)/20.);}
      else {inputGain=value("LIMIT Input",0,-12,24);ceiling=value("LIMIT Ceiling",-1,-12,0);}
      auto response=[&](double n){
        if(sat){
          const double in=n*2.-1.,origin=std::tanh(.18);
          const double wet=(std::tanh(in*drive+.18)-origin)/(1.-origin*origin);
          return ((in*(1.-mix)+wet*mix)*outGain+1.)*.5;
        }
        const double in=minDB+n*(maxDB-minDB);
        double out=in;
        if(m==0)out=in-(in<threshold?range:0.);
        else if(m==1){
          const double wet=std::pow(10.,(-stripCompReduction(in,threshold,ratio,knee)+makeup)/20.);
          out=in+20.*std::log10(std::max(1.e-12,dry+(1.-dry)*wet));
        }
        else if(m==2)out=in-std::min(range,std::max(0.,in-threshold));
        else if(m==4)out=std::min(ceiling,in+inputGain);
        return (out-minDB)/(maxDB-minDB);
      };
      // Gate threshold is a discontinuity: include both sides explicitly
      // so the plotted step does not depend on graph pixel spacing.
      std::vector<double> points;points.reserve(132);
      for(int i=0;i<=128;++i)points.push_back(i/128.);
      if(m==0){
        const double t=clamp01((threshold-minDB)/(maxDB-minDB));
        if(t>0.)points.push_back(std::max(0.,t-1e-7));points.push_back(t);
        std::sort(points.begin(),points.end());
      }
      bool gpuCurve=false;
      if(g_gpuPaintPanel>=0){
        std::vector<D2D1_POINT_2F> path;path.reserve(points.size());
        for(double n:points)path.push_back(D2D1::Point2F(float(gx+clamp01(n)*(gw-1)),float(gy+(1.-clamp01(response(n)))*(gh-1))));
        gpuCurve=g_gpu[g_gpuPaintPanel].addCurve(path,NuageGPU::bounds(gx,gy,gw,gh),enabled?accent:muted,1.8f);
      }
      if(!gpuCurve){
        std::vector<POINT> path;path.reserve(points.size());
        for(double n:points)path.push_back({plotX(n),plotY(response(n))});
        auto pen=SelectObject(dc,cachedPen(enabled?accent:muted,2));
        Polyline(dc,path.data(),(int)path.size());SelectObject(dc,pen);
      }
    }

}
static void paintFocusStrip(HDC dc,MediaTrack* tr,int panel,int active,int x,int y,int w,int h,COLORREF base,COLORREF ink,bool single=false){
  if(w<60||h<35)return;
  const int fx=channelStripFX(tr);
  const COLORREF bg=rgb(17,21,24),grid=rgb(43,51,56),axis=rgb(76,87,94);
  const COLORREF muted=rgb(108,121,129),grColor=themeColor("vu_gr_fgcol",rgb(220,177,46));
  const char* titles[]={"Noise Gate","Standard Compressor","De-Esser","Tube Saturation","True Peak Limiter"};
  const int titleH=std::clamp(h/10,12,29),tickFont=std::clamp(h/24,8,12);
  const int footH=std::clamp(h/9,13,32);
  auto value=[&](const char* name,double def,double lo,double hi,double skew=1.){
    return nuageGraphValue(tr,fx,preParam(tr,fx,name),def,lo,hi,skew);
  };
  for(int m=0;m<5;++m){
    if(single&&m!=active)continue;
    // Two rows use the expanded editor canvas without tall, narrow plots.
    const bool large=!single&&h>=w/3;
    const int row=large&&m>=3?1:0;
    const int n=single?1:large?(row?2:3):5;
    const int col=single?0:large&&row?m-3:m;
    const int cardW=single?w:large?w/3:w/5;
    const int offset=(w-n*cardW)/2;
    const int left=x+offset+col*cardW,right=left+cardW,cw=right-left-5;
    if(cw<12)continue;
    const int cx=left+2,cy=y+2+row*(h/2),ch=(large?h/2:h)-4;
    const COLORREF accent=rackStripColor(m);
    const int moduleFX=stripModuleFX(tr,m);const auto* model=stripModel(tr,m);
    const bool selected=m==active,available=stripAvailable(tr,moduleFX,m);
    const bool enabled=available&&stripOn(tr,moduleFX,m)&&(!apiFXGetEnabled||apiFXGetEnabled(tr,moduleFX));
    rect(dc,cx,cy,cw,ch,shade(base,-8));
    rect(dc,cx,cy,cw,2,selected?accent:shade(base,12));
    rect(dc,cx+1,cy+3,cw-2,titleH,enabled?accent:shade(base,8));
    const int lamp=std::max(5,std::min(10,titleH-5));
    rect(dc,cx+5,cy+3+(titleH-lamp)/2,lamp,lamp,enabled?accent:bg);
    label(dc,model?model->name:titles[m],cx+lamp+9,cy+3,cw-lamp-12,titleH,tickFont,ink,true,selected);
    const bool sat=m==3,hasGR=model?meterGR(tr,m)>=0:fx>=0&&stripSpecs[m].meter!=nullptr;
    const int labelW=cw>=100?26:15;
    const int meterW=hasGR?std::clamp(cw/7,9,27):0;
    const int gx=cx+labelW,gy=cy+titleH+10;
    const int gw=cw-labelW-meterW-(hasGR?15:7),gh=ch-titleH-footH-23;
    if(gw<6||gh<6)continue;
    rect(dc,gx,gy,gw,gh,bg);
    const double minDB=m==0?-80.:-60.,maxDB=0.;
    auto plotX=[&](double n){return gx+(int)std::lround(clamp01(n)*(gw-1));};
    auto plotY=[&](double n){return gy+(int)std::lround((1.-clamp01(n))*(gh-1));};
    for(int i=0;i<=4;++i){
      const double n=i/4.;
      const int xx=plotX(n),yy=plotY(n);
      line(dc,xx,gy,xx,gy+gh-1,i==2?axis:grid);
      line(dc,gx,yy,gx+gw-1,yy,i==2?axis:grid);
      if(i==0||i==2||i==4){
        char tick[20]{};
        if(sat)std::snprintf(tick,sizeof(tick),"%.0f",n*2.-1.);
        else std::snprintf(tick,sizeof(tick),"%.0f",minDB+n*(maxDB-minDB));
        label(dc,tick,cx+2,yy-tickFont/2,labelW-3,tickFont,tickFont-1,muted,true);
        label(dc,tick,xx-15,gy+gh+2,30,tickFont+2,tickFont-1,muted,true);
      }
    }
    line(dc,gx,gy+gh-1,gx+gw-1,gy,axis);
    if(!available){
      label(dc,"NO MODULE",gx,gy,gw,gh,tickFont,muted,true,true);
    }else if(model){
      rect(dc,gx,gy,gw,gh,bg);label(dc,"PLUGIN CURVE UNAVAILABLE",gx,gy,gw,gh,tickFont,muted,true,true);
    }else{
      double threshold=0,range=0,ratio=1,knee=0,makeup=0,drive=1,mix=1,outGain=1,inputGain=0,ceiling=0,dry=0;
      if(m==0){threshold=value("GATE Threshold",-45,-80,0);range=value("GATE Range",60,0,80);}
      else if(m==1){
        threshold=value("COMP Threshold",-18,-60,0);ratio=value("COMP Ratio",4,1,20,.5);knee=value("COMP Knee",6,0,24);makeup=value("COMP Makeup",0,-12,24);
        const int hr=preParam(tr,fx,"Comp High Ratio"),sk=preParam(tr,fx,"Comp Soft Knee");
        if(hr>=0&&apiFXNormalized&&apiFXNormalized(tr,fx,hr)>=.5)ratio=20.;
        if(sk>=0&&apiFXNormalized&&apiFXNormalized(tr,fx,sk)<.5)knee=0.;
        dry=clamp01(value("COMP DryMix",0,0,100)/100.);
        if(compAutoOn(tr,fx,true))makeup+=.5*stripCompReduction(0.,threshold,ratio,knee);
      }
      else if(m==2){threshold=value("TOOLS Threshold",-25,-60,0);range=value("TOOLS Range",12,0,24);}
      else if(m==3){drive=std::pow(10.,value("SAT Drive",6,0,30)/20.);mix=clamp01(value("SAT Mix",100,0,100)/100.);outGain=std::pow(10.,value("SAT Output",0,-24,12)/20.);}
      else {inputGain=value("LIMIT Input",0,-12,24);ceiling=value("LIMIT Ceiling",-1,-12,0);}
      auto response=[&](double n){
        if(sat){
          const double in=n*2.-1.,origin=std::tanh(.18);
          const double wet=(std::tanh(in*drive+.18)-origin)/(1.-origin*origin);
          return ((in*(1.-mix)+wet*mix)*outGain+1.)*.5;
        }
        const double in=minDB+n*(maxDB-minDB);
        double out=in;
        if(m==0)out=in-(in<threshold?range:0.);
        else if(m==1){
          const double wet=std::pow(10.,(-stripCompReduction(in,threshold,ratio,knee)+makeup)/20.);
          out=in+20.*std::log10(std::max(1.e-12,dry+(1.-dry)*wet));
        }
        else if(m==2)out=in-std::min(range,std::max(0.,in-threshold));
        else if(m==4)out=std::min(ceiling,in+inputGain);
        return (out-minDB)/(maxDB-minDB);
      };
      // Gate threshold is a discontinuity: include both sides explicitly
      // so the plotted step does not depend on graph pixel spacing.
      std::vector<double> points;points.reserve(132);
      for(int i=0;i<=128;++i)points.push_back(i/128.);
      if(m==0){
        const double t=clamp01((threshold-minDB)/(maxDB-minDB));
        if(t>0.)points.push_back(std::max(0.,t-1e-7));points.push_back(t);
        std::sort(points.begin(),points.end());
      }
      bool gpuCurve=false;
      if(g_gpuPaintPanel>=0){
        std::vector<D2D1_POINT_2F> path;path.reserve(points.size());
        for(double n:points)path.push_back(D2D1::Point2F(float(gx+clamp01(n)*(gw-1)),float(gy+(1.-clamp01(response(n)))*(gh-1))));
        gpuCurve=g_gpu[g_gpuPaintPanel].addCurve(path,NuageGPU::bounds(gx,gy,gw,gh),enabled?accent:muted,1.8f);
      }
      if(!gpuCurve){
        std::vector<POINT> path;path.reserve(points.size());
        for(double n:points)path.push_back({plotX(n),plotY(response(n))});
        auto pen=SelectObject(dc,cachedPen(enabled?accent:muted,2));
        Polyline(dc,path.data(),(int)path.size());SelectObject(dc,pen);
      }
    }
    if(hasGR){
      const int mx=gx+gw+6,mw=std::max(3,meterW-5);
      LiveGR mtr{tr,m,mx,gy,mw,gh,true,cx+3,cy+ch-footH,cw-6,footH,tickFont,bg,grColor,shade(base,-8),ink};
      paintLiveGR(dc,mtr);
      if(panel>=0&&panel<2)g_liveGR[panel].push_back(mtr);
       else if(single)g_masterLiveGR.push_back(mtr);
      for(int i=0;i<=4;++i){
        const int yy=gy+(gh-1)*i/4;
        line(dc,mx+mw,yy,mx+mw+3,yy,muted);
      }
    }else label(dc,model?"": "TRANSFER CURVE",cx+3,cy+ch-footH,cw-6,footH,tickFont,muted,true);
  }
}
// ILP2 focused dynamics: physical encoder assignments are unchanged.
static void paintCompAutoSwitch(HDC dc,MediaTrack* tr,int fx,bool makeup,int x,int y,int w,int h,int font,COLORREF base,COLORREF accent){
  if(w<4||h<4)return;
  const bool available=compAutoParam(tr,fx,makeup)>=0,on=available&&compAutoOn(tr,fx,makeup);
  const COLORREF bg=on?accent:shade(base,-28);
  rect(dc,x,y,w,h,bg);nuageFrame(dc,x,y,w,h,shade(base,-12));
  label(dc,makeup?"AUTO MK":"AUTO REL",x+1,y,w-2,h,font,available?contrastInk(bg):shade(contrastInk(bg),-85),true,true);
}
// A single module-body renderer for Inline and Focus. Bind by current
// parameter identity; never change the physical encoder layouts.
struct StripVisualControl {Param read;int param=-1;std::string id;bool toggle=false;};
struct StripVisualHit {RECT r{};MediaTrack* tr=nullptr;int fx=-1,module=-1,strip=-1,param=-1;std::string id;bool toggle=false,focus=false;};
static std::vector<StripVisualHit> g_stripHits[2];
static void addStripVisual(std::vector<StripVisualControl>& controls,Param p,int param,const char* id,bool toggle){
  if(param<0||p.value=="--")return;
  for(const auto& c:controls)if(c.param==param)return;
  controls.push_back({p,param,id?id:"",toggle});
}
static std::vector<StripVisualControl> stripVisualControls(MediaTrack* tr,int m,bool focus,bool alt){
  std::vector<StripVisualControl> controls;
  const int fx=stripModuleFX(tr,m);const auto* model=stripModel(tr,m);
  if(!stripAvailable(tr,fx,m))return controls;
  if(!focus&&model){
    // Inline preview comes from the visual map, never the encoder pages.
    // Keep exactly the first four declared knobs, even when a binding
    // is unavailable (leave its cell blank rather than pulling in another).
    for(const auto& id:model->settings.inlineKnobs()){
      const auto* p=model->param(id);
      const int index=stripParam(tr,fx,p);
      controls.push_back({stripMappedRead(tr,fx,p),index,id,p&&p->kind=="toggle"});
    }
    return controls;
  }
  if(!focus)for(int k=0;k<2;++k){
    auto* p=stripInlineProfile(tr,m,k!=0);
    auto v=stripRead(tr,fx,m,k!=0);if(!model)v.title=stripSpecs[m].labels[k];
    addStripVisual(controls,v,stripInlineParam(tr,fx,m,k!=0),p?p->id.c_str():nullptr,p&&p->kind=="toggle");
  }
  for(int j=1;j<8;++j){
    const auto d=mappedDynSpec(tr,m,j,alt);if(!d.label||!d.param)continue;
    const auto* p=dynProfile(tr,m,d.param);
    auto v=model?mappedDynRead(tr,fx,m,d):dynRead(tr,fx,d);
    if(focus||controls.size()<4)
      addStripVisual(controls,v,dynParam(tr,fx,m,d.param),d.param,p&&p->kind=="toggle");
  }
  if(!focus)return controls; // legacy preview also has no extra switches
  // Keep parameter-specific push switches independent of their knob.
  for(int j=1;j<8;++j){
    const auto d=mappedDynSpec(tr,m,j,alt);if(!d.toggle)continue;
    const auto* p=dynProfile(tr,m,d.toggle);
    const int i=dynParam(tr,fx,m,d.toggle);
    if(i<0||!apiFXNormalized)continue;
    addStripVisual(controls,{d.button?d.button:"ON",apiFXNormalized(tr,fx,i)>=.5?"ON":"OFF",apiFXNormalized(tr,fx,i)},i,p?p->id.c_str():d.toggle,true);
  }
  return controls;
}
// Parameter-family tint is independent of the module's enabled state
// and the physical encoder assignment. Unknown parameters use neutral caps.
static COLORREF stripKnobCap(const std::string& id,const std::string& label){
  const std::string key=lowerParam(id+" "+label),name=lowerParam(label);
  const auto has=[&](const char* s){return key.find(s)!=std::string::npos;};
  if(has("freq")||has("hpf")||has("lpf")||has("filter")||has("cutoff")||has("bandwidth")||name=="q"||name=="lf"||name=="hf")return rgb(62,142,82);
  if(has("attack")||has("range")||has("drive")||has("output")||has("ceiling"))return rgb(153,66,62);
  if(has("threshold")||has("release")||has("input")||has("level")||has("hold"))return rgb(59,112,158);
  return rgb(112,119,122);
}
static void paintStripKnob(HDC dc,int cx,int cy,int r,double n,COLORREF base,COLORREF cap){
  if(r<3)return;
  // Shared geometry for GDI and Direct2D: a recessed shadow, raised rim,
  // sloped shoulder and satin cap lit from above. Remain within the cell.
  auto disc=[&](int x,int y,int radius,COLORREF fill){
    if(radius<1)return;
    if(g_gpuPaintPanel>=0){if(g_gpuRecording)g_gpu[g_gpuPaintPanel].addEllipse(x+.5f,y+.5f,float(radius),fill);return;}
    auto pen=SelectObject(dc,GetStockObject(NULL_PEN));auto brush=SelectObject(dc,cachedBrush(fill));
    Ellipse(dc,x-radius,y-radius,x+radius+1,y+radius+1);
    SelectObject(dc,brush);SelectObject(dc,pen);
  };
  const COLORREF shadow=shade(base,-38),rim=rgb(174,184,187),rimDark=rgb(68,76,79);
  disc(cx,cy+1,r,shadow);
  if(r>=7){
    disc(cx,cy,r-1,rim);
    disc(cx,cy+1,r-2,rimDark);
    disc(cx,cy,r-3,shade(cap,-30));
    disc(cx,cy-1,r-4,cap);
    if(r>=10)disc(cx,cy-2,r-5,mixColor(cap,rgb(235,239,242),.14));
  }else{
    disc(cx,cy,r-1,rim);
    disc(cx,cy,r-2,cap);
  }
  const double a=(-135.+270.*clamp01(n))*3.141592653589793/180.;
  const int r0=std::max(1,r/4),r1=std::max(2,r-3);
  const int x0=cx+(int)std::lround(std::sin(a)*r0),y0=cy-(int)std::lround(std::cos(a)*r0);
  const int x1=cx+(int)std::lround(std::sin(a)*r1),y1=cy-(int)std::lround(std::cos(a)*r1);
  line(dc,x0+1,y0+1,x1+1,y1+1,shade(cap,-42),2);
  line(dc,x0,y0,x1,y1,rgb(242,246,248),r>=7?2:1);
}
// A Focus module card uses the same explicit geometry as Channel Settings.
// No encoder-layer or encoder-order input is accepted here. Keep switches
// attached to their own knob and preserve holes in the two-column layout.
static int focusSettingsSwitchRows(const StripXML::SettingsLayout& layout,int row){
  int n=0;
  for(int col=1;col<=2;++col){
    auto it=layout.knobs.find({row,col});
    if(it!=layout.knobs.end())n=std::max(n,int(layout.switches.count(it->second)));
  }
  return n;
}
static void paintFocusSettingsControls(HDC dc,MediaTrack* tr,int panel,int strip,int m,int fx,
  const StripXML::Model& model,int x,int top,int w,int bottom,COLORREF base,COLORREF fg){
  const auto& layout=model.settings;
  const int available=bottom-top;
  if(layout.rows<1||available<1)return;
  int switchRows=0;
  for(int row=1;row<=layout.rows;++row)switchRows+=focusSettingsSwitchRows(layout,row);
  // Give every declared row room even on dense Gate/Comp modules.
  const int fs=std::clamp(available/std::max(1,layout.rows*4+switchRows),7,11);
  const int swH=switchRows?std::clamp(available/std::max(1,layout.rows*3+switchRows),8,fs+4):0;
  const int knobSpace=std::max(0,available-switchRows*swH);
  auto hit=[&](const StripXML::Parameter& p,int index,bool toggle,int bx,int by,int bw,int bh){
    if(panel>=0&&panel<2&&index>=0&&bw>0&&bh>0)g_stripHits[panel].push_back({{bx,by,bx+bw,by+bh},tr,fx,m,strip,index,p.id,toggle,true});
  };
  int by=top;
  for(int row=1;row<=layout.rows;++row){
    const int kh=row*knobSpace/layout.rows-(row-1)*knobSpace/layout.rows;
    const int extra=focusSettingsSwitchRows(layout,row)*swH;
    for(int col=1;col<=2;++col){
      auto it=layout.knobs.find({row,col});
      if(it==layout.knobs.end())continue; // intentional blank cell
      const auto* p=model.param(it->second);if(!p)continue;
      const int index=stripParam(tr,fx,p);
      const int bx=x+(col-1)*w/2,bw=x+col*w/2-bx;
      if(bw<5)continue;
      const auto value=stripMappedRead(tr,fx,p);
      const int textH=std::max(1,std::min(fs+1,kh/3));
      const int radius=std::max(0,std::min({18,bw/2-3,(kh-2*textH-2)/2}));
      if(index>=0&&value.value!="--"&&radius>=3)
        paintStripKnob(dc,bx+bw/2,by+radius+1,radius,value.norm,base,stripKnobCap(p->id,p->label));
      if(kh>=2*textH){
        label(dc,p->label,bx+1,by+kh-2*textH,bw-2,textH,fs,fg,true);
        label(dc,value.value,bx+1,by+kh-textH,bw-2,textH,fs,fg,true,true);
      }
      hit(*p,index,p->kind=="toggle",bx,by,bw,kh);
      int sy=by+kh;
      auto switches=layout.switches.equal_range(p->id);
      for(auto sw=switches.first;sw!=switches.second;++sw,sy+=swH){
        const auto* sp=model.param(sw->second);if(!sp)continue;
        const int pi=stripParam(tr,fx,sp);
        const bool on=pi>=0&&apiFXNormalized&&apiFXNormalized(tr,fx,pi)>=.5;
        const COLORREF face=on?mixColor(base,fg,.75):shade(base,-16);
        consoleSlot(dc,bx+2,sy,bw-4,std::max(1,swH-1),face,mixColor(base,fg,.28),3);
        label(dc,sp->label,bx+3,sy,bw-6,std::max(1,swH-1),fs,contrastInk(face),true);
        hit(*sp,pi,true,bx,sy,bw,swH);
      }
    }
    by+=kh+extra;
  }
}
static void paintStripBody(HDC dc,MediaTrack* tr,int panel,int strip,int m,int x,int y,int w,int h,COLORREF base,COLORREF ink,bool focus,bool alt){
  if(w<20||h<20||panel< -1||panel>=2)return;
  const int fx=stripModuleFX(tr,m);if(!stripAvailable(tr,fx,m))return;
  const COLORREF fg=mixColor(ink,contrastInk(base),.65),well=shade(base,-25);
  int top=y+2;
  const auto* settings=focus?stripModel(tr,m):nullptr;
  // Dynamics modules are instruments, not transfer-curve plots. Reserve
  // their available height for the actual controls and live GR indicator.
  if(meterGR(tr,m)>=0){
    const int mh=std::clamp(h/35,3,6);
    const COLORREF grBg=themeColor("vu_gr_bgcol",well),grInk=themeColor("vu_gr_fgcol",rgb(208,45,49));
    consoleSlot(dc,x+2,top,w-4,mh+2,grBg,shade(base,-10));
    LiveGR bar{tr,m,x+3,top+1,w-6,mh,false,0,0,0,0,10,grBg,grInk,0,0};
    paintLiveGR(dc,bar);if(panel>=0)g_liveGR[panel].push_back(bar);else g_masterLiveGR.push_back(bar);top+=mh+5;
  }
  if(settings){
    paintFocusSettingsControls(dc,tr,panel,strip,m,fx,*settings,x,top,w,y+h-2,base,fg);
    return;
  }
  // The legacy combined strip lacks XML ChannelSettings geometry; retain
  // its stable original layout instead of rearranging it when Alt is held.
  const auto controls=stripVisualControls(tr,m,focus,focus?false:alt);
  std::vector<StripVisualControl> knobs,switches;
  for(const auto& c:controls){
    // A toggle explicitly declared as a Knob remains a knob-shaped
    // preview cell, with toggle hit behavior. No separate switch rows.
    if(!focus){if(knobs.size()<4)knobs.push_back(c);}
    else (c.toggle?switches:knobs).push_back(c);
  }
  const int fs=std::clamp(h/17,8,11),swH=std::max(11,fs+3);
  const int swCols=std::max(1,std::min(4,w/38));
  const int swRows=((int)switches.size()+swCols-1)/swCols;
  const int bottom=y+h-2,swTop=bottom-swRows*swH;
  // Same two-row geometry for every inline processor, even if it has
  // only two or three controls. Focus retains its full layout.
  const int rows=focus?((int)knobs.size()+1)/2:2;
  const int rowH=rows?std::max(1,(swTop-top)/rows):0;
  auto hit=[&](const StripVisualControl& c,int bx,int by,int bw,int bh){
    if(panel>=0&&panel<2&&c.param>=0&&c.read.value!="--"&&bw>0&&bh>0)g_stripHits[panel].push_back({{bx,by,bx+bw,by+bh},tr,fx,m,strip,c.param,c.id,c.toggle,focus});
  };
  for(int i=0;i<(int)knobs.size();++i){
    const auto& c=knobs[i];const int bx=x+(i%2)*w/2,by=top+(i/2)*rowH,bw=w/2;
    if(rowH<12)break;
    if(c.param<0||c.read.value=="--")continue;
    const int textH=std::max(6,std::min(fs+1,rowH/3)),radius=std::max(0,std::min({focus?18:13,bw/2-3,(rowH-2*textH-2)/2}));
    const int cy=by+radius+1;
    if(radius>=3)paintStripKnob(dc,bx+bw/2,cy,radius,c.read.norm,base,stripKnobCap(c.id,c.read.title));
    label(dc,c.read.title,bx+1,by+rowH-2*textH,bw-2,textH,fs,fg,true);
    label(dc,c.read.value,bx+1,by+rowH-textH,bw-2,textH,fs,fg,true,true);
    hit(c,bx,by,bw,rowH);
  }
  for(int i=0;i<(int)switches.size();++i){
    const auto& c=switches[i];const int bx=x+(i%swCols)*w/swCols,by=swTop+(i/swCols)*swH,bw=w/swCols;
    if(by<top)continue;
    const COLORREF face=c.read.norm>=.5?mixColor(base,fg,.75):shade(base,-16);
    consoleSlot(dc,bx+2,by,bw-4,swH-1,face,mixColor(base,fg,.28),3);
    label(dc,c.read.title,bx+3,by,bw-6,swH-1,fs,contrastInk(face),true);
    hit(c,bx,by,bw,swH);
  }
}
static bool beginStripBody(HWND hwnd,int panel,int px,int py,bool focus){
  if(panel<0||panel>=2)return false;
  const POINT pt{px,py};
  for(const auto& h:g_stripHits[panel]){
    if(h.focus!=focus||!PtInRect(&h.r,pt)||!routeValid(h.tr)||stripModuleFX(h.tr,h.module)!=h.fx)continue;
    if(focus?(unitFocusTrack(panel)!=h.tr||g_unitFocus[panel].rack!=RackStrip):(trackAt(g_bank+panel*8+h.strip)!=h.tr||g_openRack!=RackStrip||g_stripPage!=h.module))continue;
    const auto* model=stripModel(h.tr,h.module);const auto* profile=model?model->param(h.id):nullptr;
    if(model&&(!profile||stripParam(h.tr,h.fx,profile)!=h.param))continue;
    if(!apiFXNormalized||!apiFXSetNormalized)continue;
    if(h.toggle){
      if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(nullptr);
      qFXWrite(h.tr,h.fx,h.param,apiFXNormalized(h.tr,h.fx,h.param)<.5?1.:0.,true,profile);
      if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(nullptr,"ReaNuage strip switch",-1);
      redrawNuageRacks();return true;
    }
    finishEQDrag();g_eqDrag={hwnd,h.tr,panel,h.strip,h.fx,h.module,px,false,false,StripXML::displayPosition(apiFXNormalized(h.tr,h.fx,h.param),profile),RackStrip,nullptr};
    g_eqDrag.stripParam=h.param;g_eqDrag.profileId=h.id;g_eqDrag.focusStrip=focus;SetCapture(hwnd);return true;
  }
  return false;
}
static void paintFocusDynamicsKnobs(HDC dc,MediaTrack* tr,int panel,int x,int y,int w,int h,COLORREF base,COLORREF ink){
  const int active=evoDynRole(g_evoDynFamily),hh=std::clamp(h/14,12,20);
  const auto order=stripOrder(tr);
  for(int j=0;j<6;++j){
    const int m=order[j],left=x+j*w/6,right=x+(j+1)*w/6,cw=right-left;
    g_stripOrderHits[panel].push_back({{left+3,y+2,right-3,y+2+hh},tr,m});
    if(m==5){const int eq=channelEQFX(tr);const COLORREF head=nuageEQGlobalOn(tr,eq)?rackTint(TintEQ):shade(base,7);
      rect(dc,left+1,y,cw-2,h,shade(base,-8));consoleSlot(dc,left+3,y+2,cw-6,hh,head,mixColor(head,ink,.3),5);
      label(dc,"EQ",left+5,y+2,cw-10,hh,std::clamp(hh-5,8,11),contrastInk(head),true,true);
      paintNuageEQGraph(dc,tr,eq,left+4,y+hh+4,cw-8,h-hh-6);continue;}
    const int fx=stripModuleFX(tr,m);const bool on=stripOn(tr,fx,m)&&(!apiFXGetEnabled||apiFXGetEnabled(tr,fx));
    const COLORREF accent=rackStripColor(m),head=on?accent:shade(base,7);
    rect(dc,left+1,y,cw-2,h,shade(base,-8));
    consoleSlot(dc,left+3,y+2,cw-6,hh,head,mixColor(head,ink,.3),5);
    label(dc,stripTitle(tr,m),left+5,y+2,cw-10,hh,std::clamp(hh-5,8,11),contrastInk(head),true,true);
    paintStripBody(dc,tr,panel,-1,m,left+4,y+hh+4,cw-8,h-hh-6,base,ink,true,false);
    if(m==active)consoleOutline(dc,left+1,y,cw-2,h,mixColor(base,contrastInk(base),.45),5);
  }
}
// Preserve the original REAPER meter conversion (-60..+3 dB).
// The Nuage treatment is purely a foreground scale overlay.
static double nuageMeterDepth(double db){return EvoInline::meterDepth(db);}
static void paintNuageMeterScale(HDC dc,int x,int top,int w,int h,int font,COLORREF bg,COLORREF ink,
                                 int dirtyTop,int dirtyBottom,int dirtyLeft,int dirtyRight,bool mutedScale){
  if(w<2||h<1||dirtyBottom<=dirtyTop||dirtyRight<=dirtyLeft)return;
  const int saved=SaveDC(dc);if(!saved)return;
  const int clipped=IntersectClipRect(dc,std::max(x,dirtyLeft),std::max(top,dirtyTop),
    std::min(x+w,dirtyRight),std::min(top+h,dirtyBottom));
  if(clipped==NULLREGION||clipped==ERROR){RestoreDC(dc,saved);return;}
  const int left=x+1,right=x+w-1,mid=x+w/2;
  const int fs=std::max(5,std::min({font,w-2,std::max(5,h/15)}));
  // Preserve theme tint, but enforce readable contrast on dark meter wells.
  const double lum=.2126*GetRValue(ink)+.7152*GetGValue(ink)+.0722*GetBValue(ink);
  const COLORREF number=mutedScale?rgb(115,115,117):(lum<190.?mixColor(ink,RGB(255,255,255),(190.-lum)/(255.-lum)):ink);
  const COLORREF tick=mutedScale?rgb(90,90,92):mixColor(bg,number,.73);
  const COLORREF shadow=RGB(12,12,12);
  const int halfGap=std::min((w-2)/2,std::max(3,fs*3/4));
  for(int db=0;db>=-60;db-=6){
    const int yy=std::clamp(top+(int)std::lround(h*nuageMeterDepth(db)),top,top+h-1);
    const bool named=w>=12&&(db==0||h*6./63.>=fs+1||db%12==0);
    const int ty=std::clamp(yy-fs/2,top,std::max(top,top+h-fs-1));
    const int radius=0;
    if(yy+radius<dirtyTop&&(!named||ty+fs+2<=dirtyTop))continue;
    if(yy-radius>=dirtyBottom&&(!named||ty>=dirtyBottom))continue;
    if(named){
      if(mid-halfGap>left)line(dc,left,yy,mid-halfGap,yy,tick);
      if(mid+halfGap<right)line(dc,mid+halfGap,yy,right,yy,tick);
      const std::string name=std::to_string(-db);
      label(dc,name,mid-halfGap,ty+1,2*halfGap+1,fs+1,fs,shadow,true);
      label(dc,name,mid-halfGap,ty,2*halfGap+1,fs+1,fs,number,true);
    }else line(dc,left,yy,right,yy,tick);
  }
  RestoreDC(dc,saved);
}
// The bar state belongs to the persistent panel bitmap, not the audio thread.
struct MeterPixels {
  int channels=0;std::array<int,16> height{};
  ULONGLONG lastPoll=0,quietSince=0;
  int lastPlayState=-1;
};
// UI-thread sample cache; reuse only within 8 ms, including Master MFD.
struct MeterSample {ULONGLONG at=0;int channels=0;std::array<double,16> peak{};};
static std::map<MediaTrack*,MeterSample> g_meterSamples;
static ReaProject* g_meterSampleProject=nullptr;
static const MeterSample& meterSample(MediaTrack* tr,int count,ULONGLONG now){
  auto* project=wheelProject();
  if(project!=g_meterSampleProject||g_meterSamples.size()>=64){g_meterSamples.clear();g_meterSampleProject=project;}
  auto& sample=g_meterSamples[tr];
  count=std::clamp(count,1,16);
  if(sample.at&&now-sample.at<=8&&sample.channels>=count){++g_meterPerf.cacheHits;return sample;}
  sample.at=now;sample.channels=count;
  for(int c=0;c<count;++c){sample.peak[c]=apiGetTrackUIPeak?apiGetTrackUIPeak(tr,c):0.;if(apiGetTrackUIPeak)++g_meterPerf.peakQueries;}
  return sample;
}
struct MeterSideState {int arrowY=-1,grPixels=-1;};
struct LiveMeterLayout {
  MediaTrack* tr=nullptr;int x=0,right=0,top=0,bottom=0,height=0,scaleW=0,faderW=0;
  COLORREF bg=0,ink=0,base=0;
  MeterPixels pixels{};MeterSideState side{};std::string gain;
  COLORREF grInk=0,grBg=0;
  bool evoInline=false;
};
static LiveMeterLayout g_liveMeters[2][8]{};
struct FocusMeter {MediaTrack* track=nullptr;int x=0,y=0,w=0,h=0;MeterPixels pixels{};COLORREF ink=0;int font=10;MeterSideState side{};int grW=0,arrowW=0;COLORREF bg=0,grInk=0,grBg=0;bool evo=false;};
static FocusMeter g_focusMeter[2]{};

// Cache the actual destination-size PPM gradient, with colours anchored to
// the dB scale. Only the newly exposed rows are copied when the bar rises.
struct MeterGradient {
  HDC dc=nullptr;HBITMAP bitmap=nullptr;HGDIOBJ old=nullptr;
  ~MeterGradient(){if(dc&&old)SelectObject(dc,old);if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);}
};
static std::map<std::tuple<int,int,bool,COLORREF,bool>,std::unique_ptr<MeterGradient>> g_meterGradients;
static std::map<std::array<unsigned long long,4>,std::unique_ptr<MeterGradient>> g_grGradients;
// Refresh at UI cadence, not for each bar or each changed pixel.
static void refreshRackPalette(){
  static ULONGLONG checked=0;const auto now=GetTickCount64();
  if(checked&&now-checked<200)return;checked=now;
  auto next=g_rackTint;
  for(int i=0;i<TintCount;++i)next[i]=themeColor(rackTintSpecs[i].key,rackTintSpecs[i].fallback);
  const bool artChanged=ThemeArt::refresh();
  if(next==g_rackTint&&!artChanged)return;
  bool meterChanged=artChanged;for(int i=TintMeterTop;i<TintCount;++i)meterChanged|=next[i]!=g_rackTint[i];
  g_rackTint=next;++g_rackTintRevision;
  if(meterChanged)g_meterGradients.clear();
  g_grGradients.clear();
  for(int i=0;i<2;++i){g_livePaintPending[i]=false;if(g_windows[i])InvalidateRect(g_windows[i],nullptr,FALSE);}
}
static const std::array<DWORD,256>& meterRamp(){
  static std::array<DWORD,256> ramp{};
  static unsigned long long revision=~0ULL;
  if(revision==g_rackTintRevision)return ramp;
  revision=g_rackTintRevision;
  // Keep the theme clip transition at 0 dB on the original REAPER scale.
  const double zero=nuageMeterDepth(0.);
  for(int i=0;i<256;++i){
    const double t=i/255.;
    const COLORREF c=t<zero?rackTint(TintMeterClip):
      t<.5?mixColor(rackTint(TintMeterTop),rackTint(TintMeterMid),(t-zero)/(.5-zero)):
      mixColor(rackTint(TintMeterMid),rackTint(TintMeterBottom),(t-.5)*2.);
    ramp[i]=(DWORD(GetRValue(c))<<16)|(DWORD(GetGValue(c))<<8)|DWORD(GetBValue(c));
    uint32_t pixel=(uint32_t)ramp[i];ThemeArt::meterPixel(0,i,1,256,true,pixel,pixel);ramp[i]=pixel;
  }
  return ramp;
}
static const std::array<DWORD,256>* meterDimRamp(){
  static std::array<DWORD,256> ramp{};static unsigned long long revision=~0ULL;static bool available=false;
  if(revision!=g_rackTintRevision){revision=g_rackTintRevision;available=ThemeArt::get("meter_strip_v.png")!=nullptr;
    for(int i=0;i<256;++i){uint32_t pixel=0;available=ThemeArt::meterPixel(0,i,1,256,false,0,pixel)&&available;ramp[i]=pixel;}}
  return available?&ramp:nullptr;
}
static HDC meterGradient(HDC dc,int w,int h,bool lit,COLORREF bg,bool evo=false){
  const auto key=std::make_tuple(w,h,lit,bg,evo);
  auto it=g_meterGradients.find(key);
  if(it!=g_meterGradients.end())return it->second->dc;
  // Bounded cache: window resizing cannot accumulate unlimited bitmaps.
  if(g_meterGradients.size()>=64)g_meterGradients.clear();
  auto g=std::make_unique<MeterGradient>();
  g->dc=CreateCompatibleDC(dc);
  if(!g->dc)return nullptr;
  BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
  info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;
  info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
  void* bits=nullptr;g->bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
  if(!g->bitmap||!bits)return nullptr;
  auto* pixels=static_cast<DWORD*>(bits);const auto& ramp=meterRamp();
  for(int y=0;y<h;++y){
    const int k=h>1?y*255/(h-1):0;
    DWORD color=lit?ramp[k]:((DWORD(GetRValue(bg))<<16)|(DWORD(GetGValue(bg))<<8)|DWORD(GetBValue(bg)));
    if(evo)color=EvoInline::meterPixel(y,h,lit);
    else if(!lit){uint32_t pixel=(uint32_t)color;ThemeArt::meterPixel(0,y,1,h,false,pixel,pixel);color=pixel;}
    std::fill_n(pixels+(size_t)y*w,w,color);
  }
  g->old=SelectObject(g->dc,g->bitmap);
  if(!g->old||g->old==HGDI_ERROR){g->old=nullptr;return nullptr;}
  const auto out=g->dc;g_meterGradients.emplace(key,std::move(g));return out;
}
static bool paintMeterSlice(HDC dc,int x,int bottom,int w,int fullH,int low,int high,bool lit=true,COLORREF bg=RGB(0,0,0),bool evo=false){
  if(w<=0||fullH<=0)return false;
  low=std::clamp(low,0,fullH);high=std::clamp(high,0,fullH);
  if(high<=low)return true;
  if(HDC gradient=meterGradient(dc,w,fullH,lit,bg,evo))
    return BitBlt(dc,x,bottom-high,w,high-low,gradient,0,fullH-high,SRCCOPY)!=0;
  if(evo){for(int y=fullH-high;y<fullH-low;++y){const auto px=EvoInline::meterPixel(y,fullH,lit);rect(dc,x,bottom-fullH+y,w,1,RGB((px>>16)&255,(px>>8)&255,px&255));}return true;}
  if(!lit){rect(dc,x,bottom-high,w,high-low,bg);return true;}
  // Resource exhaustion fallback retains the original clipped gradient path.
  BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
  info.bmiHeader.biWidth=1;info.bmiHeader.biHeight=-256;
  info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
  const int saved=SaveDC(dc);if(!saved)return false;
  IntersectClipRect(dc,x,bottom-high,x+w,bottom-low);
  const int result=StretchDIBits(dc,x,bottom-fullH,w,fullH,0,0,1,256,meterRamp().data(),&info,DIB_RGB_COLORS,SRCCOPY);
  RestoreDC(dc,saved);return result!=GDI_ERROR&&result!=0;
}
static void paintNuendoMeter(HDC dc,int x,int bottom,int w,int h,int fullH){
  paintMeterSlice(dc,x,bottom,w,fullH,0,h);
}
static void meterDirty(HWND hwnd,int x,int y,int w,int h){
  if(!hwnd||w<=0||h<=0)return;
  RECT r{x,y,x+w,y+h};
  InvalidateRect(hwnd,&r,FALSE);
}
static bool paintMeterBars(HDC dc,HWND hwnd,MediaTrack* tr,int left,int top,int width,int height,
                           COLORREF bg,MeterPixels& state,bool full,bool focus,COLORREF scaleInk,int scaleFont,bool mutedScale=false,bool separateScale=false){
  if(width<=0||height<=0)return false;
  const auto now=GetTickCount64();
  const int play=apiPlayState?apiPlayState():0;
  const bool transportChanged=play!=state.lastPlayState;
  const bool quiet=state.quietSince&&now-state.quietSince>=500;
  const ULONGLONG interval=(play&5)?32:48;
  if(!full&&!transportChanged&&quiet&&state.lastPoll&&now-state.lastPoll+1<interval){
    ++g_meterPerf.silentSkips;return false;
  }
  const int ch=std::min(full||state.channels<1?channelCount(tr):state.channels,width);
  const int gap=separateScale?EvoInline::meterGap(width,ch):focus?(width>=ch*3?1:0):(width>=ch*4?2:width>=ch*2?1:0);
  const int usable=std::max(ch,width-gap*(ch-1)),bottom=top+height;
  const bool reset=full||ch!=state.channels;
  if(reset){if(g_gpuPaintPanel!=2)rect(dc,left,top,width,height,bg);state.height.fill(0);if(ch!=state.channels)state.quietSince=0;state.channels=ch;}
  state.lastPoll=now;state.lastPlayState=play;
  const auto& sample=meterSample(tr,ch,now);
  bool signal=false;
  int dirtyTop=bottom,dirtyBottom=top,dirtyLeft=left+width,dirtyRight=left;
  std::array<RECT,16> changedSlices{};int changedCount=0;
  for(int c=0;c<ch;++c){
    const int bx=left+c*usable/ch+c*gap,barW=(c+1)*usable/ch-c*usable/ch;
    const double peak=sample.peak[c];
    const int h=separateScale?EvoInline::meterLevel(ampDB(peak),height):(int)std::lround(height*(1.-nuageMeterDepth(ampDB(peak))));
    signal|=h>0;
    const int old=state.height[c];
    if(reset&&g_gpuPaintPanel<0)paintMeterSlice(dc,bx,bottom,barW,height,0,height,false,bg,separateScale);
    if(h==old)continue;
    if(g_gpuPaintPanel<0){
      if(h>old){if(!paintMeterSlice(dc,bx,bottom,barW,height,old,h,true,bg,separateScale))continue;}
      else paintMeterSlice(dc,bx,bottom,barW,height,h,old,false,bg,separateScale);
    }
    state.height[c]=h;
    if(!reset)changedSlices[changedCount++]={bx,bottom-std::max(h,old),bx+barW,bottom-std::min(h,old)};
    dirtyTop=std::min(dirtyTop,bottom-std::max(h,old));
    dirtyBottom=std::max(dirtyBottom,bottom-std::min(h,old));
    dirtyLeft=std::min(dirtyLeft,bx);dirtyRight=std::max(dirtyRight,bx+barW);
  }
  if(signal)state.quietSince=0;else if(!state.quietSince||transportChanged)state.quietSince=now;
  if(g_gpuPaintPanel>=0){
    if(reset){gpuDirty(hwnd,left,top,width,height);return true;}
    if(dirtyBottom>dirtyTop){gpuDirty(hwnd,dirtyLeft,dirtyTop,dirtyRight-dirtyLeft,dirtyBottom-dirtyTop);return true;}
    return false;
  }
  if(separateScale){
    if(reset){meterDirty(hwnd,left,top,width,height);return true;}
    if(dirtyBottom>dirtyTop){meterDirty(hwnd,dirtyLeft,dirtyTop,dirtyRight-dirtyLeft,dirtyBottom-dirtyTop);return true;}
    return false;
  }
  // The bars are drawn first. Reapply the same scale only to the changed
  // rectangle so partial 60 Hz blits cannot erase its lines or numbers.
  if(reset){
    paintNuageMeterScale(dc,left,top,width,height,scaleFont,bg,scaleInk,top,bottom,left,left+width,mutedScale);
    meterDirty(hwnd,left,top,width,height);return true;
  }
  if(dirtyBottom>dirtyTop){
    // Clip to actual refreshed slices, not their bounding box. Repeated
    // antialiased text over untouched pixels would accumulate opacity.
    bool overlaid=false;
    if(changedCount>1){
      HRGN region=CreateRectRgn(0,0,0,0),part=CreateRectRgn(0,0,0,0);
      if(region&&part){
        bool ok=true;
        for(int i=0;i<changedCount&&ok;++i){
          const auto& r=changedSlices[i];
          ok=SetRectRgn(part,r.left,r.top,r.right,r.bottom)!=0&&CombineRgn(region,region,part,RGN_OR)!=ERROR;
        }
        const int saved=ok?SaveDC(dc):0;
        if(saved){
          const int clip=ExtSelectClipRgn(dc,region,RGN_AND);
          if(clip!=ERROR){
            paintNuageMeterScale(dc,left,top,width,height,scaleFont,bg,scaleInk,dirtyTop,dirtyBottom,dirtyLeft,dirtyRight,mutedScale);
            overlaid=true;
          }
          RestoreDC(dc,saved);
        }
      }
      if(part)DeleteObject(part);if(region)DeleteObject(region);
    }
    if(!overlaid)for(int i=0;i<changedCount;++i){
      const auto& r=changedSlices[i];
      paintNuageMeterScale(dc,left,top,width,height,scaleFont,bg,scaleInk,r.top,r.bottom,r.left,r.right,mutedScale);
    }
    meterDirty(hwnd,dirtyLeft,dirtyTop,dirtyRight-dirtyLeft,dirtyBottom-dirtyTop);return true;
  }
  return false;
}
// The side meter is compressor attenuation only, matching Nuage.
static double channelGR(MediaTrack* tr){return std::clamp(meterGR(tr,1),0.,24.);}
static HDC grGradient(HDC dc,int w,int h,COLORREF fill,COLORREF bg){
  if(w<=0||h<=0)return nullptr;
  const std::array<unsigned long long,4> key{{(unsigned long long)w,(unsigned long long)h,fill,bg}};
  auto it=g_grGradients.find(key);if(it!=g_grGradients.end())return it->second->dc;
  if(g_grGradients.size()>=64)g_grGradients.clear();
  auto g=std::make_unique<MeterGradient>();g->dc=CreateCompatibleDC(dc);
  if(!g->dc)return nullptr;
  g->bitmap=CreateCompatibleBitmap(dc,w,h);if(!g->bitmap)return nullptr;
  g->old=SelectObject(g->dc,g->bitmap);
  if(!g->old||g->old==HGDI_ERROR){g->old=nullptr;return nullptr;}
  nuageGradient(g->dc,0,0,w,h,shade(fill,-30),fill);
  for(int y=4;y<h;y+=4)line(g->dc,0,y,w,y,mixColor(fill,bg,.35));
  const auto out=g->dc;g_grGradients.emplace(key,std::move(g));return out;
}
static bool paintChannelGR(HDC dc,HWND hwnd,MediaTrack* tr,int left,int top,int height,int grW,COLORREF grInk,COLORREF grBg,MeterSideState& state,bool full){
  if(grW<2||height<1)return false;
  const int gx=left-grW,inner=std::max(1,grW-2);
  const int pixels=(int)std::lround(height*channelGR(tr)/24.);
  if(!full&&pixels==state.grPixels){++g_meterPerf.grSkips;return false;}
  const int old=full?0:std::max(0,state.grPixels),lo=std::min(old,pixels),hi=std::max(old,pixels);
  if(full||state.grPixels<0)rect(dc,gx,top,grW,height,grBg);
  if(g_gpuPaintPanel>=0){
    if(full||state.grPixels<0)gpuDirty(hwnd,gx,top,grW,height);
    else gpuDirty(hwnd,gx+1,top+lo,inner,hi-lo);
    state.grPixels=pixels;++g_meterPerf.grDraws;return true;
  }
  if(pixels>old){
    HDC src=grGradient(dc,inner,height,grInk,grBg);
    if(!src||!BitBlt(dc,gx+1,top+old,inner,pixels-old,src,0,old,SRCCOPY))
      rect(dc,gx+1,top+old,inner,pixels-old,grInk);
  }else if(pixels<old)rect(dc,gx+1,top+pixels,inner,old-pixels,grBg);
  if(full||state.grPixels<0)meterDirty(hwnd,gx,top,grW,height);
  else meterDirty(hwnd,gx+1,top+lo,inner,hi-lo);
  state.grPixels=pixels;++g_meterPerf.grDraws;return true;
}
static bool paintMeterSides(HDC dc,HWND hwnd,MediaTrack* tr,int left,int top,int width,int height,
                            int grW,int arrowW,COLORREF bg,COLORREF ink,COLORREF grInk,COLORREF grBg,
                            MeterSideState& state,double depth,bool full){
  if(width<1||height<1)return false;
  bool dirty=false;
  const int arrowX=left+width;
  const int radius=std::max(1,std::min({4,arrowW-1,std::max(1,(height-1)/2)}));
  const int yy=std::clamp(top+(int)std::lround(clamp01(depth)*(height-1)),top+radius,std::max(top+radius,top+height-1-radius));
  if(arrowW>=3&&(full||yy!=state.arrowY)){
    const int old=state.arrowY;
    if(g_gpuPaintPanel<0){
      if(full)rect(dc,arrowX,top,arrowW,height,bg);
      else if(old>=0)rect(dc,arrowX,std::max(top,old-radius),arrowW,std::min(top+height,old+radius+1)-std::max(top,old-radius),bg);
      const COLORREF marker=mixColor(ink,contrastInk(bg),.80);
      POINT p[]={{arrowX,yy},{arrowX+arrowW-1,yy-radius},{arrowX+arrowW-1,yy+radius}};
      auto pen=SelectObject(dc,GetStockObject(NULL_PEN));auto brush=SelectObject(dc,cachedBrush(marker));
      Polygon(dc,p,3);SelectObject(dc,brush);SelectObject(dc,pen);
    }
    state.arrowY=yy;
    if(full||old<0)meterDirty(hwnd,arrowX,top,arrowW,height);
    else{const int lo=std::max(top,std::min(old,yy)-radius),hi=std::min(top+height,std::max(old,yy)+radius+1);meterDirty(hwnd,arrowX,lo,arrowW,hi-lo);}
    dirty=true;
  }
  if(full)dirty|=paintChannelGR(dc,hwnd,tr,left,top,height,grW,grInk,grBg,state,true);
  return dirty;
}
static bool paintMeterFader(HDC dc,HWND hwnd,LiveMeterLayout& l,int panel,int strip,bool full){
  auto Y=[&](int v){return (int)std::lround(v*l.height/768.);};
  const int x=l.x,right=l.right,w=right-x,mH=l.bottom-l.top;
  const double vol=surfaceVolume(l.tr),db=ampDB(vol);
  const auto b=g_flip?flipBinding(panel,strip):FlipBinding{};
  // The arrow shares the peak scale in normal mode, so unity is at 0 dB.
  // In Flip it continues to represent the assigned fader parameter.
  const double depth=g_flip?1.-flipNorm(b):nuageMeterDepth(db);
  const int left=x+l.scaleW,width=right-l.faderW-left;
  bool dirty=paintMeterSides(dc,hwnd,l.tr,left,l.top,width,mH,l.scaleW-3,l.faderW-3,l.bg,l.ink,l.grInk,l.grBg,l.side,depth,full);
  char gain[24]{};
  if(g_flip)std::snprintf(gain,sizeof(gain),"%s",flipValue(b).c_str());
  else if(vol>0)std::snprintf(gain,sizeof(gain),"%+.1f dB",db);else std::snprintf(gain,sizeof(gain),"-inf dB");
  if(full||l.gain!=gain){
    l.gain=gain;
    rect(dc,x+3,l.bottom+Y(3),w-6,Y(17),l.bg);
    if(g_gpuPaintPanel<0)label(dc,l.gain,x+3,l.bottom+Y(3),w-6,Y(17),std::max(8,Y(11)),mixColor(l.ink,contrastInk(l.bg),.86),true);
    meterDirty(hwnd,x+3,l.bottom+Y(3),w-6,Y(17));dirty=true;
  }
  return dirty;
}
static bool paintFocusSides(HDC dc,HWND hwnd,FocusMeter& m,bool full){
  if(m.evo)return false;
  return paintMeterSides(dc,hwnd,m.track,m.x,m.y,m.w,m.h,m.grW,m.arrowW,m.bg,m.ink,m.grInk,m.grBg,m.side,
                         nuageMeterDepth(ampDB(surfaceVolume(m.track))),full);
}
static void paintLiveMeter(HDC dc,LiveMeterLayout& l,int panel,int strip){
  if(!routeValid(l.tr)||l.bottom<=l.top)return;
  const int left=l.x+l.scaleW,width=l.right-l.faderW-left;
  paintMeterBars(dc,nullptr,l.tr,left,l.top,width,l.bottom-l.top,l.bg,l.pixels,true,false,l.ink,std::max(8,(int)std::lround(10*l.height/768.)),true);
  paintMeterFader(dc,nullptr,l,panel,strip,true);
}
// GPU drawing consumes only the pixel state already sampled on the UI thread.
// One cached one-pixel-wide raster per height and state, shared by all
// lanes. Direct2D clips the lit texture rather than issuing a fill per LED.
static std::shared_ptr<const std::vector<uint32_t>> evoMeterBitmap(int h,bool lit){
  static std::map<std::pair<int,bool>,std::shared_ptr<const std::vector<uint32_t>>> cache;
  const auto key=std::make_pair(h,lit);
  auto it=cache.find(key);if(it!=cache.end())return it->second;
  if(cache.size()>=48)cache.clear();
  auto p=std::make_shared<std::vector<uint32_t>>(h);
  for(int y=0;y<h;++y)(*p)[y]=EvoInline::meterPixel(y,h,lit);
  return cache.emplace(key,p).first->second;
}
static void gpuPeakBars(NuageGPU::Renderer& out,const MeterPixels& state,int left,int top,int width,int height,
                        COLORREF bg,COLORREF ink,int font,bool focus,bool mutedScale=false,bool separateScale=false){
  if(state.channels<1||width<1||height<1)return;
  const int ch=std::min(state.channels,width);
  const int gap=separateScale?EvoInline::meterGap(width,ch):focus?(width>=ch*3?1:0):(width>=ch*4?2:width>=ch*2?1:0);
  const int usable=std::max(ch,width-gap*(ch-1)),bottom=top+height;
  out.clip(left,top,width,height);
  for(int c=0;c<ch;++c){
    const int bx=left+c*usable/ch+c*gap,barW=(c+1)*usable/ch-c*usable/ch;
    const int level=std::clamp(state.height[c],0,height);
    if(separateScale){
      const auto dim=evoMeterBitmap(height,false),lit=evoMeterBitmap(height,true);
      if(!out.liveMeterBitmap(dim,bx,top,barW,height,height))out.fill(bx,top,barW,height,rgb(16,22,25));
      if(level>0&&!out.liveMeterBitmap(lit,bx,top,barW,height,level))out.fill(bx,bottom-level,barW,level,rgb(118,206,131));
    }else{out.dim(bx,bottom,barW,height);out.peak(bx,bottom,barW,height,level);}
  }
  if(width>=2&&!separateScale){
    const int l=left+1,r=left+width-1,mid=left+width/2;
    const int fs=std::max(5,std::min({font,width-2,std::max(5,height/15)}));
    const double lum=.2126*GetRValue(ink)+.7152*GetGValue(ink)+.0722*GetBValue(ink);
    const COLORREF number=mutedScale?rgb(115,115,117):(lum<190.?mixColor(ink,RGB(255,255,255),(190.-lum)/(255.-lum)):ink);
    const COLORREF tick=mutedScale?rgb(90,90,92):mixColor(bg,number,.73);
    const int halfGap=std::min((width-2)/2,std::max(3,fs*3/4));
    for(int db=0;db>=-60;db-=6){
      const int y=std::clamp(top+(int)std::lround(height*nuageMeterDepth(db)),top,bottom-1);
      const bool named=width>=12&&(db==0||height*6./63.>=fs+1||db%12==0);
      if(named){
        const int ty=std::clamp(y-fs/2,top,std::max(top,bottom-fs-1));
        out.fill(l,y,mid-halfGap-l,1,tick);out.fill(mid+halfGap,y,r-mid-halfGap,1,tick);
        const auto name=std::to_wstring(-db);
        out.text(name.c_str(),UINT32(name.size()),mid-halfGap,ty+1,2*halfGap+1,fs+1,fs,RGB(12,12,12));
        out.text(name.c_str(),UINT32(name.size()),mid-halfGap,ty,2*halfGap+1,fs+1,fs,number);
      }else out.fill(l,y,r-l,1,tick);
    }
  }
  out.unclip();
}
static void gpuCompressorGR(NuageGPU::Renderer& out,const MeterSideState& state,int left,int top,int height,
                             int grW,COLORREF ink,COLORREF bg){
  if(grW<2||height<1||state.grPixels<=0)return;
  const int gx=left-grW+1,inner=std::max(1,grW-2),n=std::min(height,state.grPixels);
  // Match the legacy segmented GR tint; native GPU fills, no readback.
  for(int y=0;y<n;y+=4){
    const int h=std::min(4,n-y);
    out.fill(gx,top+y,inner,h,mixColor(shade(ink,-30),ink,double(y)/std::max(1,height-1)));
    if(y>0)out.fill(gx,top+y,inner,1,mixColor(ink,bg,.35));
  }
}
static void gpuModuleGR(NuageGPU::Renderer& out,const LiveGR& m){
  if(m.w<1||m.h<1||m.lastPixels<0)return;
  const int n=std::clamp(m.lastPixels,0,m.vertical?m.h:m.w);
  // Repaint only the live interior of the static meter well.
  if(m.vertical)out.fill(m.x,m.y,m.w,n,m.fill);
  else out.fill(m.x+m.w-n,m.y,n,m.h,m.fill);
  if(m.vertical&&m.lastText!=-2){
    wchar_t buf[32]{};
    if(m.lastText>=0)std::swprintf(buf,32,L"GR %.1f dB",m.lastText/10.);
    else std::swprintf(buf,32,L"GR --");
    out.text(buf,UINT32(std::wcslen(buf)),m.tx,m.ty,m.tw,m.th,m.font,m.ink,true);
  }
}
static void gpuArrow(NuageGPU::Renderer& out,const MeterSideState& state,int x,int top,int height,int w,COLORREF bg,COLORREF ink){
  if(w<3||height<1||state.arrowY<0)return;
  const int radius=std::max(1,std::min({4,w-1,std::max(1,(height-1)/2)}));
  out.fill(x,top,w,height,bg);out.clip(x,top,w,height);
  out.triangle(x,state.arrowY,w,radius,mixColor(ink,contrastInk(bg),.80));out.unclip();
}
static void gpuPanelMeters(NuageGPU::Renderer& out,int panel){
  for(const auto& meter:g_liveGR[panel])gpuModuleGR(out,meter);
  const auto& m=g_focusMeter[panel];
  if(m.track&&m.pixels.channels>0){
    gpuPeakBars(out,m.pixels,m.x,m.y,m.w,m.h,m.bg,m.ink,m.font,true,true,m.evo);
    gpuCompressorGR(out,m.side,m.x,m.y,m.h,m.grW,m.grInk,m.grBg);
    gpuArrow(out,m.side,m.x+m.w,m.y,m.h,m.arrowW,m.bg,m.ink);
    return;
  }
  for(const auto& l:g_liveMeters[panel]){
    if(!l.tr||l.pixels.channels<1||l.bottom<=l.top)continue;
    const int left=l.x+l.scaleW,width=l.right-l.faderW-left,h=l.bottom-l.top;
    gpuPeakBars(out,l.pixels,left,l.top,width,h,l.bg,l.ink,std::max(8,(int)std::lround(10*l.height/768.)),false,true,l.evoInline);
    if(l.evoInline)continue;
    gpuCompressorGR(out,l.side,left,l.top,h,l.scaleW-3,l.grInk,l.grBg);
    gpuArrow(out,l.side,left+width,l.top,h,l.faderW-3,l.bg,l.ink);
    auto Y=[&](int v){return (int)std::lround(v*l.height/768.);};
    const std::wstring gain(l.gain.begin(),l.gain.end());
    out.fill(l.x+3,l.bottom+Y(3),l.right-l.x-6,Y(17),l.bg);
    out.text(gain.c_str(),UINT32(gain.size()),l.x+3,l.bottom+Y(3),l.right-l.x-6,Y(17),std::max(8,Y(11)),mixColor(l.ink,contrastInk(l.bg),.86));
  }
}
static MediaTrack* evoFocusDisplayTrack(int panel){return unitFocused(panel)?unitFocusTrack(panel):PluginEdit::active(panel)?PluginEdit::units[panel].track:nullptr;}
static void paintFocusMeterLive(HDC dc,int panel){
  auto& m=g_focusMeter[panel];
  if(!m.track||m.track!=evoFocusDisplayTrack(panel)||!routeValid(m.track)||m.w<1||m.h<1)return;
  paintMeterBars(dc,nullptr,m.track,m.x,m.y,m.w,m.h,m.bg,m.pixels,true,true,m.ink,m.font,true,m.evo);
  paintFocusSides(dc,nullptr,m,true);
}
// Fast ticks modify the persistent bitmap directly, then request only
// the changed rectangles. WM_PAINT simply copies those pixels to the screen.
static bool updateLivePanel(HWND hwnd,int panel,bool controls){
  GPUPaintScope gpuScope(panel);
  PerfScope perf(PerfLive);HDC dc=g_frameDCs[panel];bool dirty=false;++g_meterPerf.meterTicks[panel];
  if(unitFocused(panel)||PluginEdit::active(panel)){
    auto& m=g_focusMeter[panel];
    if(m.track&&m.track==evoFocusDisplayTrack(panel)&&routeValid(m.track)){
      dirty|=paintMeterBars(dc,hwnd,m.track,m.x,m.y,m.w,m.h,m.bg,m.pixels,false,true,m.ink,m.font,true,m.evo);
      dirty|=paintChannelGR(dc,hwnd,m.track,m.x,m.y,m.h,m.grW,m.grInk,m.grBg,m.side,false);
    }
  }else for(int i=0;i<8;++i){
    auto& l=g_liveMeters[panel][i];
    if(!l.tr||l.tr!=trackAt(g_bank+panel*8+i)||!routeValid(l.tr))continue;
    const int left=l.x+l.scaleW,width=l.right-l.faderW-left;
    dirty|=paintMeterBars(dc,hwnd,l.tr,left,l.top,width,l.bottom-l.top,l.bg,l.pixels,false,false,l.ink,std::max(8,(int)std::lround(10*l.height/768.)),true,l.evoInline);
    if(l.evoInline)continue;
    dirty|=paintChannelGR(dc,hwnd,l.tr,left,l.top,l.bottom-l.top,l.scaleW-3,l.grInk,l.grBg,l.side,false);
  }
  // Volume arrow/labels remain on the slow control cadence. GR and
  // peak samples are independent and both run on the fast path.
  if(controls){
    RenderCacheScope scope;
    if(unitFocused(panel)||PluginEdit::active(panel)){
      auto& m=g_focusMeter[panel];if(m.track&&m.track==evoFocusDisplayTrack(panel)&&routeValid(m.track)&&m.w>0&&m.h>0)dirty|=paintFocusSides(dc,hwnd,m,false);
    }else for(int i=0;i<8;++i){
      auto& l=g_liveMeters[panel][i];
      if(!l.evoInline&&l.tr&&l.tr==trackAt(g_bank+panel*8+i)&&routeValid(l.tr))
        dirty|=paintMeterFader(dc,hwnd,l,panel,i,false);
    }
  }
  for(auto& m:g_liveGR[panel]){
    if(!routeValid(m.tr))continue;
    const int oldPixels=m.lastPixels,oldText=m.lastText;
    if(!paintLiveGR(dc,m))continue;
    if(oldPixels!=m.lastPixels){
      const int lo=std::max(0,std::min(oldPixels,m.lastPixels)),hi=std::max(oldPixels,m.lastPixels);
      auto invalidate=g_gpuPaintPanel>=0?gpuDirty:meterDirty;
      if(oldPixels<0)invalidate(hwnd,m.x,m.y,m.w,m.h);
      else if(m.vertical)invalidate(hwnd,m.x,m.y+lo,m.w,hi-lo);
      else invalidate(hwnd,m.x+m.w-hi,m.y,hi-lo,m.h);
    }
    if(m.vertical&&oldText!=m.lastText){
      auto invalidate=g_gpuPaintPanel>=0?gpuDirty:meterDirty;
      invalidate(hwnd,m.tx,m.ty,m.tw,m.th);
    }
    dirty=true;
  }
  return dirty;
}

// Persistent selected-channel overview, independent of the focused knobset.
static void paintChannelOverview(HDC dc,MediaTrack* tr,int panel,int x,int y,int w,int h,COLORREF base,COLORREF ink){
  const int fx=channelPreFX(tr),hh=std::max(13,h/12),pitch=std::max(8,(h-hh-3)/9),font=std::clamp(pitch-5,8,12);
  const int selected=g_unitFocus[panel].rack;
  const int columns[]={RackRouting,RackPre,RackInserts,RackSends,RackCues,RackVCA};
  const char* names[]={"PATH","FILTERS","INSERTS","AUX 1-8","AUX 9-12","VCA"};
  const COLORREF recess=shade(base,-30),head=nuageHeader(base);
  rect(dc,x,y,w,h,recess);
  consoleBevel(dc,x,y,w,h,base);
  for(int col=0;col<6;++col){
    const int rack=columns[col],left=x+col*w/6,right=x+(col+1)*w/6,cw=right-left;
    if(cw<10)continue;
    consoleRackHeader(dc,left+1,y+1,cw-2,hh,head,rack==selected);
    label(dc,names[col],left+2,y+1,cw-4,hh,font,contrastInk(head),true,true);
    
    for(int row=0;row<9;++row){
      const int sy=y+hh+3+row*pitch,sh=std::max(1,pitch-2);
      if(sy+sh>y+h)break;
      std::string v;COLORREF accent=rgb(133,171,191);bool on=false;
      if(rack==RackRouting){
        if(row==0){const int trim=trimFX(tr);v="TRIM  "+(trim>=0&&apiFXNormalized?trimRead(tr,trim,"TRIM").value:"--");on=trim>=0;}
        else if(row==1){on=pathSwitchState(tr,false);v=on?"PHASE  180":"PHASE  0";}
        else if(row==2){on=pathSwitchState(tr,true);v=on?"MAIN/PARENT  ON":"MAIN/PARENT  OFF";}
      }else if(rack==RackPre&&row<4){
        if(row>=3)continue;
        const int eq=channelEQFX(tr);auto p=inlinePanParam(tr,eq,evoFilterParam(tr,eq,row),evoFilterTitle(row));
        on=surfaceReaEQ(tr,eq)&&(row==2?nuageEQGlobalOn(tr,eq):apiFXNormalized&&apiFXNormalized(tr,eq,reaEnableBase+4+row)>=.5);
        v=p.title+"  "+p.value;accent=rgb(224,205,95);
      }else if(rack==RackInserts&&row<8){
        const int slot=(selected==RackInserts?g_unitFocus[panel].page:0)*8+row;
        const int f=insertFX(tr,slot);v=std::to_string(slot+1)+"  "+insertName(tr,f);on=f>=0&&apiFXGetEnabled&&apiFXGetEnabled(tr,f);accent=rackTint(TintInsert);
      }else if(rack==RackSends&&row<8){
        const int send=nuageRouteSend(tr,row);const bool exists=auxSendValid(tr,send),pre=exists&&auxValue(tr,send,"I_SENDMODE",0)!=0;
        on=exists&&auxValue(tr,send,"B_MUTE",0)<.5;accent=rackSendColor(false,pre);
        paintEQSlider(dc,sendRead(tr,row,false),left+3,sy,cw-6,sh,false,on,font,accent,exists?auxDestinationName(tr,send):"No Bus",true);continue;
      }else if(rack==RackCues&&row<8){
        const int logical=8+row/2,send=nuageRouteSend(tr,logical);const bool exists=auxSendValid(tr,send),pre=exists&&auxValue(tr,send,"I_SENDMODE",0)!=0;
        on=exists&&auxValue(tr,send,"B_MUTE",0)<.5;accent=rackSendColor(true,pre);
        if(row%2==0)v=std::to_string(row/2+9)+"  "+(exists?auxDestinationName(tr,send):"No Bus");
        else if(exists){paintEQSlider(dc,sendRead(tr,logical,false),left+3,sy,cw-6,sh,false,on,font,accent,"",true);continue;}
      }else if(rack==RackVCA&&row<4){
        const int group=vcaGroup(tr);v=row==0?vcaGroupName(group):vcaLabels[row-1];on=row==0?group>0:vcaOn(tr,row-1,group);accent=rackTint(TintVCA);
      }
      const COLORREF bg=on?shade(accent,-66):shade(base,-20);
      rect(dc,left+3,sy,cw-6,sh,bg);
      const char* art=rack==RackInserts?(v.size()>3?(on?"mcp_fxlist_norm.png":"mcp_fxlist_byp.png"):"mcp_fxlist_empty.png"):on?"mcp_fxlist_norm.png":"mcp_fxlist_empty.png";
      themeArt(dc,art,left+3,sy,cw-6,sh,rack==RackInserts?CLR_INVALID:on?bg:CLR_INVALID);
      if(on&&rack!=RackInserts)rect(dc,left+3,sy,2,sh,accent);
      label(dc,v,left+7,sy,cw-12,sh,font,rack==RackInserts?themeColor(on?"mcp_fx_normal":"mcp_fx_bypassed",contrastInk(bg)):contrastInk(bg));
    }
    if(rack==selected)nuageFrame(dc,left+1,y+1,cw-2,h-2,shade(head,38));
  }
}
static void paintNativePanDots(HDC dc,MediaTrack* tr,int x,int y,int side,COLORREF ink){
  const auto state=nativePanState(tr);
  if(state.mode==6){
    nuagePanDot(dc,x,y,side,(state.first+1.)*.5,.5,nuageInputColor(1,2));
    nuagePanDot(dc,x,y,side,(state.second+1.)*.5,.5,nuageInputColor(2,2));
  }else nuagePanDot(dc,x,y,side,(state.first+1.)*.5,.5,ink);
}
static void paintChannelPanView(HDC dc,MediaTrack* tr,int panel,int x,int y,int w,int h,bool elevation,COLORREF ink){
  if(w<12||h<12)return;
  const COLORREF bg=rgb(17,21,24),grid=rgb(43,51,56),cross=rgb(75,88,96);
  const int side=std::max(8,std::min(w-8,h-8)),gx=x+(w-side)/2,gy=y+(h-side)/2;
  rect(dc,gx,gy,side,side,bg);
  for(int j=0;j<=4;++j){
    const int d=j*(side-1)/4;const COLORREF c=j==2?cross:grid;
    if(g_gpuPaintPanel>=0){auto& out=g_gpu[g_gpuPaintPanel];out.addLine(gx+d+.5f,gy+.5f,gx+d+.5f,gy+side-.5f,c);out.addLine(gx+.5f,gy+d+.5f,gx+side-.5f,gy+d+.5f,c);}
    else{line(dc,gx+d,gy,gx+d,gy+side-1,c);line(dc,gx,gy+d,gx+side-1,gy+d,c);}
  }
  const int fx=surroundPanFX(tr);
  if(tr&&fx>=0&&apiFXNormalized){
    const auto& map=nuagePanMap(panel*8,tr,fx);
    int count=map.inputs;if(count<1)for(const auto& e:map.axes)count=std::max(count,e.first);
    for(const auto& e:map.axes){
      const auto& a=e.second;const int vertical=elevation?a.z:a.y;
      if(a.x<0||vertical<0)continue;
      const double nx=apiFXNormalized(tr,fx,a.x),ny=apiFXNormalized(tr,fx,vertical);
      if(!std::isfinite(nx)||!std::isfinite(ny))continue;
      const int radius=std::clamp(side/44,2,7),inset=radius+1,range=std::max(0,side-2*inset);
      if(g_gpuPaintPanel>=0){
        g_gpu[g_gpuPaintPanel].addEllipse(float(gx+inset+clamp01(1.-nx)*range)+.5f,float(gy+inset+clamp01(1.-ny)*range)+.5f,float(radius)+.5f,nuageInputColor(e.first,count));continue;
      }
      const int px=gx+inset+(int)std::lround(clamp01(1.-nx)*range),py=gy+inset+(int)std::lround(clamp01(1.-ny)*range);
      const auto ob=SelectObject(dc,cachedBrush(nuageInputColor(e.first,count))),op=SelectObject(dc,GetStockObject(NULL_PEN));
      Ellipse(dc,px-radius,py-radius,px+radius+1,py+radius+1);SelectObject(dc,op);SelectObject(dc,ob);
    }
  }else if(tr&&!elevation)paintNativePanDots(dc,tr,gx,gy,side,ink);
}
static void paintChannelMiniGraphs(HDC dc,MediaTrack* tr,int panel,int x,int y,int w,int h,COLORREF base,COLORREF ink){
  const int fx=channelStripFX(tr),eq=channelEQFX(tr),hh=std::max(12,h/5),font=std::clamp(hh-3,8,12);
  const COLORREF bg=rgb(17,21,24),head=shade(base,8);
  for(int k=0;k<3;++k){
    const int left=x+k*w/3,right=x+(k+1)*w/3,cw=right-left;
    rect(dc,left+2,y,cw-4,h,shade(base,-12));
    rect(dc,left+3,y+1,cw-6,hh,head);
    label(dc,k==2?"PAN":k==1?"EQ":"CHANNEL STRIP",left+5,y+1,cw-10,hh,font,ink,true,true);
    const int gy=y+hh+4,gh=h-hh-8;
    if(k==2)paintChannelPanView(dc,tr,panel,left+5,gy,cw-10,gh,false,ink);
    else if(k==1)paintNuageEQGraph(dc,tr,eq,left+6,gy,cw-12,gh);
    else{
      const int cellW=(cw-12)/6;const auto order=stripOrder(tr);
      for(int j=0;j<6;++j){
        const int m=order[j],bx=left+6+j*cellW;
        if(m==5){rect(dc,bx+1,gy,cellW-2,gh,bg);label(dc,"EQ",bx+1,gy,cellW-2,std::max(10,gh/3),font,nuageEQGlobalOn(tr,eq)?rackTint(TintEQ):ink,true,true);continue;}
        const bool on=stripOn(tr,stripModuleFX(tr,m),m);
        rect(dc,bx+1,gy,cellW-2,gh,bg);
        label(dc,stripSpecs[m].title,bx+1,gy,cellW-2,std::max(10,gh/3),font,on?rackStripColor(m):ink,true,true);
        if(meterGR(tr,m)>=0&&gh>16){
          LiveGR meter{tr,m,bx+3,gy+gh/2,std::max(1,cellW-6),std::max(2,gh/3),false,0,0,0,0,font,bg,themeColor("vu_gr_fgcol",rgb(208,45,49)),0,0};
          paintLiveGR(dc,meter);g_liveGR[panel].push_back(meter);
        }else label(dc,on?"ON":"OFF",bx+1,gy+gh/2,cellW-2,gh/2,font,ink,true);
      }
    }
  }
}
// One instrument height across both banks keeps the QCon meter rows aligned.
static bool compactStereoBank(){
  for(int i=0;i<16;++i){
    auto* tr=trackAt(g_bank+i);
    if(routeValid(tr)&&surroundPanFX(tr)>=0)return false;
  }
  return true;
}
static void paintNativePanInstrument(HDC dc,MediaTrack* tr,int x,int y,int w,int h,bool compact,COLORREF ink){
  if(w<12||h<12)return;
  const auto p=nativePanState(tr);
  const bool two=p.mode==6||p.mode==5||p.mode==0;
  double a=p.first,b=p.second;
  if(two&&p.mode!=6){
    a=std::clamp(p.first-p.second,-1.,1.);b=std::clamp(p.first+p.second,-1.,1.);
  }
  const int inset=std::min(7,std::max(3,w/12)),left=x+inset,right=x+w-inset-1;
  auto pos=[&](double v){return left+(int)std::lround(clamp01((v+1.)*.5)*(right-left));};
  const int mid=pos(0.),py=y+std::max(4,h/7),bottom=y+h-3;
  const COLORREF guide=mixColor(rgb(18,21,24),ink,.35),blue=rgb(135,184,206);
  if(compact){
    line(dc,left,py,right,py,guide);
    if(two)rect(dc,std::min(pos(a),pos(b)),py-2,std::max(1,std::abs(pos(a)-pos(b))+1),4,blue);
    else rect(dc,pos(a)-1,py-2,3,4,blue);
  }else{
    line(dc,mid,py,mid,bottom-3,guide);
    if(two){line(dc,pos(a),py,mid,bottom-4,guide);line(dc,pos(b),py,mid,bottom-4,guide);}
    else line(dc,pos(a),py,mid,bottom-4,guide);
    rect(dc,pos(a)-2,py-2,4,4,two?nuageInputColor(1,2):blue);
    if(two)rect(dc,pos(b)-2,py-2,4,4,nuageInputColor(2,2));
  }
  const int fh=std::min(12,std::max(8,h/2));
  if(two){
    label(dc,"L",x+2,y+h-fh,w/2-2,fh,9,ink,true);
    label(dc,"R",x+w/2,y+h-fh,w-w/2-2,fh,9,ink,true);
  }else{
    char v[20]{};
    if(std::abs(a)<.005)std::snprintf(v,sizeof(v),"C");
    else std::snprintf(v,sizeof(v),"%s%.0f",a<0?"L":"R",std::abs(a)*100);
    label(dc,v,x+2,y+h-fh,w-4,fh,9,ink,true);
  }
}
// Read native mixer groups without mutating membership. VCA-only groups
// remain in the VCA rack; ignore their companion mute/solo follow flags.
struct MixerLinkInfo {int first=0,count=0;std::string name;};
static MixerLinkInfo mixerLinkInfo(MediaTrack* tr){
  MixerLinkInfo info;
  if(!routeValid(tr)||isSurfaceMaster(tr))return info;
  for(int half=0;half<2;++half){
    auto fn=half?apiGroupHigh:apiGroupLow;if(!fn)continue;
    const unsigned vca=fn(tr,"VOLUME_VCA_LEAD",0,0)|fn(tr,"VOLUME_VCA_FOLLOW",0,0);
    unsigned mask=0;
    for(const char* flag:{"VOLUME_LEAD","VOLUME_FOLLOW","PAN_LEAD","PAN_FOLLOW",
                         "WIDTH_LEAD","WIDTH_FOLLOW","POLARITY_LEAD","POLARITY_FOLLOW",
                         "RECARM_LEAD","RECARM_FOLLOW","AUTOMODE_LEAD","AUTOMODE_FOLLOW"})
      mask|=fn(tr,flag,0,0);
    mask|=(fn(tr,"MUTE_LEAD",0,0)|fn(tr,"MUTE_FOLLOW",0,0)|
           fn(tr,"SOLO_LEAD",0,0)|fn(tr,"SOLO_FOLLOW",0,0))&~vca;
    for(int bit=0;bit<32;++bit)if(mask&(1u<<bit)){
      if(!info.first)info.first=half*32+bit+1;
      ++info.count;
    }
  }
  if(info.first){
    char name[4096]{};
    const auto key="TRACK_GROUP_NAME:"+std::to_string(info.first);
    if(apiProjectString&&apiProjectString(nullptr,key.c_str(),name,false)&&name[0]&&
       std::string(name)!="Group "+std::to_string(info.first))info.name=name;
    else info.name="Link "+std::to_string(info.first);
  }
  return info;
}
static void paintMixerLink(HDC dc,MediaTrack* tr,int x,int y,int w,int h,COLORREF base,COLORREF ink,int fs){
  if(w<12||h<8)return;
  const auto info=mixerLinkInfo(tr);
  const COLORREF bg=shade(base,-30);
  consoleSlot(dc,x,y,w,h,bg,shade(base,-37),4);
  if(!info.first)return;
  const int badgeW=std::min(w/3,std::max(h,fs*(info.first>=10?2:1)+6));
  const COLORREF badge=mixColor(base,contrastInk(base),.75);
  consoleSlot(dc,x+3,y+2,badgeW,std::max(3,h-4),badge,shade(badge,-20),3);
  label(dc,std::to_string(info.first),x+3,y,badgeW,h,fs,contrastInk(badge),true,true);
  const std::string suffix=info.count>1?" +"+std::to_string(info.count-1):"";
  const int sx=info.count>1?std::min(w/3,fs*(int)suffix.size()+2):0;
  label(dc,info.name,x+badgeW+7,y,std::max(1,w-badgeW-10-sx),h,fs,ink,false,true);
  if(sx)label(dc,suffix,x+w-sx-2,y,sx,h,fs,ink,true);
}
// ReaEVO inline view: shared live meter engine, original functional UI.
// Keep focused editing, plugin editing, desktop mixer and MIDI untouched.
static void paintEvoInline(HDC dc,int panel,int width,int height,const std::array<MediaTrack*,8>& previousTracks,const std::array<MeterPixels,8>& previousPixels){
  if(height<160){rect(dc,0,0,width,height,rgb(9,14,17));return;}
  const auto l=EvoInline::layout(height,g_mixerSplitOffset);
  auto Y=[height](int y){return std::max(1,int(std::lround(y*height/768.)));};
  const COLORREF base=rgb(29,37,43),ink=rgb(210,222,225),muted=rgb(125,149,155),edge=rgb(54,72,77);
  rect(dc,0,0,width,height,rgb(9,14,17));
  g_mixSplitY[panel]=l.graphTop;g_mixMeterY[panel]=0;g_rackUnfoldFinished[panel]=true;
  for(int i=0;i<8;++i){
    const int x=i*width/8,right=(i+1)*width/8,w=right-x,index=g_bank+panel*8+i;
    const int inset=std::max(3,std::min(Y(8),w/12)),inner=w-2*inset;
    if(inner<12)continue;
    auto* tr=trackAt(index);
    rect(dc,x+1,1,w-2,height-2,shade(base,i%2?-3:0));
    if(!routeValid(tr))continue;
    const COLORREF trackCol=apiGetTrackColor&&apiGetTrackColor(tr)?COLORREF(apiGetTrackColor(tr)&0xffffff):ink;
    const int ch=channelCount(tr);
    const auto b=EvoInline::bars(x,w,ch);
    const int mt=l.meterTop,mb=l.meterBottom,mh=mb-mt;
    const COLORREF meterWell=shade(base,i%2?-3:0),scaleInk=rgb(160,174,181);
    const int scaleW=std::max(0,std::min(24,b.x-x-5)),scaleX=b.x-scaleW-4;
    const int fs=std::max(6,std::min(Y(11),mh/18));
    const bool dense=mh*6./63.>=fs+2;
    if(scaleW>=6)for(int db:EvoInline::meterTicks){
      if(!dense&&db%12!=0)continue;
      const int yy=std::clamp(mt+int(std::lround(mh*EvoInline::meterDepth(db))),mt,mb-1);
      label(dc,std::to_string(db),scaleX,yy-fs/2,scaleW,fs+1,fs,scaleInk,true);
      line(dc,b.x-3,yy,b.x-1,yy,muted);
    }
    auto& m=g_liveMeters[panel][i];
    m.tr=tr;m.x=b.x;m.right=b.x+b.width;m.top=mt;m.bottom=mb;m.height=height;m.bg=meterWell;m.ink=muted;m.base=base;m.evoInline=true;
    if(previousTracks[i]==tr)m.pixels=previousPixels[i];
    paintMeterBars(dc,nullptr,tr,b.x,mt,b.width,mh,meterWell,m.pixels,true,false,muted,Y(10),true,true);
    if(ch>1&&b.width/ch>=Y(8)){
      const int gap=EvoInline::meterGap(b.width,ch),usable=b.width-gap*(ch-1);
      for(int c=0;c<ch;++c){const int left=b.x+c*usable/ch+c*gap,cw=(c+1)*usable/ch-c*usable/ch;
        const std::string name=ch==2?(c==0?"L":"R"):std::to_string(c+1);
        label(dc,name,left-gap/2,mb+Y(3),cw+gap,Y(15),std::clamp(cw-1,6,std::max(6,Y(10))),scaleInk,true);}
    }else if(ch>1)label(dc,std::to_string(ch)+" ch",x+inset,mb+Y(3),inner,Y(15),Y(10),muted,true);
    // Each graph draws its own instrument background directly on the strip.
    // Inline rack focus continues to use the existing hardware assignment.
    const int gt=l.graphTop+Y(4),nh=l.nameTop,gh=nh-gt-Y(5);
    const bool eq=g_eqMode||g_filterMode,dyn=g_stripMode;
    if(eq)paintNuageEQGraph(dc,tr,channelEQFX(tr),x+inset+3,gt,inner-6,gh-3,g_filterMode,true);
    else if(dyn)paintStripResponse(dc,tr,evoDynRole(g_evoDynFamily),x+inset+3,gt,inner-6,gh-3,base,ink,true);
    else {
      // One graph face, coordinate inset and dot renderer for both kinds
      // of panner. Native stereo controls have only a horizontal axis.
      const int fx=surroundPanFX(tr);
      const int side=std::min(inner-8,gh-5),gx=x+(w-side)/2,gy=gt;
      const COLORREF dotInk=rgb(227,46,46);
      if(side>=10){
        if(!evoArt(dc,"ILP2 Pan background small.bmp",gx,gy,side,side))for(int j=0;j<=4;++j){const int d=j*(side-1)/4;line(dc,gx+d,gy,gx+d,gy+side-1,edge);line(dc,gx,gy+d,gx+side-1,gy+d,edge);}
        if(fx<0){
          const auto state=nativePanState(tr);
          const auto points=EvoInline::nativePanPoints(state.mode,state.first,state.second);
          nuagePanDot(dc,gx,gy,side,points.x1,0.,dotInk);
          if(points.count==2)nuagePanDot(dc,gx,gy,side,points.x2,0.,dotInk);
        }else{
          const auto& map=nuagePanMap(panel*8+i,tr,fx);
          if(apiFXNormalized)for(const auto& e:map.axes){const auto& a=e.second;if(a.x<0||a.y<0)continue;const double nx=apiFXNormalized(tr,fx,a.x),ny=apiFXNormalized(tr,fx,a.y);if(std::isfinite(nx)&&std::isfinite(ny))nuagePanDot(dc,gx,gy,side,1.-nx,1.-ny,dotInk);}
        }
      }
    }
    const auto panelBounds=EvoInline::panelBounds(x,w);
    const int nameH=l.controlsTop-nh;
    rect(dc,panelBounds.x,nh,panelBounds.width,nameH,rgb(8,35,55));
    label(dc,trackName(tr,index),x+inset+Y(7),nh+Y(3),inner-Y(10),Y(27),Y(17),trackCol,false,true);
    const int trackNumber=apiGetVal?int(apiGetVal(tr,"IP_TRACKNUMBER")):0;
    const std::string trackID=isSurfaceMaster(tr)?"MASTER":trackNumber>0?std::to_string(trackNumber):"";
    label(dc,trackID,x+inset+Y(7),nh+Y(30),inner-Y(10),Y(20),Y(11),muted);
    Param p{"","--",0.};
    if(g_routingMode)p=getInlineRouting(tr);else if(g_vcaMode)p=getInlineVCA(tr);else if(g_insertMode)p=getInlineInsert(tr);else if(g_rackPreviewMode)p={g_rackNames[g_previewRack],"--",0.};else if(g_stripMode)p=getInlineStrip(tr);else if(g_auxMode)p=getInlineAux(tr);else if(g_filterMode)p=getInlineFilter(tr);else if(g_eqMode)p=getInlineEQ(tr,panel,i);else p=getInlinePan(tr);
    if(g_flip){const auto b=flipBinding(panel,i);p=b.valid()?Param{"F: "+b.title,flipValue(b),flipNorm(b)}:Param{"F: --","--",0.};}
    const auto sw=encoderSwitch(tr,panel,i);
    using Family=EvoInline::EncoderFamily;
    const auto family=g_stripMode?Family::Dynamics:g_auxMode?Family::Aux:g_routingMode||g_vcaMode?Family::Path:g_insertMode?Family::Other:g_filterMode?(preIndex()>=4?Family::Path:Family::Filter):g_eqMode?Family::EQ:Family::Pan;
    const auto style=EvoInline::encoderStyle(family);
    const COLORREF accent=rgb(style.r,style.g,style.b),titleInk=rgb(0,255,255),rotaryInk=rgb(200,215,230),switchInk=rgb(251,251,150);
    const int top=l.controlsTop,cx=x+w/2,cy=top+48,ks=EvoInline::knobSize,r=ks/2;
    const int cellW=std::min(EvoInline::encoderW,inner),cellX=x+(w-cellW)/2;
    const bool valid=p.value!="--";
    // Flat strip surface; native encoder height and control geometry stay fixed.
    rect(dc,panelBounds.x,top,panelBounds.width,EvoInline::encoderH,shade(base,i%2?-3:0));
    label(dc,p.title,cellX+2,top+4,cellW-4,17,11,valid?titleInk:muted,true,true);
    const std::string normal=std::string("Knob")+style.family+".bmp";
    const int step=36+(int)std::lround((clamp01(p.norm)-.5)*54.);
    if(cellW>=ks){
      bool drawn=false;
      if(!valid)drawn=evoArt(dc,"Knob Disabled.bmp",cx-r,cy-r,ks,ks,36);
      else drawn=evoArt(dc,normal.c_str(),cx-r,cy-r,ks,ks,step);
      if(!drawn)paintStripKnob(dc,cx,cy,r,p.norm,base,valid?shade(accent,-25):edge);
    }
    label(dc,p.value,cellX+2,top+72,cellW-4,19,12,valid?rotaryInk:muted,true,true);
    // Encoder push is an independent switch: never infer it from the rotary
    // value. Show the live state supplied by the existing MCU assignment.
    if(sw.available){
      const int swW=std::min(38,std::max(0,cx-r-cellX-8)),swH=22,sx=cellX+4,sy=cy-swH/2;
      if(swW>=16){
        rect(dc,sx,sy,swW,swH,RGB(10,15,20));
        rect(dc,sx+1,sy+1,swW-2,swH-2,sw.on?switchInk:RGB(39,45,52));
        label(dc,sw.label,sx+2,sy+1,swW-4,swH-2,10,sw.on?RGB(27,27,22):RGB(80,82,87),true,true);
      }else label(dc,sw.label+(sw.on?" ON":" OFF"),cellX+2,top+21,cellW-4,10,8,sw.on?switchInk:muted,true,true);
    }
  }
}
// The focused view is a single signal-path row. Draw function-specific
// instruments at their native aspect ratios and retain ReaVo's own flat cells.
static void paintEvoFocusPan(HDC dc,MediaTrack* tr,int panel,EvoChannel::Rect r){
  const auto frame=EvoChannel::fit(r,161,161);
  if(frame.w<8||frame.h<8)return;
  if(!evoArt(dc,"ILP2 Pan background.png",frame.x,frame.y,frame.w,frame.h)){
    rect(dc,frame.x,frame.y,frame.w,frame.h,rgb(21,29,35));
    for(int i=0;i<=4;++i){int v=i*(frame.w-1)/4;line(dc,frame.x+v,frame.y,frame.x+v,frame.y+frame.h-1,rgb(51,65,71));line(dc,frame.x,frame.y+v,frame.x+frame.w-1,frame.y+v,rgb(51,65,71));}
  }
  auto plot=EvoChannel::sub(frame,161,161,20,20,121,121);
  const int fx=surroundPanFX(tr);const COLORREF red=rgb(227,46,46);
  if(fx<0){auto a=nativePanState(tr);auto points=EvoInline::nativePanPoints(a.mode,a.first,a.second);nuagePanDot(dc,plot.x,plot.y,plot.w,points.x1,0.,red);if(points.count==2)nuagePanDot(dc,plot.x,plot.y,plot.w,points.x2,0.,red);}
  else if(apiFXNormalized){for(const auto& e:nuagePanMap(panel*8,tr,fx).axes){const auto& a=e.second;if(a.x<0||a.y<0)continue;double nx=apiFXNormalized(tr,fx,a.x),ny=apiFXNormalized(tr,fx,a.y);if(std::isfinite(nx)&&std::isfinite(ny))nuagePanDot(dc,plot.x,plot.y,plot.w,1.-nx,1.-ny,red);}}
}
static void paintEvoFocus(HDC dc,int panel,int width,int height){
  const bool edit=PluginEdit::active(panel);
  MediaTrack* tr=evoFocusDisplayTrack(panel);
  const auto l=EvoInline::layout(height,0);
  const int top=l.controlsTop;
  const auto overview=EvoChannel::layout(width,height,top);
  using namespace EvoChannel;
  const COLORREF base=rgb(29,38,44),ink=rgb(208,222,228),muted=rgb(134,151,160),well=rgb(17,24,28);
  rect(dc,0,0,width,height,base);
  if(!routeValid(tr))return;
  const COLORREF nameInk=apiGetTrackColor&&apiGetTrackColor(tr)?COLORREF(apiGetTrackColor(tr)&0xffffff):ink;
  label(dc,trackName(tr,0),12,3,width-24,overview.titleH-5,22,nameInk,true,true);
  line(dc,8,overview.titleH,width-8,overview.titleH,rgb(60,77,84));
  const char* names[]={"LEVEL","DYNAMICS","PATH","EQ","PLUGINS","AUX","PAN"};
  const int rack=unitFocused(panel)?g_unitFocus[panel].rack:RackInserts;
  for(int i=0;i<Count;++i){
    const auto c=overview.sections[i];
    if(c.w<12||c.h<24)continue;
    rect(dc,c.x,c.y,c.w,c.h,rgb(24,33,39));
    label(dc,names[i],c.x+2,c.y+2,c.w-4,23,12,muted,true,true);
    line(dc,c.x+4,c.y+25,c.x+c.w-4,c.y+25,rgb(52,66,73));
  }
  auto body=[&](Section i){auto c=overview.sections[i];return Rect{c.x+4,c.y+30,std::max(0,c.w-8),std::max(0,c.h-35)};};
  // Meter retains separate REAPER scale, with bars centred independently.
  {
    auto c=body(Meter);const int mh=std::max(1,c.h-32),ch=channelCount(tr);
    const auto bars=EvoInline::bars(c.x,c.w,ch);
    const int mt=c.y+5;
    for(int db:EvoInline::meterTicks){int y=std::clamp(mt+int(std::lround(mh*EvoInline::meterDepth(db))),mt,mt+mh-1);if(mh<150&&db%12)continue;label(dc,std::to_string(db),c.x,y-6,std::max(1,bars.x-c.x-4),12,9,muted,true);line(dc,bars.x-3,y,bars.x-1,y,muted);}
    auto& m=g_focusMeter[panel];m.track=tr;m.x=bars.x;m.y=mt;m.w=bars.width;m.h=mh;m.bg=well;m.ink=muted;m.font=9;m.evo=true;
    paintMeterBars(dc,nullptr,tr,m.x,m.y,m.w,m.h,m.bg,m.pixels,true,true,m.ink,m.font,true,true);
    const double vol=surfaceVolume(tr);char value[40]{};if(vol>0)std::snprintf(value,sizeof(value),"%+.1f dB",ampDB(vol));else std::snprintf(value,sizeof(value),"-inf dB");
    label(dc,value,c.x,mt+mh+7,c.w,18,11,ink,true,true);
  }
  // Dynamics: native full-size frame with a single shared transfer grid and
  // independent gain-reduction readouts for the actual host processors.
  {
    auto c=body(Dynamics);const int graphH=std::min(c.h, std::max(1,c.w*203/292));
    auto frame=fit({c.x,c.y,c.w,graphH},292,203);
    const bool art=evoArt(dc,"ILP2 ChannelMode Dynamics Background.png",frame.x,frame.y,frame.w,frame.h);
    auto plot=sub(frame,292,203,27,19,161,161);
    if(!evoArt(dc,"ILP2 Dynamics background.png",plot.x,plot.y,plot.w,plot.h)){
      rect(dc,plot.x,plot.y,plot.w,plot.h,well);
      for(int j=0;j<6;++j){int a=j*(plot.w-1)/5,b=j*(plot.h-1)/5;line(dc,plot.x+a,plot.y,plot.x+a,plot.y+plot.h-1,rgb(47,61,68));line(dc,plot.x,plot.y+b,plot.x+plot.w-1,plot.y+b,rgb(47,61,68));}
    }
    // The old renderer cannot infer arbitrary ReaFX transfer curves.
    // Do not draw fictitious measured curves for missing or unmapped FX.
    const int active=evoDynRole(g_evoDynFamily);
    const int fx=stripModuleFX(tr,active);
    label(dc,fx>=0?"CURVE UNAVAILABLE":"NO MODULE",plot.x+2,plot.y,plot.w-4,plot.h,10,muted,true);
    const int roles[]={1,0,4};
    for(int j=0;j<3;++j){
      auto bar=sub(frame,292,203,202+j*28,27,13,132);
      if(bar.w<2||bar.h<3)continue;
      evoArt(dc,"ILP2 ChannelMode GR Meter Background.png",bar.x,bar.y,bar.w,bar.h);
      auto tx=sub(frame,292,203,192+j*28,159,32,18);
      if(!art)label(dc,j==0?"CMP":j==1?"GATE":"LIM",tx.x,tx.y,tx.w,tx.h,9,muted,true);
      auto v=sub(frame,292,203,190+j*28,181,34,17);
      LiveGR m{tr,roles[j],bar.x,bar.y,bar.w,bar.h,true,v.x,v.y,v.w,v.h,8,well,rgb(220,178,68),base,muted};
      // The compact frame has no room for GR text; draw only the bars
      // here; live status is also shown in the processor list below.
      m.tw=0;m.th=0;paintLiveGR(dc,m);g_liveGR[panel].push_back(m);
    }
    int y=frame.y+frame.h+10;
    for(int j=0;j<3&&y+24<c.y+c.h;++j,y+=25){
      int role=roles[j],f=stripModuleFX(tr,role);bool on=stripOn(tr,f,role);
      label(dc,j==0?"COMP":j==1?"GATE":"LIMIT",c.x+2,y,c.w/2,22,11,ink);
      label(dc,f<0?"--":on?"IN":"OUT",c.x+c.w/2,y,c.w/2-2,22,11,on?rgb(126,207,150):muted,true);
    }
  }
  {
    auto c=body(Path);const int trim=trimFX(tr);
    const std::string values[]={trim>=0?trimRead(tr,trim,"TRIM").value:"--",pathSwitchState(tr,false)?"180 deg":"0 deg",pathSwitchState(tr,true)?"ON":"OFF",vcaGroupName(vcaGroup(tr))};
    const char* keys[]={"TRIM","PHASE","MAIN","VCA"};
    int y=c.y+4;
    for(int j=0;j<4&&y+48<=c.y+c.h;++j,y+=52){
      label(dc,keys[j],c.x,y,c.w,17,10,muted,true);
      rect(dc,c.x+2,y+18,c.w-4,25,well);label(dc,values[j],c.x+4,y+18,c.w-8,25,11,ink,true,true);
    }
  }
  {
    auto c=body(EQ);const int h=std::min(c.h,std::max(1,c.w*203/251));paintNuageEQGraph(dc,tr,channelEQFX(tr),c.x,c.y,c.w,h,false,true,true);
    label(dc,nuageEQGlobalOn(tr,channelEQFX(tr))?"EQ IN":"EQ OUT",c.x,c.y+h+6,c.w,22,11,nuageEQGlobalOn(tr,channelEQFX(tr))?rgb(240,217,78):muted,true);
  }
  // Show all 16 addressable insert slots in one list, current FX or page
  // highlighted. Reuse a single native slot texture rather than stretching the six-row plate.
  {
    auto c=body(Inserts);const int rows=16,rh=std::min(30,std::max(9,(c.h-2)/rows));
    const int current=edit?PluginEdit::resolve(panel):-1;
    const int page=unitFocused(panel)&&rack==RackInserts?g_unitFocus[panel].page:0;
    for(int i=0;i<rows;++i){int y=c.y+i*rh;if(y+rh>c.y+c.h)break;int fx=insertFX(tr,i);bool on=fx>=0&&apiFXGetEnabled&&apiFXGetEnabled(tr,fx);bool active=fx>=0&&fx==current;
      const COLORREF bg=active?rgb(38,78,89):i%2?rgb(23,31,36):well;
      rect(dc,c.x,y,c.w,rh-1,bg);
      if(!active)evoArtRegion(dc,"ILP2 ChannelMode INS Background.png",16,46,77,22,c.x,y,c.w,rh-1);
      if(fx>=0)rect(dc,c.x+1,y+2,3,std::max(1,rh-5),on?rgb(100,205,165):rgb(120,128,131));
      if(rack==RackInserts&&!edit&&i/8==page)rect(dc,c.x+c.w-2,y,2,rh-1,rgb(60,163,175));
      label(dc,std::to_string(i+1),c.x+6,y,17,rh,10,muted);
      label(dc,fx>=0?insertName(tr,fx):"--",c.x+26,y,c.w-29,rh,11,on?ink:muted);
    }
  }
  {
    auto c=body(Aux);const int rh=std::min(36,std::max(9,(c.h-2)/12));
    for(int i=0;i<12;++i){int y=c.y+i*rh;if(y+rh>c.y+c.h)break;const int send=nuageRouteSend(tr,i);const bool valid=auxSendValid(tr,send),on=valid&&auxValue(tr,send,"B_MUTE",0)<.5;
      const auto p=sendRead(tr,i,false);rect(dc,c.x,y,c.w,rh-1,i%2?rgb(23,31,36):well);
      evoArtRegion(dc,"ILP2 Aux Background.png",14,13,223,13,c.x+20,y,c.w-20,rh-1);
      if(on){const int bw=int(clamp01(p.norm)*(c.w-2));if(bw>0)rect(dc,c.x+1,y+rh-4,bw,3,rgb(95,176,120));}
      label(dc,std::to_string(i+1),c.x+3,y,20,rh,10,muted);
      label(dc,valid?auxDestinationName(tr,send):"--",c.x+25,y,std::max(1,c.w-93),rh,11,on?ink:muted);
      if(valid){label(dc,auxValue(tr,send,"I_SENDMODE",0)!=0?"PRE":"POST",c.x+c.w-66,y,27,rh,9,muted,true);label(dc,p.value.substr(0,p.value.find(" dB")),c.x+c.w-39,y,38,rh,10,on?ink:muted,true);}
    }
  }
  {
    auto c=body(Pan);const int h=std::min(c.w,c.h);paintEvoFocusPan(dc,tr,panel,{c.x,c.y,c.w,h});
  }
  auto pages=activeKnobset(panel);
  std::string title=edit?"PLUGIN":focusModeName(panel);
  if(edit)title+="  "+std::to_string(PluginEdit::current(panel)+1)+"/"+std::to_string(PluginEdit::count(panel));
  else if(pages.page)title+="  "+std::to_string(*pages.page+1)+"/"+std::to_string(pages.count);
  label(dc,title,8,overview.modeTop,width-16,24,12,ink,true,true);
  using F=EvoInline::EncoderFamily;
  const auto family=edit||rack==RackInserts?F::Other:rack==RackEQ?F::EQ:rack==RackPre?F::Filter:rack==RackStrip?F::Dynamics:rack==RackSends||rack==RackCues?F::Aux:rack==RackRouting?F::Path:F::Pan;
  const auto style=EvoInline::encoderStyle(family);
  for(int i=0;i<8;++i){
    int x=i*width/8,w=(i+1)*width/8-x,cx=x+w/2,cy=top+48;
    rect(dc,x+1,top,w-2,height-top,shade(base,i%2?-3:0));
    auto c=focusCell(tr,panel,i);
    auto p=edit?PluginEdit::read(panel,i):focusRead(tr,c);
    auto sw=edit?EncoderSwitch{"ON",PluginEdit::isToggle(panel,i),p.norm>=.5}:focusSwitch(tr,c,panel,i);
    if(g_flip&&!edit){auto b=flipBinding(panel,i);p=b.valid()?Param{"F: "+b.title,flipValue(b),flipNorm(b)}:Param{"","--",0.};}
    if(p.title.empty())continue;
    label(dc,p.title,x+4,top+3,w-8,19,11,ink,true,true);
    const std::string sprite=std::string("Knob")+style.family+".bmp";
    const int step=36+(int)std::lround((clamp01(p.norm)-.5)*54.);
    const bool drawn=p.value=="--"?evoArt(dc,"Knob Disabled.bmp",cx-18,cy-18,37,37,36):evoArt(dc,sprite.c_str(),cx-18,cy-18,37,37,step);
    if(!drawn)paintStripKnob(dc,cx,cy,18,p.norm,base,p.value=="--"?muted:rgb(style.r,style.g,style.b));
    label(dc,p.value,x+4,top+72,w-8,19,12,ink,true,true);
    if(sw.available&&w>=100){rect(dc,x+5,cy-10,38,20,sw.on?rgb(225,225,140):rgb(45,54,60));label(dc,sw.label,x+6,cy-10,36,20,9,sw.on?rgb(22,28,30):muted,true,true);}
  }
}
static void paintPanel(HDC dc,HWND hwnd,int panel){
  refreshRackPalette();
  PerfScope perf(PerfFull);RenderCacheScope cacheScope;
  // Retain silence history across full paints, but never across banked tracks.
  const auto previousFocus=g_focusMeter[panel];
  std::array<MediaTrack*,8> previousTracks{};
  std::array<MeterPixels,8> previousPixels{};
  for(int i=0;i<8;++i){previousTracks[i]=g_liveMeters[panel][i].tr;previousPixels[i]=g_liveMeters[panel][i].pixels;}
  g_gpu[panel].clearCurves();g_gpu[panel].setSceneScale(1.f,1.f);
  g_liveGR[panel].clear();g_stripHits[panel].clear();g_stripOrderHits[panel].clear();g_focusMeter[panel]=FocusMeter{};for(auto& m:g_liveMeters[panel])m=LiveMeterLayout{};
  RECT bounds{};GetClientRect(hwnd,&bounds);
  const int width=std::max(1,(int)bounds.right),height=std::max(1,(int)bounds.bottom);
  {
    if(unitFocused(panel)||PluginEdit::active(panel))paintEvoFocus(dc,panel,width,height);
    else paintEvoInline(dc,panel,width,height,previousTracks,previousPixels);
    if(g_routeMenu.open&&g_routeMenu.panel==panel&&routeMenuValid()){
      const auto menu=routeMenuLayout(width,height);
      rect(dc,menu.x-1,menu.y-1,menu.w+2,menu.count*menu.row+2,rgb(92,117,123));
      for(int row=0;row<menu.count;++row){const int index=g_routeMenu.first+row,yy=menu.y+row*menu.row;const bool sel=index==g_routeMenu.selected;
        const COLORREF bg=sel?rgb(54,106,111):rgb(23,34,39);rect(dc,menu.x,yy,menu.w,menu.row,bg);
        label(dc,g_routeMenu.options[index].name,menu.x+8,yy,menu.w-16,menu.row,12,contrastInk(bg),false,sel);}
    }
    if(!g_routeNotice.empty()&&(int)(g_routeNoticeUntil-GetTickCount())>0){
      const int h=std::max(16,height/32);rect(dc,4,height-h-2,width-8,h,rgb(21,33,39));
      label(dc,g_routeNotice,8,height-h-2,width-16,h,12,rgb(210,222,225),true,true);
    }
    return;
  }
  auto Y=[height](int y){return (int)std::lround(y*height/768.0);};
  auto font=[&](int px){return std::max(8,Y(px));};
  const COLORREF base=themeColor("col_main_bg2",rgb(52,57,63));
  const COLORREF ink=mixColor(themeColor("col_main_text2",contrastInk(base)),contrastInk(base),.80);
  const COLORREF edge=shade(base,-26),recess=shade(base,-30),header=nuageHeader(base);
  const COLORREF grInk=themeColor("vu_gr_fgcol",rgb(208,45,49)),grBg=themeColor("vu_gr_bgcol",shade(recess,-10));
  static COLORREF prevBase=CLR_INVALID,prevInk=CLR_INVALID;
  if(base!=prevBase||ink!=prevInk){releaseDrawObjects();prevBase=base;prevInk=ink;}
  // A compact stereo instrument frees rack space without sacrificing the
  // common meter height. Surround-capable banks keep their square plots.
  const bool focused=unitFocused(panel);
  const bool pluginEditing=PluginEdit::active(panel);
  const bool compactPan=!focused&&!pluginEditing&&compactStereoBank();
  const int overview=Y(5),nameDesign=mixNameY(compactPan),names=Y(nameDesign),meters=Y(nameDesign+NuageNameSectionH),encoder=Y(690);
  g_mixSplitY[panel]=names;g_mixMeterY[panel]=meters;
  if(g_routeMenu.open)g_rackUnfoldStart=0; // Menus require final, stable hit geometry.
  const double unfold=g_perfDisplay?rackUnfoldFraction():1.;
  g_rackUnfoldFinished[panel]=unfold>=1.||focused||pluginEditing;
  const COLORREF chassis=rgb(9,9,10); // Near-black space between mixer sections.
  // The strip tint continues through the encoders; only the value and
  // switch instruments have their own recessed surfaces.
  const auto stripFace=[&](int i){return shade(base,i%2?-7:0);};
  const COLORREF focusFace=shade(base,-38);
  const COLORREF encoderWell=mixColor(base,rgb(8,9,11),.78);
  const COLORREF encoderInk=contrastInk(encoderWell);
  rect(dc,0,0,width,height,focused||pluginEditing?focusFace:chassis);
  MediaTrack* focus=unitFocusTrack(panel);
  // Blank bank positions retain only the console chassis. Keep a separate
  // assignment mask so channel content/footer cannot draw over them.
  bool assigned[8]{},selectedBank[8]{};
  int assignedRight=0;
  for(int i=0;i<8;++i){
    const int x=i*width/8,right=(i+1)*width/8,w=right-x,index=g_bank+panel*8+i;
    MediaTrack* tr=trackAt(index);
    if(!routeValid(tr))tr=nullptr;
    assigned[i]=tr!=nullptr;
    if(tr)assignedRight=right;
    if(!focused&&!tr&&!pluginEditing)continue;
    // Plug-in editing assigns all eight encoders to the edited FX, not
    // to the banked tracks. Keep those cells, but omit empty channel UI.
    if(!focused&&!pluginEditing&&tr){
    const bool selected=tr&&apiGetVal&&apiGetVal(tr,"I_SELECTED")>0.5;
    selectedBank[i]=selected;
    // One continuous alternating channel background, racks to encoders.
    rect(dc,x,overview,w,height-overview,stripFace(i));
    const COLORREF rackFace=selected?shade(stripFace(i),13):stripFace(i);
    if(selected)rect(dc,x,overview,w,names-overview,rackFace);
    for(int r=0;r<RackCount;++r){
      if(!rackHeaderVisible(r))continue;
      const int designTop=rackHeaderTop(r,unfold),top=Y(designTop);
      const bool expanded=g_openRack==r;
      const int hh=std::max(1,Y(designTop+18)-top);
      consoleRackHeader(dc,x,top,w,hh,header,expanded);
      const COLORREF hi=contrastInk(header);
      const int lamp=std::max(5,Y(10)),ly=top+(hh-lamp)/2;
      const COLORREF lampColor=expanded?mixColor(header,rackTint(TintEQ),.65):mixColor(header,contrastInk(hi),.65);
      if(g_gpuPaintPanel>=0)g_gpu[panel].addEllipse(x+7+lamp*.5f,ly+lamp*.5f,lamp*.5f,lampColor);
      else{auto ob=SelectObject(dc,cachedBrush(lampColor));auto op=SelectObject(dc,GetStockObject(NULL_PEN));
        Ellipse(dc,x+7,ly,x+7+lamp,ly+lamp);SelectObject(dc,op);SelectObject(dc,ob);}
      std::string rn=g_rackNames[r];for(char& c:rn)if(c>='a'&&c<='z')c-=32;
      label(dc,rn,x+7+lamp+5,top,w-7-lamp-9,hh,font(10),hi,false,true);
      if(!expanded)continue;
      const int start=designTop+20+(r==RackEQ?NuageEQGraphH:0);
      const int fullBottom=Y(designTop+20+rackContentHeight(r)),revealedBottom=Y(designTop+20+rackRevealHeight(r,unfold));
      const size_t firstGR=g_liveGR[panel].size();
      rect(dc,x,Y(designTop+20),w,fullBottom-Y(designTop+20),shade(rackFace,-12));
      if(r==RackInserts||r==RackSends||r==RackCues)themeArt(dc,r==RackInserts?"mcp_fxlist_bg.png":"mcp_sendlist_bg.png",x,Y(designTop+20),w,Y(designTop+20+rackContentHeight(r))-Y(designTop+20));
      if(r==RackEQ)paintNuageEQGraph(dc,tr,channelEQFX(tr),x+4,Y(designTop+20),w-8,Y(NuageEQGraphH-3));
      const auto order=r==RackStrip?stripOrder(tr):std::array<int,6>{{0,1,5,2,3,4}};int nextRow=start;
      for(int row=0;row<rackSlots(r);++row){
        const int slot=r==RackStrip?order[row]:row;
        const int pitch=rackRowHeight(r,slot),rowTop=nextRow;nextRow+=pitch;
        const int sy=Y(rowTop),sh=std::max(1,Y(rowTop+pitch-2)-sy);
        line(dc,x,sy+sh+(r==RackEQ?1:0),right,sy+sh+(r==RackEQ?1:0),mixColor(base,header,.17));
        COLORREF bg=recess,fg=ink;
        std::string value;
        if(r==RackRouting){
          if(tr){
            if(slot==0){
              value=nuageInputRoute(tr);
              if(value!="No Bus"){bg=rackTint(TintInput);fg=contrastInk(bg);}
            }else{
              const int logical=slot+7; // outputs 1..8 -> logical sends 9..16
              const int send=nuageRouteSend(tr,logical);
              value=nuageOutputRoute(tr,logical);
              if(auxSendValid(tr,send)){
                bg=rackTint(TintDirect);
                if(auxValue(tr,send,"B_MUTE",0.0)>=0.5)bg=shade(bg,-12);
                fg=contrastInk(bg);
              }
            }
          }
          const bool current=g_routingMode&&g_routingPage==slot;
          const bool exists=!value.empty()&&value!="No Bus";
          if(exists||current){
            const COLORREF slotColor=exists?mixColor(recess,bg,.75):recess;
            if(!themeArt(dc,exists?"mcp_fxlist_norm.png":"mcp_fxlist_empty.png",x+5,sy+1,w-10,std::max(1,sh-2),exists?slotColor:CLR_INVALID))consoleSlot(dc,x+5,sy+1,w-10,std::max(1,sh-2),slotColor,current?mixColor(header,ink,.5):shade(base,-15));
            else if(current)consoleOutline(dc,x+5,sy+1,w-10,std::max(1,sh-2),mixColor(header,ink,.5),3);
            const COLORREF slotInk=contrastInk(exists?mixColor(recess,bg,.75):recess);
            label(dc,value,x+10,sy,w-32,sh,font(11),slotInk);
            if(current)label(dc,"v",right-19,sy,12,sh,font(10),slotInk,true);
          }
        }else if(r==RackPre){
          const int fx=channelPreFX(tr);const Param p=preRead(tr,fx,slot);
          const COLORREF accent=rackPreColor(slot);
          const bool active=preActive(tr,fx,slot);
          if(slot==5){
            const COLORREF c=active?mixColor(recess,accent,.75):recess;
            rect(dc,x+4,sy,w-8,sh,c);nuageFrame(dc,x+4,sy,w-8,sh,shade(base,-7));
            slotText(dc,p.title,x+8,sy,w/2-8,sh,font(10),contrastInk(c));
            slotText(dc,p.value,x+w/2,sy,w/2-8,sh,font(10),contrastInk(c),true);
          }else paintEQSlider(dc,p,x+4,sy,w-8,sh,slot==4,active,font(10),accent,p.title);
          if(g_filterMode&&preIndex()==slot)nuageFrame(dc,x+4,sy,w-8,sh,shade(accent,12));
        }else if(r==RackEQ){
          const int fx=channelEQFX(tr),band=3-slot;
          const bool active=nuageEQBandOn(tr,fx,band)&&nuageEQGlobalOn(tr,fx);
          const COLORREF accent=rackTint(TintEQ);
          const int fs=font(11),bx=x+4,bw=w-8;
          const int headH=std::max(1,Y(rowTop+eqFieldHeight(0))-sy);
          rect(dc,bx,sy,bw,headH,active?shade(accent,-53):recess);
          slotText(dc,std::to_string(band+1),bx+3,sy,bw-6,headH,fs,active?rgb(220,235,222):ink);
          const auto type=inlinePanParam(tr,fx,nuageEQParam(tr,fx,band,"Type"),"Type");
          slotText(dc,type.value=="--"&&fx>=0&&(band==1||band==2)?"Bell":type.value,bx+3,sy,bw-6,headH,fs,active?rgb(220,235,222):ink,true);
          for(int k=1;k<=3;++k){
            const int dy=rowTop+eqFieldTop(k),yy=Y(dy),hh=std::max(1,Y(dy+eqFieldHeight(k))-yy);
            const auto p=k==3?inlinePanParam(tr,fx,nuageEQParam(tr,fx,band,"Q"),"Q"):nuageEQRead(tr,fx,band,k==2);
            paintEQSlider(dc,p,bx,yy,bw,hh,k==1,active,fs,accent,k==1?"Gain":k==2?"Freq":"Q");
            if(g_eqMode&&!g_filterMode&&inlineEQBand()==band&&k==(inlineEQField(panel,i)==0?1:inlineEQField(panel,i)==1?2:3))nuageFrame(dc,bx,yy,bw,hh,shade(accent,25));
          }
        }else if(r==RackVCA){
          const int group=vcaGroup(tr);const bool active=slot>0&&vcaOn(tr,slot-1,group);
          const COLORREF accent=rackTint(TintVCA),color=slot==0&&group>0?mixColor(recess,accent,.65):active?accent:recess;
          rect(dc,x+4,sy,w-8,sh,color);
          themeArt(dc,active||(slot==0&&group>0)?"mcp_fxlist_norm.png":"mcp_fxlist_empty.png",x+4,sy,w-8,sh,color);
          const std::string value=slot==0?vcaGroupName(group):vcaLabels[slot-1];
          label(dc,value,x+8,sy,w-30,sh,font(10),contrastInk(color),false,true);
          label(dc,slot==0?"v":active?"ON":"OFF",right-28,sy,24,sh,font(10),contrastInk(color),true,true);
          if(g_vcaMode&&!focused&&g_vcaPage==slot)rect(dc,x+4,sy,2,sh,accent);
        }else if(r==RackInserts){
          const int logical=(g_insertPage/8)*8+slot,fx=insertFX(tr,logical);
          const bool on=fx>=0&&apiFXGetEnabled&&apiFXGetEnabled(tr,fx);
          const COLORREF accent=rackTint(TintInsert),color=on?accent:recess;
          const bool current=g_insertMode&&!focused&&g_insertPage==logical;
          const COLORREF slotBg=fx>=0?mixColor(recess,accent,on?.66:.20):shade(base,-22);
          const bool themedInsert=themeArt(dc,fx<0?"mcp_fxlist_empty.png":on?"mcp_fxlist_norm.png":"mcp_fxlist_byp.png",x+5,sy+1,w-10,std::max(1,sh-2));
          if(!themedInsert)consoleSlot(dc,x+5,sy+1,w-10,std::max(1,sh-2),slotBg,current?mixColor(header,ink,.55):shade(base,-35));
          else if(current)consoleOutline(dc,x+5,sy+1,w-10,std::max(1,sh-2),mixColor(header,ink,.55),3);
          const COLORREF insertInk=themedInsert?themeColor(on?"mcp_fx_normal":"mcp_fx_bypassed",contrastInk(slotBg)):contrastInk(slotBg);
          if(fx>=0){
            if(current){label(dc,on?"IN":"OFF",x+5,sy,19,sh,font(9),insertInk,true);label(dc,"E",right-23,sy,18,sh,font(10),insertInk,true);}
            label(dc,insertName(tr,fx),x+(current?26:9),sy,std::max(1,w-(current?52:18)),sh,font(10),insertInk);
          }else if(current)label(dc,"v",right-23,sy,18,sh,font(10),insertInk,true);
        }else if(r==RackStrip){
          const int hh=std::min(sh,std::max(1,Y(18)));
          g_stripOrderHits[panel].push_back({{x+5,sy,right-5,sy+hh},tr,slot});
          if(slot==5){
            const int eq=channelEQFX(tr);const bool on=nuageEQGlobalOn(tr,eq);
            const COLORREF bg=on?mixColor(recess,rackTint(TintEQ),.86):mixColor(base,header,.30);
            if(!themeArt(dc,on?"mcp_fxlist_norm.png":"mcp_fxlist_byp.png",x+5,sy+1,w-10,std::max(1,hh-2),bg))consoleSlot(dc,x+5,sy+1,w-10,std::max(1,hh-2),bg,mixColor(bg,ink,.35),7);
            label(dc,"EQ",x+10,sy,w-34,hh,font(10),contrastInk(bg),false,true);
            label(dc,"E",right-22,sy,18,hh,font(10),contrastInk(bg),true);
            continue;
          }
          const int fx=stripModuleFX(tr,slot);const auto& spec=stripSpecs[slot];const bool on=stripOn(tr,fx,slot);
          const COLORREF accent=rackStripColor(slot);
          const COLORREF moduleBg=on?mixColor(recess,accent,.86):mixColor(base,header,.30);
          if(!themeArt(dc,on?"mcp_fxlist_norm.png":"mcp_fxlist_byp.png",x+5,sy+1,w-10,std::max(1,hh-2),moduleBg))consoleSlot(dc,x+5,sy+1,w-10,std::max(1,hh-2),moduleBg,mixColor(moduleBg,ink,.35),7);
          label(dc,stripTitle(tr,slot),x+10,sy,w-34,hh,font(10),contrastInk(moduleBg),false,true);
          label(dc,"v",right-22,sy,18,hh,font(10),contrastInk(moduleBg),true);
          if(g_stripMode&&g_stripPage==slot)
            paintStripBody(dc,tr,panel,i,slot,x+5,sy+hh+1,w-10,sh-hh-2,base,ink,false,false);
        }else if(r==RackSends||r==RackCues){
          const bool cue=r==RackCues;const int logical=logicalRouteSlot(r,slot),send=nuageRouteSend(tr,logical);
          const bool exists=auxSendValid(tr,send),on=exists&&auxValue(tr,send,"B_MUTE",0)<.5,pre=exists&&auxValue(tr,send,"I_SENDMODE",0)!=0;
          const auto row=sendRowGeometry(x,w);const int cw=row.preX-row.muteX-1;
          const COLORREF accent=rackSendColor(cue,pre);
          const bool pan=!cue&&isAltHeld();
          const Param p=sendRead(tr,logical,pan);
          const bool current=g_auxMode&&!focused&&g_cueMode==cue&&g_auxPage==slot;
          const int rowH=cue?std::max(1,Y(rowTop+19)-sy):sh;
          const COLORREF slotInk=mixColor(ink,contrastInk(recess),.84);
          if(exists){
            paintSlotFill(dc,p,x+4,sy+1,w-8,std::max(1,rowH-2),pan,on,accent,true);
            const COLORREF fg=on?slotInk:mixColor(slotInk,recess,.27);
            slotText(dc,on?"ON":"OFF",row.muteX,sy,cw,rowH,font(8),fg);
            slotText(dc,pre?"P":"F",row.preX+1,sy,cw-2,rowH,font(10),fg);
            slotText(dc,auxDestinationName(tr,send),row.nameX+2,sy,row.nameW-2,rowH,font(10),fg);
            slotText(dc,p.value,row.levelX,sy,row.levelW-2,rowH,font(10),fg,true);
          }else{
            if(!themeArt(dc,"mcp_sendlist_empty.png",x+4,sy+1,w-8,std::max(1,rowH-2)))consoleSlot(dc,x+4,sy+1,w-8,std::max(1,rowH-2),shade(base,-22),shade(base,-35));
            if(cue)slotText(dc,"Cue "+std::to_string(slot+1),x+9,sy,w-18,rowH,font(10),mixColor(slotInk,recess,.35));
          }
          if(cue){
            const int py=sy+rowH,ph=std::max(1,sh-rowH);
            if(exists){
              auto pp=sendRead(tr,logical,true);if(std::abs(pp.norm-.5)<.0001)pp.value="C";
              paintEQSlider(dc,pp,x+4,py,w-8,ph,true,on,font(10),accent,"",true);
            }else{
              if(!themeArt(dc,"mcp_sendlist_empty.png",x+4,py,w-8,ph))consoleSlot(dc,x+4,py,w-8,ph,shade(base,-22),shade(base,-35));
              slotText(dc,"C",x+9,py,w-18,ph,font(10),mixColor(slotInk,recess,.35),true);
            }
          }
          if(current)consoleOutline(dc,x+4,sy+1,w-8,std::max(1,sh-2),mixColor(header,contrastInk(header),.55),3);
        }else{
          rect(dc,x+4,sy,w-8,sh,recess);
          label(dc,"Not implemented",x+8,sy,w-16,sh,font(10),contrastInk(recess),true);
        }
      }
      if(revealedBottom<fullBottom){
        // Draw the full-sized rack, then reveal only its unfolded portion.
        // Later headers are painted at the corresponding animated positions.
        rect(dc,x,revealedBottom,w,fullBottom-revealedBottom,rackFace);
        auto& gr=g_liveGR[panel];
        gr.erase(std::remove_if(gr.begin()+firstGR,gr.end(),[&](const LiveGR& meter){return meter.y+meter.h>revealedBottom;}),gr.end());
      }
    }
    const int native=tr&&apiGetTrackColor?apiGetTrackColor(tr):0;
    const COLORREF trackCol=native?(COLORREF)(native&0xffffff):shade(base,25);
    const int nameH=std::max(1,meters-names-Y(12));
    // Keep the track's identity color regardless of selection.
    const int nameY=names+Y(6);
    rect(dc,x+1,nameY,w-2,nameH,trackCol);
    if(tr)label(dc,trackName(tr,index),x+6,nameY,w-12,nameH,font(12),contrastInk(trackCol),false,true);
    const int linkY=meters+Y(7),linkH=std::max(8,Y(16));
    paintMixerLink(dc,tr,x+4,linkY,w-8,linkH,base,ink,font(10));
    const int graphSide=std::max(10,std::min(w-14,Y(NuageSurroundPanSize))),gx=x+(w-graphSide)/2,gy=meters+Y(30);
    const int mTop=gy+(compactPan?Y(NuageStereoPanSize):graphSide)+Y(12),mBottom=encoder-Y(25),mH=std::max(1,mBottom-mTop);
    // Shared, theme-tinted dark palette for the pan and meter wells.
    const int meterMax=std::max({1,(int)GetRValue(recess),(int)GetGValue(recess),(int)GetBValue(recess)});
    const double meterTint=std::min(1.0,42.0/meterMax);
    const COLORREF meterBg=rgb((int)std::lround(GetRValue(recess)*meterTint),
                             (int)std::lround(GetGValue(recess)*meterTint),
                             (int)std::lround(GetBValue(recess)*meterTint));
    const COLORREF meterInk=themeColor("col_vudbscale",contrastInk(meterBg));
    const int wellTop=mTop-Y(6);
    const int panTop=meters+Y(27),panBottom=wellTop-Y(2);
    // Recessed instruments within the common meter panel, not a
    // continuous per-channel border from racks to encoder displays.
    consoleSlot(dc,x+4,panTop,w-8,std::max(1,panBottom-panTop),meterBg,shade(base,-12),5);
    rect(dc,x+3,wellTop,w-6,std::max(1,encoder-Y(4)-wellTop),meterBg);
    consoleOutline(dc,x+2,wellTop,w-4,std::max(1,encoder-Y(3)-wellTop),shade(base,-12),3);
    const int panFX=tr?surroundPanFX(tr):-1;
    // Only spatial panners need a square grid.
    if(panFX>=0)for(int j=1;j<5;++j){
      const int d=j*graphSide/5;
      if(g_gpuPaintPanel>=0){
        auto& out=g_gpu[g_gpuPaintPanel];const COLORREF c=shade(meterBg,22);
        out.addLine(gx+d+.5f,gy+.5f,gx+d+.5f,gy+graphSide-.5f,c);out.addLine(gx+.5f,gy+d+.5f,gx+graphSide-.5f,gy+d+.5f,c);
      }else{
        line(dc,gx+d,gy,gx+d,gy+graphSide,shade(meterBg,22));line(dc,gx,gy+d,gx+graphSide,gy+d,shade(meterBg,22));
      }
    }
    const NuagePanMap& panMap=nuagePanMap(panel*8+i,tr,panFX);
    if(tr){
      if(panFX>=0&&apiFXNormalized){
        // Input X/Y are absolute source coordinates, not global scene offsets.
        // ReaSurroundPan X polarity is reversed relative to the display.
        // Keep the already verified Y polarity. Color follows the input,
        // never its current position, so moving a source cannot change its role.
        int inputCount=panMap.inputs;
        if(inputCount<1){
          inputCount=0;
          for(const auto& entry:panMap.axes)
            if(entry.second.x>=0&&entry.second.y>=0)
              inputCount=std::max(inputCount,entry.first);
        }
        for(const auto& entry:panMap.axes){
          const NuagePanAxes& a=entry.second;
          if(a.x<0||a.y<0)continue;
          const double nx=apiFXNormalized(tr,panFX,a.x),ny=apiFXNormalized(tr,panFX,a.y);
          if(!std::isfinite(nx)||!std::isfinite(ny))continue;
          nuagePanDot(dc,gx,gy,graphSide,1.0-nx,1.0-ny,
                      nuageInputColor(entry.first,inputCount));
        }
      }else if(panFX<0){
        paintNativePanInstrument(dc,tr,x+6,panTop+2,w-12,std::max(1,panBottom-panTop-4),compactPan,ink);
      }
      const int scaleW=std::min(std::max(7,Y(12)),std::max(1,w/5)),faderW=std::min(std::max(7,Y(10)),std::max(1,w/5)); // slim GR and arrow gutters only
      g_liveMeters[panel][i]={tr,x,right,mTop,mBottom,height,scaleW,faderW,meterBg,meterInk,base};
      g_liveMeters[panel][i].grInk=grInk;g_liveMeters[panel][i].grBg=mixColor(meterBg,grBg,.35);
      if(previousTracks[i]==tr)g_liveMeters[panel][i].pixels=previousPixels[i];
      paintLiveMeter(dc,g_liveMeters[panel][i],panel,i);
    }
    } // Normal multi-channel rack, panner and meter layer.
    // Focus and plug-in editing use the same physical encoder cells as
    // Inline; do not replace their strip tints with the dark focus canvas.
    const COLORREF encoderFace=stripFace(i);
    if(focused||pluginEditing)rect(dc,x,encoder,w,height-encoder,encoderFace);
    Param p{"","--",0.0};
    if(PluginEdit::active(panel))p=PluginEdit::read(panel,i);
    else if(focused)p=focusRead(focus,focusCell(focus,panel,i));
    else if(tr){
      if(g_routingMode)p=getInlineRouting(tr);
      else if(g_vcaMode)p=getInlineVCA(tr);
      else if(g_insertMode)p=getInlineInsert(tr);
      else if(g_rackPreviewMode)p={g_rackNames[g_previewRack],"--",0.0};
      else if(g_stripMode)p=getInlineStrip(tr);
      else if(g_auxMode)p=getInlineAux(tr);
      else if(g_filterMode)p=getInlineFilter(tr);
      else if(g_eqMode)p=getInlineEQ(tr,panel,i);
      else p=getInlinePan(tr);
    }
    const COLORREF accent=encoderAccent(panel,i);
    if(tr||focused||PluginEdit::active(panel)){
      if(g_flip&&!PluginEdit::active(panel)){
        const auto b=flipBinding(panel,i);
        if(b.valid())p={std::string("F: ")+b.title,flipValue(b),flipNorm(b)};
        else p={"F: --","--",0.};
      }
      // The name is printed directly on the strip. Restore the full
      // horizontal value bar with its readout overlaid on the color fill.
      const int bx=x+7,bw=std::max(1,w-14),by=encoder+Y(24),bh=std::max(1,Y(26));
      // Small assignment-color LED at the top of each active encoder.
      const int ty=encoder+Y(10),th=std::max(1,Y(13));
      rect(dc,bx,encoder+Y(5),bw,std::max(1,Y(3)),accent);
      rect(dc,bx,by,bw,bh,encoderWell);
      const auto sw=PluginEdit::active(panel)?EncoderSwitch{"ON",PluginEdit::isToggle(panel,i),p.norm>=.5}:focused?focusSwitch(focus,focusCell(focus,panel,i),panel,i):encoderSwitch(tr,panel,i);
      const int swW=sw.available?std::min(bw,std::max(w/2,Y(42))):0;
      label(dc,p.title,bx,ty,bw,th,font(11),contrastInk(encoderFace),true,true);
      if(swW>0){
        const int sx=x+(w-swW)/2,sy=encoder+Y(52),sh=std::max(1,Y(12));
        const bool amber=sw.label=="PHASE"||sw.label=="PRE"||sw.label=="POST"||sw.label=="SC"||sw.label=="HR"||sw.label=="AR"||sw.label=="AM"||sw.label=="SK"||sw.label=="AUTO REL"||sw.label=="AUTO MK";
        const COLORREF lamp=amber?rgb(226,162,39):rgb(60,202,53);
        const COLORREF sbg=sw.on?mixColor(encoderWell,lamp,.85):encoderWell;
        rect(dc,sx,sy,swW,sh,sbg);
        label(dc,sw.label,sx+1,sy,std::max(1,swW-2),sh,font(10),contrastInk(sbg),true,true);
      }
      const int shapeChoice=focused?focusShapeChoice(focus,panel,i):-1;
      if(shapeChoice>=0&&i>=2){const int pf=surroundPanFX(focus);p={"Z SHAPE",panShapeLabel(focus,pf,shapeChoice,panShapeSteps(focus,pf)),0.};}
      if(p.value!="--"){
        const int fill=(int)std::lround(bw*clamp01(p.norm));
        if(fill>0){
          rect(dc,bx,by,std::clamp(fill,0,bw),bh,accent);
        }
      }
      // Keep the value legible even where the text crosses bright fill.
      const int valueH=g_flip?bh/2:bh,valueFont=font(g_flip?11:13);
      label(dc,p.value,bx+1,by+1,bw,valueH,valueFont,rgb(5,7,9),true,true);
      label(dc,p.value,bx,by,bw,valueH,valueFont,encoderInk,true,true);
      if(g_flip&&tr&&apiGetVal){
        const double vol=surfaceVolume(tr);char v[40]{};
        if(vol>0)std::snprintf(v,sizeof(v),"ENC VOL %+.1f dB",ampDB(vol));
        else std::snprintf(v,sizeof(v),"ENC VOL -inf");
        label(dc,v,bx+1,by+bh/2+1,bw,bh-bh/2,font(10),rgb(5,7,9),true);
        label(dc,v,bx,by+bh/2,bw,bh-bh/2,font(10),encoderInk,true);
      }
    }
    // Alternating strip tints separate all eight encoder cells in every mode.
  }
  if(focused&&!pluginEditing){
    // Nuage Channel Settings: constant selected-track overview, fixed
    // right meter, and lower contextual panel above the encoder displays.
    const int contentW=std::min(width*3/4,Y(840));
    const int contentX=(width-contentW)/2,contentRight=contentX+contentW;
    const int rack=g_unitFocus[panel].rack;
    const int panelTop=Y(52),panelBottom=encoder-Y(35);
    rect(dc,contentX-3,panelTop-3,contentW+6,panelBottom-panelTop+6,recess);
    consoleBevel(dc,contentX-3,panelTop-3,contentW+6,panelBottom-panelTop+6,base);
    label(dc,std::string("Channel: ")+(focus?trackName(focus,0):"No channel selected"),contentX,Y(12),contentW,Y(34),font(22),contrastInk(shade(base,-38)),true,true);
    paintChannelOverview(dc,focus,panel,contentX,panelTop,contentW,Y(218),base,ink);
    const int focusEQFX=channelEQFX(focus);
    const bool nativeEQFocus=g_autoFocusEQEditor&&(rack==RackEQ||rack==RackPre)&&surfaceReaEQ(focus,focusEQFX);
    if(!nativeEQFocus)paintChannelMiniGraphs(dc,focus,panel,contentX,Y(274),contentW,Y(83),base,ink);
    const int mt=Y(75),mb=panelBottom-Y(28),mx=contentRight+Y(12),mr=std::min(width-Y(2),mx+Y(78)),scaleW=std::max(5,Y(10)),arrowW=std::max(4,Y(7));
    const int barsX=mx+scaleW+Y(2),barsW=std::max(1,mr-barsX-arrowW-Y(3));
    rect(dc,mx,Y(52),mr-mx,panelBottom-Y(52),shade(base,-38));
    label(dc,"LEVEL",mx,Y(52),mr-mx,Y(21),font(10),contrastInk(shade(base,-38)),true,true);
    g_focusMeter[panel]={focus,barsX,mt,barsW,std::max(1,mb-mt)};
    if(previousFocus.track==focus)g_focusMeter[panel].pixels=previousFocus.pixels;
    g_focusMeter[panel].ink=themeColor("col_vudbscale",contrastInk(rgb(17,21,24)));
    g_focusMeter[panel].font=font(10);
    g_focusMeter[panel].grW=scaleW;g_focusMeter[panel].arrowW=arrowW;
    g_focusMeter[panel].bg=shade(recess,-10);g_focusMeter[panel].grInk=grInk;g_focusMeter[panel].grBg=mixColor(g_focusMeter[panel].bg,grBg,.35);
    paintFocusMeterLive(dc,panel);
    if(focus&&apiGetVal){const double vol=surfaceVolume(focus);char v[32]{};if(vol>0)std::snprintf(v,sizeof(v),"%+.1f dB",ampDB(vol));else std::snprintf(v,sizeof(v),"-inf dB");label(dc,v,mx,mb+Y(5),mr-mx,Y(20),font(11),ink,true);}
    const int top=nativeEQFocus?Y(275):Y(362),bottom=panelBottom,body=top+Y(23),h=std::max(1,bottom-body);
    rect(dc,contentX,top,contentW,bottom-top,shade(base,-12));
    if(!nativeEQFocus)rect(dc,contentX,top,contentW,Y(21),header);
    const auto pages=activeKnobset(panel);
    const std::string focusTitle=PluginEdit::active(panel)?"PLUG-IN EDIT   |   PAGE "+std::to_string(PluginEdit::current(panel)+1)+" / "+std::to_string(PluginEdit::count(panel)):std::string(focusModeName(panel))+(pages.page?"   |   PAGE "+std::to_string(*pages.page+1)+" / "+std::to_string(pages.count):"");
    if(!nativeEQFocus)label(dc,focusTitle,contentX+6,top,contentW-12,Y(21),font(13),ink,true,true);
    if(nativeEQFocus){
      // Native editor occupies this whole region. Keep a response curve
      // behind it as a fallback if the editor has not opened or is closed.
      const RECT bounds=focusEQBounds(width,height);
      if(!PluginEdit::floating||!PluginEdit::floating(focus,focusEQFX))
        paintNuageEQGraph(dc,focus,focusEQFX,bounds.left+3,bounds.top+3,bounds.right-bounds.left-6,bounds.bottom-bounds.top-6);
    }else if(rack==RackStrip){
      paintFocusDynamicsKnobs(dc,focus,panel,contentX+3,body,contentW-6,h,base,ink);
    }else if(rack==RackEQ||rack==RackPre){
      const int gx=contentX+Y(35),gy=body+Y(6),gw=contentRight-gx-Y(12),gh=std::max(8,h-Y(30));
      paintNuageEQGraph(dc,focus,channelEQFX(focus),gx,gy,gw,gh,rack==RackPre);
      for(int db=-24;db<=24;db+=12){
        const int yy=gy+3+(int)std::lround((.5-db/48.)*(gh-7));
        label(dc,(db>0?"+":"")+std::to_string(db),contentX,yy-Y(6),gx-contentX-3,Y(12),font(10),ink,true);
      }
      for(double hz:{20.,100.,1000.,10000.,20000.}){
        const int xx=gx+3+(int)std::lround(nuageCurve::hzToX(hz)*(gw-7));
        char t[16]{};if(hz>=1000.)std::snprintf(t,sizeof(t),"%.0fk",hz/1000.);else std::snprintf(t,sizeof(t),"%.0f",hz);
        const int tw=Y(40),tx=std::clamp(xx-tw/2,contentX,std::max(contentX,contentRight-tw));
        label(dc,t,tx,gy+gh+Y(2),tw,Y(18),font(10),ink,true);
      }
    }else if(rack<0){
      const int half=contentW/2;
      label(dc,"TOP VIEW  /  L-R  F-R",contentX,body,half,Y(18),font(11),ink,true,true);
      label(dc,"FRONT VIEW  /  L-R  B-T",contentX+half,body,contentW-half,Y(18),font(11),ink,true,true);
      paintChannelPanView(dc,focus,panel,contentX,body+Y(18),half,h-Y(18),false,ink);
      paintChannelPanView(dc,focus,panel,contentX+half,body+Y(18),contentW-half,h-Y(18),true,ink);
    }else{
      const int third=contentW/3,hh=Y(18),row=std::max(1,(h-hh)/8),stripFX=channelStripFX(focus),fx=channelEQFX(focus);
      for(int j=0;j<3;++j){
        const int left=contentX+j*third,cw=j==2?contentW-2*third:third;
        rect(dc,left,body,cw-1,hh,shade(base,7));
        label(dc,j==0?"STRIP":j==1?"EQ":"PAN",left,body,cw-1,hh,font(11),ink,true,true);
      }
      for(int m=0;m<5;++m){
        const bool on=stripOn(focus,stripFX,m);
        const COLORREF c=on?rackStripColor(m):shade(base,2);
        rect(dc,contentX+3,body+hh+m*row,third-6,row-1,c);
        label(dc,stripSpecs[m].title,contentX+7,body+hh+m*row,third-14,row-1,font(10),contrastInk(c));
      }
      for(int band=0;band<4;++band){
        const int bw=third/2,bx=contentX+third+(band%2)*bw+2,by=body+hh+(band/2)*4*row;
        const bool on=nuageEQBandOn(focus,fx,band)&&nuageEQGlobalOn(focus,fx);
        label(dc,std::to_string(band+1),bx,by,bw-4,row,font(10),ink);
        paintEQSlider(dc,nuageEQRead(focus,fx,band,false),bx,by+row,bw-4,row-1,true,on,font(10),rackTint(TintEQ),"Gain");
        paintEQSlider(dc,nuageEQRead(focus,fx,band,true),bx,by+2*row,bw-4,row-1,false,on,font(10),rackTint(TintEQ),"Freq");
        const auto q=inlinePanParam(focus,fx,nuageEQParam(focus,fx,band,"Q"),"Q");
        paintEQSlider(dc,q,bx,by+3*row,bw-4,row-1,false,on,font(10),rackTint(TintEQ),"Q");
      }
      const int pf=surroundPanFX(focus),px=contentX+2*third+3,pw=contentW-2*third-6;
      for(int j=0;j<8;++j){
        const auto p=panRead(focus,pf,j/2,j%2);
        const int cw=pw/2,bx=px+(j/4)*cw,by=body+hh+(j%4)*row;
        rect(dc,bx,by,cw-2,row-1,shade(base,5));
        label(dc,p.title,bx+2,by,cw-4,row-1,font(10),ink);
      }
    }
  }
  if(focused||pluginEditing){
    const int gap=std::max(1,Y(3));
    rect(dc,0,encoder-gap,width,2*gap,chassis);
    consoleSectionFrame(dc,width,encoder+gap,height,base,header,5);
  }
  // The small unused footer below the encoder values disambiguates
  // F1..F8 when the upper eight pages are active.
  if(PluginEdit::active(panel)){
    const int fy=encoder+Y(65),fh=std::max(1,height-fy-1),fx=PluginEdit::resolve(panel);
    const auto title=(fx>=0?insertName(PluginEdit::units[panel].track,fx):std::string("PLUG-IN"))+"   |   PAGE "+std::to_string(PluginEdit::current(panel)+1)+" / "+std::to_string(PluginEdit::count(panel))+"   |   CLICK TO EDIT MAP";
    label(dc,title,0,fy,width,fh,font(10),contrastInk(base),true);
  }else if(!focused&&assignedRight>0){
    const auto pages=activeKnobset(panel);
    if(pages.page&&pages.count>1){
      const int fy=encoder+Y(65),fh=std::max(1,height-fy-1);
      const std::string pageText="PAGE "+std::to_string(*pages.page+1)+" / "+std::to_string(pages.count);
      label(dc,pageText,0,fy,assignedRight,fh,font(9),contrastInk(base),true);
    }
  }
  if(!focused&&!pluginEditing){
    // Continue alternating column backgrounds and rack lines into empty
    // positions. No dummy titles, controls, or per-channel outlines.
    for(int i=0;i<8;++i)if(!assigned[i]){
      const int x=i*width/8,right=(i+1)*width/8,w=right-x;
      rect(dc,x,overview,w,height-overview,stripFace(i));
      for(int r=0;r<RackCount;++r){
        if(!rackHeaderVisible(r))continue;
        const int rt=rackHeaderTop(r,unfold),top=Y(rt),hh=std::max(1,Y(rt+18)-top);
        consoleRackHeader(dc,x,top,w,hh,header,g_openRack==r);
        if(g_openRack==r){
          const int sy=Y(rt+20),revealBottom=Y(rt+20+rackRevealHeight(r,unfold));
          rect(dc,x,sy,w,revealBottom-sy,shade(stripFace(i),-12));
          for(int j=0;j<rackSlots(r);++j){
            const int yy=Y(rt+20+(r==RackEQ?NuageEQGraphH:0)+rackRowTop(r,j)+rackRowHeight(r,j)-2)+(r==RackEQ?1:0);
            if(yy<revealBottom)line(dc,x,yy,right,yy,mixColor(base,header,.17));
          }
        }
      }
      rect(dc,x+4,names+Y(6),w-8,std::max(1,meters-names-Y(12)),shade(base,-5));
      rect(dc,x+4,meters+Y(5),w-8,std::max(1,encoder-meters-Y(10)),shade(base,i%2?-5:4));
    }
    // Thin separator ONLY through rack header bands and the track title.
    // Expanded rack bodies use alternating tint and uninterrupted rules.
    for(int i=1;i<8;++i){
      const int x=i*width/8;
      for(int r=0;r<RackCount;++r)if(rackHeaderVisible(r)){
        const int rt=rackHeaderTop(r,unfold),top=Y(rt),bottom=Y(rt+18);
        line(dc,x,top,x,bottom,mixColor(header,base,.42));
      }
      line(dc,x,names+Y(6),x,meters-Y(6),shade(base,-10));
      // Alternating strip tints already separate the encoder cells.
    }
    // Dark breathing room and single matte rails, retaining exact physical
    // strip centers and matching the shared rack hit-test coordinates.
    const int gap=std::max(1,Y(3));
    for(int y:{names,meters,encoder})rect(dc,0,y-gap,width,2*gap,chassis);
    consoleSectionFrame(dc,width,overview,names-gap,base,header,7);
    consoleSectionFrame(dc,width,names+gap,meters-gap,base,header,5);
    consoleSectionFrame(dc,width,meters+gap,encoder-gap,base,header,7);
    consoleSectionFrame(dc,width,encoder+gap,height,base,header,5);
    for(int i=0;i<8;++i)if(selectedBank[i]){
      const int x=i*width/8,right=(i+1)*width/8;
      // Stay outside the live GR gutter (x+3) and volume readout.
      consoleOutline(dc,x+1,meters+4,right-x-2,encoder-meters-8,mixColor(header,ink,.55),6);
    }
  }
  if(g_routeMenu.open&&g_routeMenu.panel==panel&&routeMenuValid()){
    const auto l=routeMenuLayout(width,height);
    rect(dc,l.x-1,l.y-1,l.w+2,l.count*l.row+2,edge);
    for(int row=0;row<l.count;++row){
      const int index=g_routeMenu.first+row,yy=l.y+row*l.row;
      const bool sel=index==g_routeMenu.selected;
      rect(dc,l.x,yy,l.w,l.row,sel?nuageInputRouteColor():recess);
      label(dc,g_routeMenu.options[index].name,l.x+8,yy,l.w-16,l.row,font(12),
            contrastInk(sel?nuageInputRouteColor():recess),false,sel);
    }
  }
  const int noticeWidth=focused||pluginEditing?width:assignedRight;
  if(noticeWidth>16&&!g_routeNotice.empty()&&(int)(g_routeNoticeUntil-GetTickCount())>0){
    rect(dc,4,height-Y(28),noticeWidth-8,Y(24),recess);
    label(dc,g_routeNotice,8,height-Y(28),noticeWidth-16,Y(24),font(12),contrastInk(recess),true,true);
  }
}
// Explicit right-button dragging avoids depending on caption hit testing
// for a borderless (WM_NCCALCSIZE) window.
static bool g_dragging[2]{};
static POINT g_dragOrigin[2]{};
static RECT g_dragWindow[2]{};
static void endILP2Drag(HWND hwnd){
  const int panel=(int)GetWindowLongPtr(hwnd,GWLP_USERDATA);
  if(panel<0||panel>=2)return;
  if(g_dragging[panel]){
    g_dragging[panel]=false;
    if(GetCapture()==hwnd)ReleaseCapture();
  }
}
static void toggleILP2Maximize(HWND hwnd){
  ShowWindow(hwnd,IsZoomed(hwnd)?SW_RESTORE:SW_MAXIMIZE);
}
// The nameplate rides with the meter/pan section. Both adjoining dark
// gaps accept the shared vertical splitter without changing strip widths.
struct MixerSplitDrag {HWND hwnd=nullptr;int grabOffset=0;};
static MixerSplitDrag g_mixerSplitDrag;
static bool mixerSplitHit(HWND hwnd,int y){
  const int panel=(int)GetWindowLongPtr(hwnd,GWLP_USERDATA);
  if(panel<0||panel>=2||unitFocused(panel)||PluginEdit::active(panel)||g_routeMenu.open||g_mixSplitY[panel]<=0)return false;
  RECT b{};GetClientRect(hwnd,&b);
  const int hit=std::max(4,(int)std::lround(4*b.bottom/768.));
  return std::abs(y-g_mixSplitY[panel])<=hit;
}
static bool beginMixerSplit(HWND hwnd,int y){
  if(!mixerSplitHit(hwnd,y))return false;
  const int panel=(int)GetWindowLongPtr(hwnd,GWLP_USERDATA);
  g_mixerSplitDrag={hwnd,y-g_mixSplitY[panel]};
  SetCapture(hwnd);SetCursor(LoadCursor(nullptr,IDC_SIZENS));return true;
}
static void finishMixerSplit(HWND hwnd){
  if(g_mixerSplitDrag.hwnd!=hwnd)return;
  g_mixerSplitDrag={};
  const auto path=midiSettingsPath();
  const auto value=std::to_string(g_mixerSplitOffset);
  WritePrivateProfileStringA("Display","MixerSplitOffset",value.c_str(),path.c_str());
  if(GetCapture()==hwnd)ReleaseCapture();
  redrawNuageRacks();
}
static void updateMixerSplit(HWND hwnd,int y){
  if(g_mixerSplitDrag.hwnd!=hwnd)return;
  RECT b{};GetClientRect(hwnd,&b);if(b.bottom<1)return;
  const int offset=EvoInline::offsetForGraph(b.bottom,y-g_mixerSplitDrag.grabOffset);
  if(offset!=g_mixerSplitOffset){g_mixerSplitOffset=offset;redrawNuageRacks();}
  SetCursor(LoadCursor(nullptr,IDC_SIZENS));
}
// Explicit invalidations remain immediate. Project-state notifications
// are coalesced; safety paint covers automation and unreported changes.
struct PanelRefreshState {
  ReaProject* project=nullptr;int change=-1,play=-1;
  DWORD lastProbe=0;bool changed=false;
};
static PanelRefreshState g_panelRefresh[2]{};
static LRESULT CALLBACK winProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
  switch(msg){
    // 16 ms nominal peak refresh (~60 Hz), no global timer-resolution change.
    case WM_CREATE:SetTimer(hwnd,1,16,nullptr);return 0;
    case WM_TIMER:{
      if(!g_perfDisplay||!IsWindowVisible(hwnd)||IsIconic(hwnd))return 0;
      const int panel=(int)GetWindowLongPtr(hwnd,GWLP_USERDATA);
      if(panel<0||panel>1)return 0;
      const DWORD now=GetTickCount();
      // Full paints only during the brief unfolding; each visible bank
      // gets a final frame before normal meter-only ticks resume.
      if(!unitFocused(panel)&&!PluginEdit::active(panel)&&!g_rackUnfoldFinished[panel]){
        g_livePaintPending[panel]=false;InvalidateRect(hwnd,nullptr,FALSE);return 0;
      }
      refreshRackPalette();
      const bool menu=g_routeMenu.open&&g_routeMenu.panel==panel;
      auto& refresh=g_panelRefresh[panel];
      const int play=apiPlayState?apiPlayState():0;
      if(!refresh.lastProbe||now-refresh.lastProbe>=64||play!=refresh.play){
        refresh.lastProbe=now;
        auto* project=wheelProject();
        const int change=apiProjectChangeCount?apiProjectChangeCount(project):-1;
        refresh.changed|=project!=refresh.project||change!=refresh.change||play!=refresh.play;
        refresh.project=project;refresh.change=change;refresh.play=play;
      }
      const DWORD age=now-g_lastFullPaint[panel];
      const DWORD safety=menu?50:(play&5)?500:1000;
      const bool noticeExpired=!g_routeNotice.empty()&&(int)(g_routeNoticeUntil-now)<=0&&(int)(g_routeNoticeUntil-g_lastFullPaint[panel])>0;
      if((!g_gpuActive[panel]&&!g_frameDCs[panel])||!g_lastFullPaint[panel]||age>=safety||
         (refresh.changed&&age>=100)||noticeExpired){
        g_livePaintPending[panel]=false;InvalidateRect(hwnd,nullptr,FALSE);
      }else if(!menu&&!GetUpdateRect(hwnd,nullptr,FALSE)){
        const bool controls=now-g_lastControlPaint[panel]>=50;
        if(controls)g_lastControlPaint[panel]=now;
        g_livePaintPending[panel]=updateLivePanel(hwnd,panel,controls);
      }
      return 0;}
    case WM_ERASEBKGND:return 1;
    // Retain a true edge-to-edge client area with invisible sizing borders.
    case WM_NCCALCSIZE:if(wp)return 0;break;
    case WM_GETMINMAXINFO:{
      const HMONITOR monitor=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST);
      MONITORINFO info{sizeof(info)};
      if(GetMonitorInfoA(monitor,&info)){
        auto *limits=reinterpret_cast<MINMAXINFO*>(lp);
        limits->ptMaxPosition.x=info.rcWork.left-info.rcMonitor.left;
        limits->ptMaxPosition.y=info.rcWork.top-info.rcMonitor.top;
        limits->ptMaxSize.x=info.rcWork.right-info.rcWork.left;
        limits->ptMaxSize.y=info.rcWork.bottom-info.rcWork.top;
        limits->ptMinTrackSize.x=440;
        limits->ptMinTrackSize.y=260;
        return 0;
      }
      break;
    }
    case WM_NCHITTEST:{
      if(IsZoomed(hwnd))return HTCLIENT;
      RECT r{};GetWindowRect(hwnd,&r);
      const int px=(int)(short)LOWORD(lp),py=(int)(short)HIWORD(lp);
      const int grip=8;
      const bool left=px<r.left+grip,right=px>=r.right-grip;
      const bool top=py<r.top+grip,bottom=py>=r.bottom-grip;
      if(top&&left)return HTTOPLEFT;
      if(top&&right)return HTTOPRIGHT;
      if(bottom&&left)return HTBOTTOMLEFT;
      if(bottom&&right)return HTBOTTOMRIGHT;
      if(left)return HTLEFT;
      if(right)return HTRIGHT;
      if(top)return HTTOP;
      if(bottom)return HTBOTTOM;
      return HTCLIENT;
    }
    case WM_SETCURSOR:{
      if(g_mixerSplitDrag.hwnd==hwnd){SetCursor(LoadCursor(nullptr,IDC_SIZENS));return TRUE;}
      if(LOWORD(lp)==HTCLIENT){POINT pt{};GetCursorPos(&pt);ScreenToClient(hwnd,&pt);
        if(mixerSplitHit(hwnd,pt.y)){SetCursor(LoadCursor(nullptr,IDC_SIZENS));return TRUE;}}
      break;
    }
    case WM_RBUTTONDOWN:
    case WM_NCRBUTTONDOWN:{
      const int panel=(int)GetWindowLongPtr(hwnd,GWLP_USERDATA);
      if(panel<0||panel>=2)return 0;
      if(IsZoomed(hwnd))ShowWindow(hwnd,SW_RESTORE);
      GetCursorPos(&g_dragOrigin[panel]);
      GetWindowRect(hwnd,&g_dragWindow[panel]);
      g_dragging[panel]=true;
      SetCapture(hwnd);
      return 0;
    }
    case WM_MOUSEMOVE:{
      if(g_mixerSplitDrag.hwnd==hwnd){
        if(!(wp&MK_LBUTTON))finishMixerSplit(hwnd);else updateMixerSplit(hwnd,(short)HIWORD(lp));
        return 0;
      }
      if(g_stripOrderDrag.hwnd==hwnd){if(!(wp&MK_LBUTTON))finishStripOrderDrag(hwnd,0,0,true);else if(std::abs((short)LOWORD(lp)-g_stripOrderDrag.x)>5||std::abs((short)HIWORD(lp)-g_stripOrderDrag.y)>5)g_stripOrderDrag.move=true;return 0;}
      if(g_eqDrag.hwnd==hwnd){
        if(!(wp&MK_LBUTTON))finishEQDrag();
        else updateEQDrag((short)LOWORD(lp));
        return 0;
      }
      const int panel=(int)GetWindowLongPtr(hwnd,GWLP_USERDATA);
      if(panel>=0&&panel<2&&g_dragging[panel]){
        if(!(GetAsyncKeyState(VK_RBUTTON)&0x8000)){
          endILP2Drag(hwnd);
          return 0;
        }
        POINT current{};GetCursorPos(&current);
        SetWindowPos(hwnd,nullptr,
          g_dragWindow[panel].left+current.x-g_dragOrigin[panel].x,
          g_dragWindow[panel].top+current.y-g_dragOrigin[panel].y,
          0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        return 0;
      }
      break;
    }
    case WM_RBUTTONUP:
    case WM_NCRBUTTONUP:
    case WM_CAPTURECHANGED:
      if(g_mixerSplitDrag.hwnd==hwnd){finishMixerSplit(hwnd);return 0;}
      if(g_stripOrderDrag.hwnd==hwnd)finishStripOrderDrag(hwnd,0,0,true);
      if(g_eqDrag.hwnd==hwnd)finishEQDrag(false);
      endILP2Drag(hwnd);
      return 0;
    case WM_LBUTTONUP:
      if(g_mixerSplitDrag.hwnd==hwnd){finishMixerSplit(hwnd);return 0;}
      if(g_stripOrderDrag.hwnd==hwnd){finishStripOrderDrag(hwnd,(short)LOWORD(lp),(short)HIWORD(lp),false);return 0;}
      if(g_eqDrag.hwnd==hwnd){finishEQDrag();return 0;}
      break;
    case WM_LBUTTONDOWN:{
      RECT b{};GetClientRect(hwnd,&b);
      const int panel=(int)GetWindowLongPtr(hwnd,GWLP_USERDATA);
      const int px=(short)LOWORD(lp),py=(short)HIWORD(lp);
      if(PluginEdit::active(panel)&&py>=(int)std::lround(755*b.bottom/768.0)){PluginEdit::editor(panel);return 0;}
      if(routeMenuClick(panel,px,py,(int)b.right,(int)b.bottom))return 0;
      if(beginMixerSplit(hwnd,py))return 0;
      if(panel>=0&&panel<2&&!unitFocused(panel)&&!PluginEdit::active(panel)&&!g_routeMenu.open)return 0;
      // Rack controls use final coordinates; suppress presses on
      // partially unfolded rows during the brief opening animation.
      if(panel>=0&&panel<2&&!unitFocused(panel)&&!PluginEdit::active(panel)&&!g_rackUnfoldFinished[panel])return 0;
      if(startStripOrderDrag(hwnd,panel,px,py))return 0;
      if(unitFocused(panel)){if(!PluginEdit::active(panel))beginStripBody(hwnd,panel,px,py,true);return 0;}
      if(panel>=0&&panel<2&&b.right>0&&px>=0&&px<b.right){
        int strip=0;while(strip<7&&px>=(strip+1)*b.right/8)++strip;
        if(!routeValid(trackAt(g_bank+panel*8+strip)))return 0;
      }
      if(beginEQSlider(hwnd,panel,px,py,(int)b.right,(int)b.bottom))return 0;
      if(beginExtraRack(hwnd,panel,px,py,(int)b.right,(int)b.bottom))return 0;
      const int rack=rackHit(py,(int)b.bottom);
      if(rack>=0){openNuageRack(g_openRack==rack?-1:rack);return 0;}
      const int slot=routeSlotHit(py,(int)b.bottom);
      if(slot>=0&&panel>=0&&panel<2&&b.right>0&&px>=0&&px<b.right){
        int strip=0;while(strip<7&&px>=(strip+1)*b.right/8)++strip;
        openRouteMenu(panel,strip,slot);return 0;
      }
      break;
    }
    case WM_MOUSEWHEEL:
      if(g_routeMenu.open){moveRouteMenu(-(short)HIWORD(wp)/WHEEL_DELTA);return 0;}
      break;
    case WM_LBUTTONDBLCLK:{
      RECT b{};GetClientRect(hwnd,&b);
      const int panel=(int)GetWindowLongPtr(hwnd,GWLP_USERDATA);
      if(mixerSplitHit(hwnd,(short)HIWORD(lp)))return 0;
      if((short)HIWORD(lp)>=(unitFocused(panel)?std::lround(b.bottom*690./768.):EvoInline::layout(b.bottom,g_mixerSplitOffset).graphTop))
        toggleILP2Maximize(hwnd);
      return 0;
    }
    case WM_PAINT:{PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);RECT r{};GetClientRect(hwnd,&r);
      int w=std::max(1,static_cast<int>(r.right)),h=std::max(1,static_cast<int>(r.bottom));
      const int panel=(int)GetWindowLongPtr(hwnd,GWLP_USERDATA);
      if(panel<0||panel>=2){EndPaint(hwnd,&ps);return 0;}
      const bool fullRegion=ps.rcPaint.left==0&&ps.rcPaint.top==0&&ps.rcPaint.right>=w&&ps.rcPaint.bottom>=h;
      const bool menu=g_routeMenu.open&&g_routeMenu.panel==panel;
      const bool notice=!g_routeNotice.empty()&&(LONG)(g_routeNoticeUntil-GetTickCount())>0;
      bool want=gpuRequested()&&!g_gpuFailed[panel]&&!menu&&!notice;
      const bool resized=g_frameW[panel]!=w||g_frameH[panel]!=h;
      if(resized)releaseFrameBuffer(panel);
      if(want&&!g_gpu[panel].prepare(hwnd,w,h)){failGPU(panel);want=false;}
      const bool changed=want!=g_gpuActive[panel];
      if(changed){
        if(want){
          if(g_frameDCs[panel]){if(g_frameOld[panel])SelectObject(g_frameDCs[panel],g_frameOld[panel]);DeleteDC(g_frameDCs[panel]);g_frameDCs[panel]=nullptr;g_frameOld[panel]=nullptr;}
          if(g_frameBuffers[panel]){DeleteObject(g_frameBuffers[panel]);g_frameBuffers[panel]=nullptr;}
        }else g_gpu[panel].reset();
      }
      g_gpuActive[panel]=want;g_frameW[panel]=w;g_frameH[panel]=h;
      const bool fast=!changed&&!resized&&g_livePaintPending[panel]&&!fullRegion&&g_lastFullPaint[panel]!=0&&!menu;
      g_livePaintPending[panel]=false;
      auto stamp=[&](){
        g_lastFullPaint[panel]=g_lastControlPaint[panel]=GetTickCount();
        auto& refresh=g_panelRefresh[panel];refresh.project=wheelProject();
        refresh.change=apiProjectChangeCount?apiProjectChangeCount(refresh.project):-1;
        refresh.play=apiPlayState?apiPlayState():0;refresh.lastProbe=g_lastFullPaint[panel];refresh.changed=false;
      };
      if(want){
        if(changed||resized||(!fast&&(g_perfDisplay||!g_lastFullPaint[panel]))){
          GPUPaintScope scope(panel,true);paintPanel(nullptr,hwnd,panel);stamp();
        }
        bool presented=false;
        {PerfScope perf(PerfBlit);presented=g_gpu[panel].setRamp(meterRamp(),g_rackTintRevision,meterDimRamp())&&
          g_gpu[panel].present([&](NuageGPU::Renderer& out){gpuPanelMeters(out,panel);});}
        if(presented){EndPaint(hwnd,&ps);return 0;}
        failGPU(panel);InvalidateRect(hwnd,nullptr,FALSE);
      }
      bool created=false;
      if(!g_frameDCs[panel]||!g_frameBuffers[panel]){
        releaseFrameBuffer(panel);g_frameDCs[panel]=CreateCompatibleDC(dc);g_frameBuffers[panel]=CreateCompatibleBitmap(dc,w,h);
        if(g_frameDCs[panel]&&g_frameBuffers[panel]){
          g_frameOld[panel]=SelectObject(g_frameDCs[panel],g_frameBuffers[panel]);
          if(g_frameOld[panel]&&g_frameOld[panel]!=HGDI_ERROR){g_frameW[panel]=w;g_frameH[panel]=h;created=true;}
          else{g_frameOld[panel]=nullptr;releaseFrameBuffer(panel);}
        }
      }
      if(g_frameDCs[panel]&&g_frameBuffers[panel]&&g_frameOld[panel]){
        if(created||changed||!fast||!g_lastFullPaint[panel]){paintPanel(g_frameDCs[panel],hwnd,panel);stamp();}
        const RECT& dirty=ps.rcPaint;PerfScope perf(PerfBlit);
        BitBlt(dc,dirty.left,dirty.top,dirty.right-dirty.left,dirty.bottom-dirty.top,g_frameDCs[panel],dirty.left,dirty.top,SRCCOPY);
      }else{paintPanel(dc,hwnd,panel);stamp();}
      EndPaint(hwnd,&ps);return 0;}
    case WM_KEYDOWN:{
      // Only explicit navigation inside this panel's open routing menu
      // belongs to the display. All ordinary keys go to REAPER's main
      // accelerator table through the registered host keyboard hook.
      const int panel=(int)GetWindowLongPtr(hwnd,GWLP_USERDATA);
      if(g_routeMenu.open&&g_routeMenu.panel==panel&&
         !(GetKeyState(VK_CONTROL)&0x8000)&&!(GetKeyState(VK_SHIFT)&0x8000)&&!(GetKeyState(VK_MENU)&0x8000)){
        if(wp==VK_ESCAPE){closeRouteMenu();return 0;}
        if(wp==VK_RETURN){confirmRouteMenu();return 0;}
        if(wp==VK_UP||wp==VK_DOWN){moveRouteMenu(wp==VK_UP?-1:1);return 0;}
      }
      return 0;}
    case WM_KEYUP:case WM_SYSKEYDOWN:case WM_SYSKEYUP:
    case WM_CHAR:case WM_SYSCHAR:return 0;
    case WM_CLOSE:finishMixerSplit(hwnd);if(g_eqDrag.hwnd==hwnd)finishEQDrag();closeRouteMenu();ShowWindow(hwnd,SW_HIDE);return 0;
    case WM_DESTROY:finishMixerSplit(hwnd);KillTimer(hwnd,1);releaseFrameBuffer((int)GetWindowLongPtr(hwnd,GWLP_USERDATA));return 0;
  }
  return DefWindowProc(hwnd,msg,wp,lp);
}
// Persist the two independent ILP2 displays in their own INI file.
// WINDOWPLACEMENT stores the normal (unmaximized) bounds as well as the
// maximized state, so maximizing does not overwrite the preferred size.
static std::string windowSettingsPath(){
  char path[MAX_PATH]{};
  GetModuleFileNameA(g_dll,path,MAX_PATH);
  const std::string file(path);
  const size_t slash=file.find_last_of("\\\\/");
  return (slash==std::string::npos?std::string():file.substr(0,slash+1))+
         "ReaNuage_Windows.ini";
}
static void saveWindowPositions(){
  const std::string ini=windowSettingsPath();
  for(int i=0;i<2;++i){
    HWND hwnd=g_windows[i];
    if(!hwnd||!IsWindow(hwnd))continue;
    WINDOWPLACEMENT wp{};wp.length=sizeof(wp);
    if(!GetWindowPlacement(hwnd,&wp))continue;
    const RECT& r=wp.rcNormalPosition;
    const std::string section="Window"+std::to_string(i+1);
    auto setInt=[&](const char* key,int value){
      const std::string v=std::to_string(value);
      WritePrivateProfileStringA(section.c_str(),key,v.c_str(),ini.c_str());
    };
    setInt("Left",r.left);setInt("Top",r.top);
    setInt("Right",r.right);setInt("Bottom",r.bottom);
    setInt("Maximized",IsZoomed(hwnd)?1:0);
  }
}
static bool restoreWindowPosition(HWND hwnd,int index){
  const std::string ini=windowSettingsPath();
  const std::string section="Window"+std::to_string(index+1);
  const int missing=0x7fffffff;
  const int l=GetPrivateProfileIntA(section.c_str(),"Left",missing,ini.c_str());
  const int t=GetPrivateProfileIntA(section.c_str(),"Top",missing,ini.c_str());
  const int r=GetPrivateProfileIntA(section.c_str(),"Right",missing,ini.c_str());
  const int b=GetPrivateProfileIntA(section.c_str(),"Bottom",missing,ini.c_str());
  if(l==missing||t==missing||r==missing||b==missing||
     r-l<440||b-t<260||r-l>16000||b-t>16000)return false;
  RECT saved{l,t,r,b};
  // If a monitor was disconnected, fall back to the default layout rather
  // than reopening a window somewhere off-screen.
  if(!MonitorFromRect(&saved,MONITOR_DEFAULTTONULL))return false;
  WINDOWPLACEMENT wp{};wp.length=sizeof(wp);
  if(!GetWindowPlacement(hwnd,&wp))return false;
  wp.flags=0;
  wp.rcNormalPosition=saved;
  wp.showCmd=GetPrivateProfileIntA(section.c_str(),"Maximized",0,ini.c_str())
              ?SW_SHOWMAXIMIZED:SW_SHOWNORMAL;
  return SetWindowPlacement(hwnd,&wp)!=FALSE;
}
static bool ensureWindows(){
  static bool registered=false;
  if(!registered){WNDCLASSA wc{};wc.lpfnWndProc=winProc;wc.hInstance=g_dll;
    wc.lpszClassName="ReaNuageWindowV01";wc.style=CS_DBLCLKS;wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    wc.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH);
    if(!RegisterClassA(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return false;
    registered=true;
  }
  for(int i=0;i<2;i++){
    if(g_windows[i])continue;
    // Borderless yet movable, resizable, and maximizable via Windows styles.
    g_windows[i]=CreateWindowExA(0,"ReaNuageWindowV01",
      i==0?"ReaNuage - 1-8":"ReaNuage - 9-16",
      WS_POPUP|WS_THICKFRAME|WS_MAXIMIZEBOX,
      80+i*32,50+i*32,1366,768,
      nullptr,nullptr,g_dll,nullptr);
    if(!g_windows[i])return false;
    SetWindowLongPtr(g_windows[i],GWLP_USERDATA,i);
    restoreWindowPosition(g_windows[i],i);
  }
  return true;
}

// NUAGE Master MFD: 800x480 logical canvas, independently rendered.
// Original APS.SRF resources were used as layout reference only.
#include "control_room_remote.h"

// Native click management uses a named track and its existing post-fader sends.
// No insert, send, track, metronome, or audio state is created on discovery.
namespace CRClick {
static MediaTrack* track(bool force=false){
 auto* p=wheelProject();
 if(!p||!apiCountTracks||!apiGetTrack||!apiValidatePtr2||!apiGetTrackName)return nullptr;
 static ReaProject* previous=nullptr;static int lastChange=-1;static MediaTrack* found=nullptr;
 const int change=apiProjectChangeCount?apiProjectChangeCount(p):-1;
 if(force||p!=previous||change<0||change!=lastChange||(found&&!apiValidatePtr2(p,found,"MediaTrack*"))){
  previous=p;lastChange=change;found=nullptr;
  for(int i=0,n=apiCountTracks(p);i<n;++i){
   auto* t=apiGetTrack(p,i);if(!t||_stricmp(CRNative::name(t).c_str(),"CLICK"))continue;
   if(found){found=nullptr;break;} // Duplicate names are ambiguous.
   found=t;
  }
 }
 return found&&apiValidatePtr2(p,found,"MediaTrack*")&&!_stricmp(CRNative::name(found).c_str(),"CLICK")?found:nullptr;
}
static bool available(){
 auto* t=track();
 return t&&apiGetVal&&apiSetVal&&apiSendCount&&apiGetVal(t,"I_FOLDERDEPTH")<=0&&
   apiGetVal(t,"B_MAINSEND")<.5&&apiSendCount(t,1)==0;
}
static bool on(){auto* t=track();return available()&&CRSources::active(t);}
static bool toggle(){auto* t=track();return available()&&CRSources::setTrackMute(t,on());}
static const char* stateText(){return available()?(on()?"ON":"OFF"):track()?"Check routing":"No unique CLICK";}
struct Send {MediaTrack* source=nullptr;MediaTrack* dest=nullptr;int index=-1;
 bool valid()const{return source&&dest&&index>=0;}
};
static Send route(int d){
 Send r;
 if(d<0||d>=6||!available()||!CRSources::ready())return r;
 r.source=track();r.dest=CRSources::destination(d);if(!r.source||!r.dest)return {};
 for(int j=0,n=apiSendCount(r.source,0);j<n;++j){
  if(static_cast<MediaTrack*>(apiGetSetSendInfo(r.source,0,j,"P_DESTTRACK",nullptr))!=r.dest)continue;
  // Require a unique audio send, and post-fader so the global level works.
  if(r.index>=0||apiSendValue(r.source,0,j,"I_SRCCHAN")<0||apiSendValue(r.source,0,j,"I_DSTCHAN")<0||
     (int)apiSendValue(r.source,0,j,"I_SENDMODE")!=0)return {};
  r.index=j;
 }
 return r;
}
static bool sendOn(const Send& r){return r.valid()&&apiSendValue(r.source,0,r.index,"B_MUTE")<.5;}
static bool toggleSend(int d){
 const auto r=route(d);if(!r.valid())return false;
 const bool wasOn=sendOn(r);
 return apiSetSendValue(r.source,0,r.index,"B_MUTE",wasOn?1.:0.)&&sendOn(r)!=wasOn;
}
static std::string levelText(double v){
 if(!std::isfinite(v)||v<0.)return "--";
 if(v==0.)return "-inf dB";
 char b[48]{};snprintf(b,sizeof(b),"%.1f dB",CRLevels::db(v));return b;
}
static std::string globalLevel(){auto* t=track();return available()?levelText(apiGetVal(t,"D_VOL")):"--";}
static std::string sendLevel(const Send& r){return r.valid()?levelText(apiSendValue(r.source,0,r.index,"D_VOL")):"--";}
static bool configureLevel(int d){
 // d == -1 is the CLICK track fader; the six destinations are send gains.
 if(d< -1||d>=6||!available()||!g_host)return false;
 auto* t=track();auto* p=wheelProject();const auto guid=focusGuid(t);
 const auto r=d<0?Send{}:route(d);
 if(!p||guid.empty()||(d>=0&&!r.valid()))return false;
 const auto destGuid=d<0?std::string{}:focusGuid(r.dest);
 if(d>=0&&destGuid.empty())return false;
 auto input=(bool(*)(const char*,int,const char*,char*,int))g_host->GetFunc("GetUserInputs");if(!input)return false;
 double v=d<0?apiGetVal(t,"D_VOL"):apiSendValue(r.source,0,r.index,"D_VOL");
 if(!std::isfinite(v)||v<0.)return false;
 char b[80]{};snprintf(b,sizeof(b),"%.1f",std::clamp(CRLevels::db(v),CRLevels::minDB,CRLevels::maxDB));
 if(!input(d<0?"CLICK Track Level":"CLICK Send Level",1,"Level (dB, -80 = off)",b,sizeof(b)))return true;
 double db=0.;if(!CRLevels::readNumber(b,db)||db<CRLevels::minDB||db>CRLevels::maxDB)return false;
 if(wheelProject()!=p||!available()||focusGuid(track())!=guid)return false;
 const double next=db<=CRLevels::minDB?0.:CRLevels::amp(db);
 if(d<0)return apiSetVal(track(),"D_VOL",next);
 const auto current=route(d);
 if(!current.valid()||focusGuid(current.dest)!=destGuid)return false;
 return apiSetSendValue(current.source,0,current.index,"D_VOL",next);
}
}

namespace MasterMFD {
static HWND window=nullptr;
static int page=4,sub=0,offset=0,processingPage=0;
static bool dynAlt=false;
static bool horizontalDrag=false;static bool overviewTracks=false;
static bool moving=false;static POINT moveOrigin{};static RECT moveBounds{};
static double (*cursor)(ReaProject*)=nullptr;
static double (*playpos)(ReaProject*)=nullptr;
static void (*fmt)(double,char*,int,int)=nullptr;
 static void (*fmtLength)(double,char*,int,double,int)=nullptr;
static void (*loop)(ReaProject*,bool,bool,double*,double*,bool)=nullptr;
static void (*locate)(ReaProject*,double,bool,bool)=nullptr;
static int (*marker)(ReaProject*,int,bool*,double*,double*,const char**,int*,int*)=nullptr;
static double (*tempo)()=nullptr;
static int (*toggle)(int)=nullptr;
static void (*command)(int,int)=nullptr;
static int (*itemCount)(ReaProject*)=nullptr;
static MediaItem* (*itemAt)(ReaProject*,int)=nullptr;
static double (*itemValue)(MediaItem*,const char*)=nullptr;
static HDC buffer=nullptr;static HBITMAP bitmap=nullptr;static HGDIOBJ oldBitmap=nullptr;
static int bw=0,bh=0;
static bool meterOnlyPaint=false;static DWORD lastModelRefresh=0;
struct MasterPeakMeter {MediaTrack* track=nullptr;RECT rect{};MeterPixels pixels{};COLORREF ink=0;};
static MasterPeakMeter masterMeters[2];
static int meterPage=-1,meterSub=-1,meterModule=-1;
struct Cell {int x,y,w,h;std::string name,value;int action;bool on;COLORREF color;};
static std::vector<Cell> cells;
static std::string fingerprint;
static const char* pages[]={"CHANNEL","TRACK LIST","AUTOMATION","CTRL ROOM","TRANSPORT","EDIT","USER","CUES","MON SOURCE","COMM","FADER"};
// Dedicated action range for the virtual Nuage Fader controls.
static constexpr int FaderBase=2000;
static constexpr int AutomationBase=3000;
static bool upperPages=false;
 // Use REAPER's project-local Track View screensets, not private bank bookmarks.
 static int trackViewActions[2][8]{};
 static bool trackViewsResolved=false;
 static int trackViewAction(int slot,bool save){
  if(slot<0||slot>=8||!apiTransportSection||!apiTransportEnumAction)return 0;
  if(!trackViewsResolved){
   auto* sec=apiTransportSection(0);if(!sec)return 0;
   for(int i=0;i<100000;++i){
    const char* n=nullptr;int id=apiTransportEnumAction(sec,i,&n);if(id<=0)break;if(!n)continue;
    for(int j=0;j<8;++j)for(int mode=0;mode<2;++mode){
     std::string expected=std::string("Screenset: ")+(mode?"Save":"Load")+" track view #0"+std::to_string(j+1);
     if(expected==n)trackViewActions[mode][j]=id;
    }
   }
   trackViewsResolved=true;
  }
  return trackViewActions[save?1:0][slot];
 }
static bool faderAction(int a){return a>=FaderBase&&a<FaderBase+100;}

static std::string time(double pos,int mode=0){char b[96]{};if(fmt)fmt(pos,b,sizeof(b),mode);else std::snprintf(b,sizeof(b),"%.3f",pos);return b;}
 // Read the transport override (not the ruler override) on each model
 // refresh. -1 delegates to REAPER's current ruler/project time unit.
 static int transportTimeMode(){
   using GetOff=int(*)(const char*,int*);using GetAddr=void*(*)(ReaProject*,int);
   static auto getOff=(GetOff)g_host->GetFunc("projectconfig_var_getoffs");
   static auto getAddr=(GetAddr)g_host->GetFunc("projectconfig_var_addr");
   auto read=[&](const char* key,int fallback){
     if(getOff&&getAddr){int size=0,offset=getOff(key,&size);if(offset>0&&size==sizeof(int)){
       if(const void* ptr=getAddr(nullptr,offset)){int value=0;std::memcpy(&value,ptr,sizeof(value));return value;}
     }}
     return readMixerInt(key,fallback);
   };
   const int mode=read("projtimemode2",-1);
   return mode<0?-1:mode;
 }
 static std::string transportTime(double pos){return time(pos,transportTimeMode());}
 static std::string transportLength(double start,double end){
   char b[128]{};if(fmtLength)fmtLength(std::max(0.,end-start),b,sizeof(b),start,transportTimeMode());
   else return time(std::max(0.,end-start),0);return b;
 }
static std::string num(double v,int decimals=1){char b[48]{};std::snprintf(b,sizeof(b),"%.*f",decimals,v);return b;}
static void add(int x,int y,int w,int h,std::string n,std::string v="",int a=0,bool on=false,COLORREF col=RGB(47,119,191)){
 cells.push_back({x,y,w,h,n,v,a,on,col});
}
static void bottom(int i,const std::string& n,const std::string& v,int a=0,bool on=false,COLORREF c=RGB(47,119,191)){add(3+i*99,400,97,77,n,v,a,on,c);}
static void tab(int i,const char* name){add(9+i*112,47,108,28,name,"",200+i,sub==i);}
static MediaTrack* selected(){return channelSettingsSelection();}
static const char* trackModeName(int mode){
  static const char* names[]={"Trim / Read","Read","Touch","Write","Auto-Latch","Latch Preview"};
  return mode>=0&&mode<6?names[mode]:"Unknown";
}
static void trackModeMenu(){
  MediaTrack* tr=selected();if(!routeValid(tr)||!apiGetVal||!apiSetAutoMode)return;
  SelectionIdentity identity;identity.set(tr);
  HMENU menu=CreatePopupMenu();if(!menu)return;
  const int mode=(int)apiGetVal(tr,"I_AUTOMODE");
  for(int i=0;i<6;++i)AppendMenuA(menu,MF_STRING|(mode==i?MF_CHECKED:0),i+1,trackModeName(i));
  POINT pt{};GetCursorPos(&pt);int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,window,nullptr);DestroyMenu(menu);
  if(choice>=1&&choice<=6&&identity.get()==selected())qAuto(tr,choice-1);
}
static void card(int i,const std::string& n,const std::string& v,int a=0,bool on=false,COLORREF c=RGB(47,119,191)){
 add(12+(i%4)*195,140+(i/4)*126,190,118,n,v,a,on,c);bottom(i,n,v,a,on,c);
}

// Independent Master assignments; do not change the QCon knobset or focus owner.
enum BindKind {BNone,BFX,BSend,BVolume,BPan,BInsert,BCR,BPanInput,BPanLFE,BPanReset,BModule,BNativePan,BNativePanMode,BCRNative};
struct Binding {
 BindKind kind=BNone; MediaTrack* track=nullptr; std::string trackGuid,destGuid;
 int fx=-1,param=-1,logical=-1,steps=0,dir=1; bool pan=false,sw=false,preSwitch=false,hasFXGuid=false; GUID fxGuid{};int minChoice=0,responseRole=-1;
};
static std::map<int,Binding> bindings;
static Binding dragBinding;static int dragAction=0,dragY=0;static double dragNorm=0.;static bool editing=false,changed=false;
static int pressedAction=0;static std::string pressedTrack;
static constexpr int TrackGridSize=32;
static std::array<std::string,TrackGridSize> gridGUIDs{};
static std::string pressedGridGUID;
static constexpr int MarkerBankSize=12;
static bool gridAction(int a){return a>=300&&a<300+TrackGridSize;}
static Binding base(MediaTrack* tr,BindKind kind){Binding b;b.kind=kind;b.track=tr;b.trackGuid=focusGuid(tr);return b;}
static Binding nativePanBind(MediaTrack* tr,NativePanControl c,bool reset=false){
 if(!nativePanWritable(tr,c))return {};
 Binding b=base(tr,BNativePan);b.logical=(int)c;b.sw=reset;return b;
}
static Binding fxBind(MediaTrack* tr,int fx,int p,int steps=0,int dir=1,bool sw=false){
 Binding b=base(tr,BFX);b.fx=fx;b.param=p;b.steps=steps;b.dir=dir;b.sw=sw;
 if(fx<0||p<0||!apiFXNumParams||(p>=apiFXNumParams(tr,fx)&&!(surfaceReaEQ(tr,fx)&&reaVirtual(p)))||!apiFXGUID||!apiFXSetNormalized||!apiFXNormalized)return {};
 if(const GUID* g=apiFXGUID(tr,fx)){b.fxGuid=*g;b.hasFXGuid=true;}else return {};
 return b;
}
static Binding sendBind(MediaTrack* tr,int logical,bool pan,bool sw=false){
 int send=nuageRouteSend(tr,logical);if(!auxSendValid(tr,send)||!apiSetSendValue)return {};
 MediaTrack* d=nuageSendDest(tr,send);if(!routeValid(d))return {};
 Binding b=base(tr,BSend);b.logical=logical;b.pan=pan;b.sw=sw;b.destGuid=focusGuid(d);return b;
}
static Binding moduleBind(MediaTrack* tr,int role){Binding b=base(tr,BModule);b.fx=stripModuleFX(tr,role);b.logical=role;b.sw=true;if(b.fx<0||!apiFXGUID)return {};if(auto g=apiFXGUID(tr,b.fx)){b.fxGuid=*g;b.hasFXGuid=true;return b;}return {};}
static Binding insertBind(MediaTrack* tr,int slot,bool sw){
 int fx=insertFX(tr,slot);if(fx<0||!apiFXGUID)return {};
 Binding b=base(tr,BInsert);b.fx=fx;b.logical=slot;b.sw=sw;
 if(const GUID* g=apiFXGUID(tr,fx)){b.fxGuid=*g;b.hasFXGuid=true;}else return {};
 return b;
}
static bool valid(const Binding& b){
 if(b.kind==BPanInput||b.kind==BPanLFE||b.kind==BPanReset){
  if(!routeValid(b.track)||selected()!=b.track||focusGuid(b.track)!=b.trackGuid||!apiFXGUID||!b.hasFXGuid||surroundPanFX(b.track)!=b.fx)return false;
  const GUID* id=apiFXGUID(b.track,b.fx);return id&&!std::memcmp(id,&b.fxGuid,sizeof(GUID));
 }
  if(b.kind==BCRNative)return CRLevels::ready()&&b.logical>=0&&b.logical<6&&b.track&&CRLevels::track(b.logical)==b.track&&!b.trackGuid.empty()&&focusGuid(b.track)==b.trackGuid;
  if(b.kind==BCR)return CRRemote::ready()&&b.track==CRRemote::cached.track&&b.fx==CRRemote::cached.fx&&b.hasFXGuid&&!std::memcmp(&b.fxGuid,&CRRemote::cached.guid,sizeof(GUID))&&b.param>=0&&b.param<apiFXNumParams(b.track,b.fx);
 if(b.kind==BNone||!routeValid(b.track)||selected()!=b.track||b.trackGuid.empty()||focusGuid(b.track)!=b.trackGuid)return false;
 if(b.kind==BNativePanMode)return nativePanModeAvailable(b.track);
 if(b.kind==BNativePan)return nativePanWritable(b.track,(NativePanControl)b.logical);
 if(b.kind==BFX||b.kind==BInsert||b.kind==BModule){
  if(!b.hasFXGuid||!apiFXGUID||!apiFXCount||b.fx<0)return false;
  const GUID* g=apiFXGUID(b.track,b.fx);if(!g||std::memcmp(g,&b.fxGuid,sizeof(GUID)))return false;
  if(b.kind==BFX&&(!apiFXNumParams||b.param<0||(b.param>=apiFXNumParams(b.track,b.fx)&&!(surfaceReaEQ(b.track,b.fx)&&reaVirtual(b.param)))))return false;
  if(b.kind==BInsert&&insertFX(b.track,b.logical)!=b.fx)return false;
   if(b.kind==BModule&&stripModuleFX(b.track,b.logical)!=b.fx)return false;
 }
 if(b.kind==BSend){int send=nuageRouteSend(b.track,b.logical);if(!auxSendValid(b.track,send))return false;MediaTrack* d=nuageSendDest(b.track,send);if(!routeValid(d)||b.destGuid.empty()||focusGuid(d)!=b.destGuid)return false;}
 return true;
}
static double norm(const Binding& b){
 if(b.kind==BPanInput){const int n=nuagePanInputCount(b.track,b.fx);return n<=1?0.:((n+1)/2)/64.;}
 if(b.kind==BPanLFE)return panRead(b.track,b.fx,3,1).norm;
 if(b.kind==BCRNative)return CRLevels::norm(b.logical);
 if(b.kind==BCR)return clamp01(nativeFXNormalized(b.track,b.fx,b.param));
  if(b.kind==BFX)return StripXML::displayPosition(apiFXNormalized(b.track,b.fx,b.param),stripResponse(b.track,b.fx,b.responseRole,b.param));
 if(b.kind==BSend)return sendRead(b.track,b.logical,b.pan).norm;
 if(b.kind==BVolume)return clamp01((ampDB(surfaceVolume(b.track))+90.)/102.);
 if(b.kind==BNativePan)return nativePanRead(b.track,(NativePanControl)b.logical).norm;
 if(b.kind==BPan)return clamp01((apiGetVal(b.track,"D_PAN")+1.)*.5);
 return 0.;
}
static bool active(const Binding& b){
 if(b.kind==BNativePanMode)return nativePanModeAvailable(b.track)&&nativePanState(b.track).mode==6;
 if(b.kind==BFX)return norm(b)>=.5;
 if(b.kind==BSend)return b.preSwitch?auxValue(b.track,nuageRouteSend(b.track,b.logical),"I_SENDMODE",0)!=0:auxValue(b.track,nuageRouteSend(b.track,b.logical),"B_MUTE",1)<.5;
 if(b.kind==BModule)return stripOn(b.track,b.fx,b.logical);
 if(b.kind==BInsert)return apiFXGetEnabled&&apiFXGetEnabled(b.track,b.fx);
 return false;
}
static void write(const Binding& b,double n){
 if(!valid(b))return;n=clamp01(n);
 if(b.steps>1)n=std::clamp((int)std::lround(n*(b.steps-1)),b.minChoice,b.steps-1)/(double)(b.steps-1);
 if(b.kind==BPanInput){int i=(int)std::lround(n*64);setPanConfig(b.track,b.fx,false,i==0?1:2*i);}
 else if(b.kind==BPanLFE){const double delta=n-norm(b);for(int p:panLFEParams(b.track,b.fx))apiFXSetNormalized(b.track,b.fx,p,clamp01(apiFXNormalized(b.track,b.fx,p)+delta));}
 else if(b.kind==BFX){const auto* response=stripResponse(b.track,b.fx,b.responseRole,b.param);qFXWrite(b.track,b.fx,b.param,StripXML::nativePosition(n,response),b.sw||b.steps==2,response);}
 else if(b.kind==BCRNative)CRLevels::setNorm(b.logical,n);
 else if(b.kind==BCR)apiFXSetNormalized(b.track,b.fx,b.param,n);
 else if(b.kind==BSend)sendSetNormalized(b.track,b.logical,b.pan,n);
 else if(b.kind==BVolume&&apiVolumeChange)qVolume(b.track,n<=0?0.:std::pow(10.,(-90.+102.*n)/20.),false);
 else if(b.kind==BNativePan)nativePanWrite(b.track,(NativePanControl)b.logical,n*2.-1.);
 else if(b.kind==BPan&&apiPanChange)qPan(b.track,n*2.-1.,false);
 redrawNuageRacks();
}
static void clickBinding(const Binding& b){
 if(!valid(b))return;
 if(b.kind==BNativePanMode)toggleNativePanMode(b.track);
 else if(b.kind==BNativePan&&b.sw)resetNativePan(b.track,(NativePanControl)b.logical);
 else if(b.kind==BPanReset)resetPanInputs(b.track,b.fx);
 else if(b.kind==BModule)toggleStrip(b.track,b.logical);
 else if(b.kind==BFX&&b.sw&&b.param==reaGlobal&&surfaceReaEQ(b.track,b.fx))RackBypass::toggle(b.track,RackEQ);
 else if(b.kind==BFX&&b.sw)write(b,active(b)?0.:1.);
 else if(b.kind==BSend&&b.sw){if(b.preSwitch||isShiftHeld()||(GetKeyState(VK_SHIFT)&0x8000))toggleSendPre(b.track,b.logical);else toggleRouteMute(b.track,b.logical);}
 else if(b.kind==BInsert){if(b.sw)toggleInsert(b.track,b.logical);else openInsertEditor(b.track,b.logical);}
}
static bool graphPage(){return page==0&&(sub==1||sub==2||sub==5);}
struct PanJoystickDrag {
 Binding x,y;bool active=false,absolute=false;int gx=0,gy=0,span=1,startX=0,startY=0,params=0;
 double nx=0.,ny=0.;
};
static PanJoystickDrag joystick;
static void endPanJoystick(){joystick=PanJoystickDrag{};}
static bool movePanJoystick(int x,int y){
 if(!joystick.active)return false;
 if(page!=0||sub!=5||!valid(joystick.x)||!valid(joystick.y)||apiFXNumParams(joystick.x.track,joystick.x.fx)!=joystick.params){endPanJoystick();return false;}
 const double dx=joystick.absolute?1.-(x-joystick.gx)/(double)joystick.span:joystick.nx-(x-joystick.startX)/(double)joystick.span;
 const double dy=joystick.absolute?1.-(y-joystick.gy)/(double)joystick.span:joystick.ny-(y-joystick.startY)/(double)joystick.span;
 write(joystick.x,clamp01(dx));write(joystick.y,clamp01(dy));return true;
}
static bool beginPanJoystick(int x,int y){
 if(page!=0||sub!=5)return false;
 MediaTrack* tr=selected();const int fx=surroundPanFX(tr);if(fx<0||!routeValid(tr))return false;
 for(int view=0;view<2;++view){
  const int left=17+view*334,side=188,gx=left+(323-side)/2,gy=163+(196-side)/2;
  if(x<gx||x>=gx+side||y<gy||y>=gy+side)continue;
  const bool mono=nuagePanInputCount(tr,fx)==1;
  const int px=mono?exactPanParam(tr,fx,"in 1 X"):panParameter(tr,fx,0,0);
  const int py=mono?exactPanParam(tr,fx,view?"in 1 Z":"in 1 Y"):panParameter(tr,fx,view?8:0,view?0:1);
  auto bx=fxBind(tr,fx,px),by=fxBind(tr,fx,py);
  if(bx.kind==BNone||by.kind==BNone)return false;
  joystick.x=bx;joystick.y=by;joystick.active=true;joystick.absolute=mono;
  joystick.gx=gx+5;joystick.gy=gy+5;joystick.span=side-10;joystick.startX=x;joystick.startY=y;
  joystick.nx=norm(bx);joystick.ny=norm(by);joystick.params=apiFXNumParams(tr,fx);
  movePanJoystick(x,y);return true;
 }
 return false;
}
static void parameterCard(int i,const Param& p,const Binding& b,const Binding& sw,COLORREF c,const std::string& switchLabel="IN"){
 const int x=12+(i%4)*195,y=140+(i/4)*126;
 const bool has=b.kind!=BNone,hasSw=sw.kind!=BNone;
 if(has)bindings[600+i]=b;
 if(hasSw)bindings[620+i]=sw;
 if(graphPage()){
  // The label pane is the sole parameter editor on graph pages.
  const int bx=3+i*99;
  add(bx,400,97,hasSw?48:77,p.title,p.value,has?600+i:0,false,c);
  if(hasSw)add(bx,449,97,28,switchLabel,"",620+i,active(sw),sub==2?(switchLabel=="IN"?rgb(60,202,53):rgb(226,162,39)):c);
 }else{
  const COLORREF rackCol=sub==7?rackPreColor(i):c;
  add(x,y,190,hasSw?88:118,p.title,p.value,has?600+i:0,false,rackCol);
  if(hasSw)add(x,y+89,190,29,switchLabel,"",620+i,active(sw),rackCol);
  bottom(i,p.title,p.value,has?600+i:hasSw?620+i:0,false,c);
 }
}

// Independent dropdown state; the QCon rack's g_routeMenu is not reused.
// Mutations go through the shared, slot-aware routing / FX helpers.
static constexpr int OutputPicker=900,SendPicker=920,CuePicker=940,InsertPicker=960;
enum class PickerKind{None,Route,Insert};
struct PickerEntry {std::string label,identifier;SelectionIdentity destination;bool cancel=false,current=false,remove=false;};
struct PickerState {
 PickerKind kind=PickerKind::None;SelectionIdentity source;
 int slot=-1,state=-1,first=0,x=0,y=0,w=0;
 bool replacing=false;GUID oldFX{};std::string oldDest,query;
 std::vector<PickerEntry> options;std::vector<int> shown;
};
static PickerState picker;
static constexpr int PickerRows=10,PickerRowHeight=28,PickerHeight=348;
static bool pickerOpen(){return picker.kind!=PickerKind::None;}
static bool pickerAction(int a){return (a>=OutputPicker&&a<OutputPicker+8)||(a>=SendPicker&&a<SendPicker+8)||(a>=CuePicker&&a<CuePicker+4)||(a>=InsertPicker&&a<InsertPicker+16);}
static void closePicker(){picker=PickerState{};if(window)InvalidateRect(window,nullptr,FALSE);}
static bool protectedFX(MediaTrack* tr,int fx){return insertProtected(tr,fx);}
static std::string pickerRouteGUID(MediaTrack* tr,int slot){
 MediaTrack* dest=nuageSendDest(tr,nuageRouteSend(tr,slot));return routeValid(dest)?focusGuid(dest):std::string{};
}
static bool pickerValid(){
 if(!pickerOpen())return false;
 MediaTrack* tr=picker.source.get();
 if(!tr||selected()!=tr||page!=0||picker.source.guid.empty())return false;
 if(apiProjectChangeCount&&apiProjectChangeCount(nullptr)!=picker.state)return false;
 if(picker.kind==PickerKind::Route)return pickerRouteGUID(tr,picker.slot)==picker.oldDest;
 int fx=insertFX(tr,picker.slot);
 if(!picker.replacing)return fx<0;
 if(fx<0||protectedFX(tr,fx)||!apiFXGUID)return false;
 const GUID* id=apiFXGUID(tr,fx);return id&&std::memcmp(id,&picker.oldFX,sizeof(GUID))==0;
}
static void filterPicker(bool showCurrent=false){
 picker.shown.clear();const std::string search=lowerParam(picker.query);
 for(int i=0;i<(int)picker.options.size();++i){
  const auto& e=picker.options[i];
  if(e.cancel||e.remove||search.empty()||lowerParam(e.label).find(search)!=std::string::npos)picker.shown.push_back(i);
 }
 picker.first=0;
 if(showCurrent)for(int i=0;i<(int)picker.shown.size();++i)if(picker.options[picker.shown[i]].current){picker.first=std::max(0,i-PickerRows/2);break;}
 picker.first=std::min(picker.first,std::max(0,(int)picker.shown.size()-PickerRows));
 if(window)InvalidateRect(window,nullptr,FALSE);
}
static void openPicker(int action,const Cell& anchor){
 closePicker();
 MediaTrack* tr=selected();if(!routeValid(tr)||focusGuid(tr).empty()||!pickerAction(action))return;
 PickerState next;next.source.set(tr);next.state=apiProjectChangeCount?apiProjectChangeCount(nullptr):-1;
 next.w=action>=InsertPicker?540:390;
 next.x=std::clamp(anchor.x,5,795-next.w);
 next.y=std::clamp(anchor.y+anchor.h,38,396-PickerHeight);
 if(action>=InsertPicker){
  next.kind=PickerKind::Insert;next.slot=action-InsertPicker;
  const int fx=insertFX(tr,next.slot);next.replacing=fx>=0;
  if(protectedFX(tr,fx)){routeNotice("Managed Channel Pre / EQ / Strip / Surround Panner is protected");return;}
  if(!apiEnumFX||!apiFXAdd||!apiFXDelete||(next.replacing&&!apiFXGUID)){routeNotice("Plug-in browser unavailable");return;}
  if(next.replacing){const GUID* id=apiFXGUID(tr,fx);if(!id)return;next.oldFX=*id;}
  // Keep the managed surround panner last; an insertion after it would
  // alter signal order. Earlier indexed slots remain available.
  const int pan=surroundPanFX(tr);
  if(!next.replacing&&pan>=0&&insertSlot(tr,pan)<next.slot){routeNotice("Insert must precede the surround panner");return;}
  next.options.push_back({next.replacing?"Keep "+insertName(tr,fx):"Cancel","",{},true,next.replacing});
   next.options.push_back({"No Effect","",{},false,!next.replacing,true});
  for(int i=0;i<16384;++i){
   const char* name=nullptr;const char* ident=nullptr;if(!apiEnumFX(i,&name,&ident))break;
   if(name&&*name)next.options.push_back({name,name,{},false,false});
  }
  std::stable_sort(next.options.begin()+2,next.options.end(),[](const PickerEntry& a,const PickerEntry& b){return lowerParam(a.label)<lowerParam(b.label);});
 }else{
  if(isSurfaceMaster(tr))return;
  next.kind=PickerKind::Route;
  next.slot=action>=CuePicker?8+action-CuePicker:action>=SendPicker?action-SendPicker:8+action-OutputPicker;
  next.oldDest=pickerRouteGUID(tr,next.slot);
  next.options.push_back({"No Bus","",{},false,next.oldDest.empty()});
  const int count=apiCountTracks?apiCountTracks(nullptr):0;
  for(int i=0;i<count;++i){
   MediaTrack* t=apiGetTrack?apiGetTrack(nullptr,i):nullptr;if(!routeValid(t)||t==tr)continue;
   const bool current=focusGuid(t)==next.oldDest;
   if(!current&&routeWouldLoop(tr,t))continue;
   PickerEntry e;e.label=std::to_string(i+1)+"  "+trackName(t,i);e.destination.set(t);e.current=current;
   if(!e.destination.guid.empty())next.options.push_back(std::move(e));
  }
 }
 picker=std::move(next);filterPicker(true);
}
static void pickerScroll(int delta){
 if(!pickerOpen())return;
 picker.first=std::clamp(picker.first+delta,0,std::max(0,(int)picker.shown.size()-PickerRows));
 if(window)InvalidateRect(window,nullptr,FALSE);
}
static void choosePicker(int row){
 if(!pickerValid()){closePicker();routeNotice("Selection or project changed; reopen menu");return;}
 const int i=picker.first+row;if(i<0||i>=(int)picker.shown.size())return;
 const PickerEntry e=picker.options[picker.shown[i]];
 MediaTrack* tr=picker.source.get();const int slot=picker.slot;const auto kind=picker.kind;const bool replacing=picker.replacing;
 closePicker();
 if(e.cancel||!routeValid(tr))return;
 if(kind==PickerKind::Insert){
  if(protectedFX(tr,insertFX(tr,slot)))return;
  if(e.remove)removeInsert(tr,slot);
   else if(replacing)replaceInsert(tr,slot,e.identifier);else addInsert(tr,slot,e.identifier);
 }else{
  MediaTrack* dest=e.destination.get();if(!e.destination.guid.empty()&&!dest){routeNotice("Destination no longer available");return;}
  if(dest&&routeWouldLoop(tr,dest)&&pickerRouteGUID(tr,slot)!=focusGuid(dest)){routeNotice("Feedback route blocked");return;}
  if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(nullptr);
  setRouteDestination(tr,slot,dest);
  if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(nullptr,"ReaNuage routing",-1);
 }
 redrawNuageRacks();
}
static void paintPicker(HDC dc){
 if(!pickerOpen())return;
 const int x=picker.x,y=picker.y,w=picker.w;
 rect(dc,x-2,y-2,w+4,PickerHeight+4,rgb(8,8,8));
 rect(dc,x,y,w,PickerHeight,rgb(52,57,63));
 const std::string title=picker.kind==PickerKind::Insert?"INSERT "+std::to_string(picker.slot+1)+"  /  Select plug-in":"Select destination";
 label(dc,title,x+7,y,w-70,29,15,rgb(230,230,230),false,true);
 rect(dc,x+w-58,y+3,54,25,rgb(83,88,92));label(dc,"CLOSE",x+w-58,y+3,54,25,11,rgb(235,235,235),true,true);
 rect(dc,x+4,y+31,w-8,28,rgb(17,19,21));
 label(dc,picker.query.empty()?"Type to filter":picker.query,x+9,y+31,w-18,28,13,rgb(200,205,209));
 for(int row=0;row<PickerRows;++row){
  const int idx=picker.first+row,yy=y+60+row*PickerRowHeight;
  if(idx>=(int)picker.shown.size())break;
  const auto& e=picker.options[picker.shown[idx]];
  rect(dc,x+4,yy,w-40,PickerRowHeight-2,e.current?rgb(50,112,119):rgb(27,31,34));
  label(dc,(e.current?"* ":"")+e.label,x+10,yy,w-52,PickerRowHeight-2,13,rgb(229,229,229),false,e.current);
 }
 // Paging controls are always visible and large enough to tap.
 rect(dc,x+w-34,y+60,30,74,rgb(85,90,93));label(dc,"UP",x+w-34,y+60,30,74,11,rgb(235,235,235),true,true);
 rect(dc,x+w-34,y+266,30,74,rgb(85,90,93));label(dc,"DN",x+w-34,y+266,30,74,11,rgb(235,235,235),true,true);
 rect(dc,x+w-34,y+138,30,124,rgb(26,30,32));
 if(picker.shown.size()>PickerRows){int bh=std::max(8,(int)(124*PickerRows/picker.shown.size()));int pos=(124-bh)*picker.first/std::max(1,(int)picker.shown.size()-PickerRows);rect(dc,x+w-31,y+138+pos,24,bh,rgb(130,134,137));}
}
static void touchPicker(int x,int y){
 if(!pickerValid()){closePicker();return;}
 const int dx=x-picker.x,dy=y-picker.y;
 if(dx<0||dx>=picker.w||dy<0||dy>=PickerHeight||(dy<29&&dx>=picker.w-58)){closePicker();return;}
 if(dy>=60&&dx>=picker.w-34){if(dy<138)pickerScroll(-PickerRows);else if(dy>=266)pickerScroll(PickerRows);else {int n=std::max(0,(int)picker.shown.size()-PickerRows);picker.first=std::clamp((dy-138)*n/124,0,n);InvalidateRect(window,nullptr,FALSE);}return;}
 if(dy>=60&&dy<60+PickerRows*PickerRowHeight)choosePicker((dy-60)/PickerRowHeight);
}
static void clickModel(){
   const bool ready=CRClick::available();
   add(8,79,784,35,"CLICK track",ready?"Existing track and post-fader sends":CRClick::track()?"Disable parent send and direct hardware outputs":"Add one track named CLICK and insert a Click Source");
   add(8,119,258,62,"CLICK",CRClick::stateText(),ready?33:0,CRClick::on(),rgb(47,119,191));
   add(270,119,258,62,"Global Level",CRClick::globalLevel(),ready?2140:0,false,rgb(105,150,76));
   add(532,119,260,62,"Native metronome",toggle&&toggle(40364)>0?"Enabled - disable in REAPER":"Independent of CLICK");
   const char* titles[]={"MAIN","PHONES","STUDIO 1","STUDIO 2","STUDIO 3","STUDIO 4"};
   for(int i=0;i<6;++i){
    const auto send=CRClick::route(i);const int x=8+i*131;
    add(x,196,127,33,titles[i]);
    add(x,233,127,68,"CLICK",send.valid()?(CRClick::sendOn(send)?"ON":"OFF"):"No unique send",send.valid()?2141+i:0,CRClick::sendOn(send),rgb(47,119,191));
    add(x,305,127,67,"Send Level",CRClick::sendLevel(send),send.valid()?2151+i:0,false,rgb(105,150,76));
    bottom(i+1,titles[i],CRClick::sendLevel(send),send.valid()?2151+i:0,false,rgb(105,150,76));
   }
   bottom(0,"CLICK Level",CRClick::globalLevel(),ready?2140:0,false,rgb(105,150,76));
   bottom(7,"CLICK",CRClick::stateText(),ready?33:0,CRClick::on());
}
#include "control_room_mfd.h"
static void refresh(bool force);
#include "soft_keys_mfd.h"
static void model(){
 RenderCacheScope cache;
 bindings.clear();
 cells.clear();
 for(int i=0;i<11;++i)add(3+i*66,3,64,30,pages[i],"",100+i,page==i);
 add(731,3,32,30,"MOVE","",90);add(765,3,32,30,IsZoomed(window)?"REST":"MAX","",91);
 MediaTrack* tr=selected();
 const int state=apiPlayState?apiPlayState():0;
 const double cur=cursor?cursor(nullptr):0.;
 double l=0.,rr=0.;if(loop)loop(nullptr,false,true,&l,&rr,false);
 if(page==4){
  add(8,40,305,28,"Transport");add(316,40,116,28,"MAIN","",200,sub==0);add(435,40,116,28,"MARKER","",201,sub==1);add(554,40,116,28,"CLICK","",202,sub==2);add(673,40,119,28,"OVER VIEW","",203,sub==3);
  if(sub==0){
   add(20,137,52,31,"L","",31);add(74,137,166,31,"",transportTime(l));add(248,137,52,31,"R","",32);add(302,137,166,31,"",transportTime(rr));
   auto extraButton=[&](int x,int y,int w,int h,const char* name,int extra){add(x,y,w,h,name,extraTransportAvailable(extra)?"":"Unavailable",extraTransportAvailable(extra)?2100+extra:0,extraTransportOn(extra));};
   extraButton(20,171,108,32,"PRE ROLL",ExtraPre);extraButton(132,171,108,32,"PUNCH IN",ExtraPunchIn);extraButton(248,171,108,32,"POST ROLL",ExtraPost);extraButton(360,171,108,32,"PUNCH OUT",ExtraPunchOut);
   add(575,94,68,34,"CLICK","",CRClick::available()?33:0,CRClick::on());add(645,94,134,34,"",CRClick::stateText(),202);add(575,130,68,34,"TEMPO");add(645,130,134,34,"",tempo?num(tempo(),3)+" BPM":"--");extraButton(575,166,204,34,"SYNC",ExtraSync);
   add(20,211,759,112,"",transportTime((state&1)&&playpos?playpos(nullptr):cur));
   const char* n[]={"|<",">|","<<",">>","CYCLE","STOP","PLAY","REC"};int ids[]={31,32,5,6,4,1,2,3};
   bool on[]={false,false,g_seekDirection<0,g_seekDirection>0,apiRepeat&&apiRepeat(-1),(state&1)==0&&!g_seekDirection,(state&1)!=0,(state&4)!=0};
   for(int i=0;i<8;++i)add(20+i*95,325,94,52,n[i],"",ids[i],on[i],i==7?rgb(158,44,40):rgb(47,119,191));
   bottom(0,"Left Locator",transportTime(l),31);bottom(1,"Right Locator",transportTime(rr),32);bottom(2,"Pre-roll",extraTransportAvailable(ExtraPre)?(extraTransportOn(ExtraPre)?"ON":"OFF"):"Unavailable",extraTransportAvailable(ExtraPre)?2100+ExtraPre:0,extraTransportOn(ExtraPre));bottom(3,"Post-roll",extraTransportAvailable(ExtraPost)?(extraTransportOn(ExtraPost)?"ON":"OFF"):"Unavailable",extraTransportAvailable(ExtraPost)?2100+ExtraPost:0,extraTransportOn(ExtraPost));bottom(4,"Tempo",tempo?num(tempo()):"--");bottom(5,"Click",CRClick::stateText(),CRClick::available()?33:0,CRClick::on());bottom(6,"Position",transportTime((state&1)&&playpos?playpos(nullptr):cur));bottom(7,"Cycle",apiRepeat&&apiRepeat(-1)?"ON":"OFF",4,apiRepeat&&apiRepeat(-1));
  }else if(sub==1){
   add(12,76,240,28,"Marker Track");add(256,76,160,28,"All Markers");add(420,76,180,28,"Position");
   add(604,76,90,28,"<","",offset>0?21:0);add(698,76,90,28,">","",22);
   for(int i=0;i<MarkerBankSize&&marker;++i){
    bool rg=false;double pos=0,e=0;const char* name=nullptr;int id=0,c=0;
    if(!marker(nullptr,offset+i,&rg,&pos,&e,&name,&id,&c))break;
    const int x=8+(i%4)*198,y=145+(i/4)*82;
    add(x,y,194,78,std::string(rg?"R ":"M ")+std::to_string(id)+"  "+(name?name:""),transportTime(pos)+(rg?" - "+transportTime(e):""),400+i,false,rgb(72,152,161));
   }
   bottom(0,"Previous","Page",21);bottom(1,"Next","Page",22);bottom(7,"Locate","Touch marker");
  }else if(sub==2){
   clickModel();
  }else if(sub==3){
   add(12,90,776,94,"Edit Cursor",transportTime(cur));add(12,190,380,90,"Left Locator",transportTime(l),31);
   add(398,190,390,90,"Right Locator",transportTime(rr),32);add(12,288,776,96,"Loop Length",transportLength(l,rr));
  }else add(12,90,776,300,"ADR","Not yet implemented");
 }else if(page==0){
  const char* tabs[]={"MAIN","EQ","DYN","AUX 1-8","AUX 9-12","PAN","INSERT","PRE"};
  add(5,39,163,32,tr?trackName(tr,0):"No channel",tr&&apiGetVal?std::to_string((int)apiGetVal(tr,"IP_TRACKNUMBER")):"",0,false,tr?channelTextColor(tr):rgb(55,55,55));
  for(int i=0;i<8;++i)add(171+i*78,39,76,32,tabs[i],"",200+i,sub==i);
  add(5,75,62,32,"REAPER","",tr?43:0,g_channelSettings);
  if(tr&&(sub==1||sub==2||sub==5)){
   int fx=sub==5?surroundPanFX(tr):sub==1?channelEQFX(tr):stripModuleFX(tr,std::clamp(processingPage,0,4));
   int param=sub==1?preParam(tr,fx,"EQ Enabled"):sub==2?preParam(tr,fx,stripSpecs[std::clamp(processingPage,0,4)].enabled):exactPanParam(tr,fx,"pan defeat");
   Binding b=sub==2&&stripModel(tr,processingPage)?moduleBind(tr,processingPage):fxBind(tr,fx,param,2,1,true);
   if(b.kind!=BNone){bindings[690]=b;add(684,75,56,32,"BYP","",690,sub==5?active(b):!active(b));}
   if(sub==2)add(743,75,52,32,"TYPE","",29100);else add(743,75,52,32,"Preset");
  }
  if(sub==1){add(74,75,140,32,"GAIN / FREQ","",240,processingPage==0);add(217,75,140,32,"TYPE / Q","",241,processingPage==1);}
  if(sub==2){
    add(644,75,38,32,"ALT","",245,dynAlt||isAltHeld());
    if(tr){int j=0;for(int m:stripOrder(tr)){if(m==5)continue;add(10+j*157,113,151,23,stripTitle(tr,m),"",240+m,processingPage==m,rackStripColor(m));++j;}}
   }
  if(sub==3||sub==5||sub==6){int count=sub==5?3:2;for(int i=0;i<count;++i)add(74+i*153,75,149,32,sub==3?(i==0?"LEVEL":"PAN"):sub==6?(i==0?"INSERT 1-8":"INSERT 9-16"):"Page "+std::to_string(i+1),"",240+i,processingPage==i);}
  if(tr&&sub==0){
   const int fx=channelPreFX(tr);
   add(8,111,302,30,"IN");add(314,111,480,30,"OUT");
   add(8,151,302,30,"IN: "+nuageInputRoute(tr),"",0,false,rackTint(TintInput));
    add(8,185,302,28,std::string("Automation: ")+trackModeName(apiGetVal?(int)apiGetVal(tr,"I_AUTOMODE"):-1)+"    v","",apiSetAutoMode?29302:0);
   const int ids[]={0,1,4,5};
   for(int i=0;i<4;++i){
    int k=ids[i];const auto& spec=preSpecs[k];Param p=preRead(tr,fx,k);
    const int owner=preControlFX(tr,fx,k);
    Binding b=fxBind(tr,owner,preParam(tr,owner,spec.name),k==5?2:0,1,k==5);
    if(b.kind!=BNone)bindings[600+i]=b;
    const int rowY=k==1?238:k==0?271:k==4?304:337;
     if(k==5){if(b.kind!=BNone)add(248,rowY,62,28,"PHASE","",600+i,active(b),rackPreColor(k));}
     else add(8,rowY,302,29,p.title,p.value,b.kind!=BNone?600+i:0,false,rackPreColor(k));
    if(k!=5&&spec.press){Binding sw=fxBind(tr,fx,preParam(tr,fx,spec.press),2,1,true);if(sw.kind!=BNone){bindings[620+i]=sw;add(3+i*99,449,97,28,"IN","",620+i,active(sw),nuageEQColor());}}
    add(3+i*99,400,97,48,p.title,p.value,b.kind!=BNone?600+i:0,false,nuageEQColor());
   }
   for(int i=0;i<8;++i){int logical=i+8,send=nuageRouteSend(tr,logical);Binding sw=sendBind(tr,logical,false,true);
    if(sw.kind!=BNone)bindings[700+i]=sw;
    add(315,145+i*30,19,28,std::to_string(i+1));add(336,145+i*30,52,28,"ON","",sw.kind!=BNone?700+i:0,sw.kind!=BNone&&active(sw),rackTint(TintDirect));
    add(390,145+i*30,218,28,auxSendValid(tr,send)?auxDestinationName(tr,send):"No Bus","",!isSurfaceMaster(tr)?OutputPicker+i:0,false,rackTint(TintDirect));
   }
   add(635,147,67,30,"M","",41,apiGetVal(tr,"B_MUTE")>.5,rgb(155,125,35));
   add(711,147,67,30,"S","",42,apiGetVal(tr,"I_SOLO")>.5,rgb(158,45,45));
   add(635,359,67,30,"MON","",45,apiGetVal(tr,"I_RECMON")>.5);
   add(711,359,67,30,"REC","",44,apiGetVal(tr,"I_RECARM")>.5,rgb(158,45,45));
   bindings[607]=base(tr,BVolume);bottom(7,"Level",num(ampDB(surfaceVolume(tr)))+" dB",apiVolumeChange?607:0,false,rgb(175,65,55));
   bindings[606]=base(tr,BPan);bottom(6,"Pan",num(apiGetVal(tr,"D_PAN")*100,0),apiPanChange?606:0,false,rgb(170,55,55));
  }else if(tr){
   if(sub==5){
     const int pf=surroundPanFX(tr),steps=panShapeSteps(tr,pf),p=panParameter(tr,pf,8,1);
     if(steps>=2&&p>=0){
       const int cur=std::clamp((int)std::lround(apiFXNormalized(tr,pf,p)*(steps-1)),0,steps-1);
       const int perRow=std::min(8,steps),first=(cur/perRow)*perRow;
       for(int j=0;j<perRow&&first+j<steps;++j)add(17+j*83,365,80,27,panShapeLabel(tr,pf,first+j,steps),"",29010+first+j,cur==first+j,rgb(47,140,62));
       if(steps>8)add(681,365,108,27,"Next shapes","",29002);
     }else if(pf>=0)add(17,365,658,27,"Z SHAPE: native control not exposed   /   Panner API diagnostic","",29001);
     else{const bool ok=nativePanModeAvailable(tr),dual=nativePanState(tr).mode==6;add(239,351,110,34,"Stereo Combined","",ok?29303:0,dual);add(351,351,110,34,"Stereo Balance","",ok?29304:0,!dual);}
   }
   const int fx=sub==7?channelPreFX(tr):sub==1?channelEQFX(tr):sub==2?stripModuleFX(tr,std::clamp(processingPage,0,4)):channelStripFX(tr);
   for(int i=0;i<8;++i){
    Param p{"","--",0};Binding b,sw;COLORREF col=rgb(47,119,191);std::string switchLabel="IN";
    if(sub==1){
     const int band=i/2,k=i%2+2*processingPage;const char* suffix[]={"Gain","Frequency","Type","Q"};const char* n[]={"GAIN","FREQ","TYPE","Q"};
     const int param=nuageEQParam(tr,fx,band,suffix[k]);const int en=nuageEQParam(tr,fx,band,"Enabled");
     p=k<2?nuageEQRead(tr,fx,band,k==1):inlinePanParam(tr,fx,param,(std::string(nuageEQShort[band])+" "+n[k]).c_str());
     if(k==2&&param<0&&(band==1||band==2)&&fx>=0)p.value="Bell";
     b=fxBind(tr,fx,param,k==2?3:0);sw=fxBind(tr,fx,en,2,1,true);col=nuageEQColor();
    }else if(sub==2){
     int mod=std::clamp(processingPage,0,4);
     if(i==0&&stripResolved(tr).legacy<0){add(3,400,97,48,"TYPE",stripTitle(tr,mod),29100,false,stripColor());sw=moduleBind(tr,mod);if(sw.kind!=BNone){bindings[620]=sw;add(3,449,97,28,"IN","",620,active(sw),stripColor());}continue;}
     const auto d=mappedDynSpec(tr,mod,i,dynAlt||isAltHeld());if(!d.label)continue;
     p=stripModel(tr,mod)?mappedDynRead(tr,fx,mod,d):dynRead(tr,fx,d);const auto* profile=dynProfile(tr,mod,d.param);b=fxBind(tr,fx,dynParam(tr,fx,mod,d.param),profile?profile->choices:0);if(profile){b.minChoice=profile->minChoice;b.responseRole=mod;}
     sw=fxBind(tr,fx,dynParam(tr,fx,mod,d.toggle),2,1,true);
     if(d.button)switchLabel=d.button;
     col=stripColor();
    }else if(sub==3||sub==4){
     int slot=sub==3?i:i/2,logical=(sub==4?8:0)+slot;
     int send=nuageRouteSend(tr,logical);bool pan=sub==3?processingPage==1:(i%2)!=0;
     p=sendRead(tr,logical,pan);p.title="AUX "+std::to_string(logical+1)+(pan?" PAN":" LVL");
     if(auxSendValid(tr,send))p.title=std::to_string(slot+1)+" "+auxDestinationName(tr,send)+(pan?" PAN":" LVL");
     b=sendBind(tr,logical,pan);sw=sendBind(tr,logical,pan,true);switchLabel=auxValue(tr,send,"I_SENDMODE",0)==0?"ON / POST":"ON / PRE";col=sendColor(sub==4,false);
    }else if(sub==5){
     int pg=processingPage*4+i/2,layer=i%2;if(pg>=9)continue;
     const auto& spec=panSpecs[pg][layer];if(!*spec.title)continue;
     int pf=surroundPanFX(tr),k=panParameter(tr,pf,pg,layer);
     p=panRead(tr,pf,pg,layer);col=rgb(170,55,55);
     if(pf<0){
       if(focusNativePanModeSlot(pg*2+layer)){
         p=nativePanModeRead(tr);if(nativePanModeAvailable(tr)){sw=base(tr,BNativePanMode);sw.sw=true;}switchLabel="MODE";
       }else{
         const auto nc=nativePanControl(tr,pg,layer);if(nc==NativeNone)continue;
         b=nativePanBind(tr,nc);sw=nativePanBind(tr,nc,true);switchLabel="RESET";
       }
     }else{
     if(pg==1&&layer){bottom(i,p.title,p.value,apiFXSetConfig?29000:0,false,col);continue;}
     if(pg==1&&!layer&&pf>=0&&apiFXGUID&&apiFXSetConfig){
       if(const GUID* g=apiFXGUID(tr,pf)){b=base(tr,BPanInput);b.fx=pf;b.fxGuid=*g;b.hasFXGuid=true;b.steps=65;sw=b;sw.kind=BPanReset;sw.sw=true;switchLabel="RESET";}
     }else if(pg==3&&layer&&pf>=0&&apiFXGUID&&!panLFEParams(tr,pf).empty()){
       if(const GUID* g=apiFXGUID(tr,pf)){b=base(tr,BPanLFE);b.fx=pf;b.fxGuid=*g;b.hasFXGuid=true;}
     }else b=fxBind(tr,pf,k,pg==8&&layer?panShapeSteps(tr,pf):0,spec.direction);
     if(pg==0&&layer==0){sw=fxBind(tr,pf,exactPanParam(tr,pf,"pan defeat"),2,1,true);switchLabel="DEFEAT";}
     }
    }else if(sub==6){
     int slot=processingPage*8+i,ins=insertFX(tr,slot);p={std::string("INSERT ")+std::to_string(slot+1),insertName(tr,ins),0};
     b=insertBind(tr,slot,false);sw=insertBind(tr,slot,true);switchLabel="IN";
    }else if(sub==7){
     if(i<6){const auto& spec=preSpecs[i];const int owner=preControlFX(tr,fx,i);int k=preParam(tr,owner,spec.name);p=preRead(tr,fx,i);
      if(i==5){sw=fxBind(tr,fx,k,2,1,true);switchLabel="PHASE";}
      else{b=fxBind(tr,owner,k,(i==2||i==3)?5:0);if(spec.press)sw=fxBind(tr,fx,preParam(tr,fx,spec.press),2,1,true);}
     }else if(i==6){sw=fxBind(tr,fx,preParam(tr,fx,"Pre Enabled"),2,1,true);p={"PRE IN",sw.kind!=BNone?(active(sw)?"ON":"OFF"):"--",0};}
     else continue;col=rgb(47,119,191);
    }
    if(sub==3||sub==4||sub==6){
     const int rowY=115+i*34;const bool has=b.kind!=BNone,hasSw=sw.kind!=BNone;
     if(has)bindings[600+i]=b;if(hasSw)bindings[620+i]=sw;
     if(sub==6){
      add(8,rowY,28,30,"I"+std::to_string(processingPage*8+i+1));
      add(38,rowY,275,30,p.value,"",protectedFX(tr,insertFX(tr,processingPage*8+i))?0:InsertPicker+processingPage*8+i,false,rackTint(TintInsert));
      add(317,rowY,208,30,"","",0);add(530,rowY,66,30,"IN","",hasSw?620+i:0,hasSw&&active(sw),rackTint(TintInsert));
      add(600,rowY,66,30,"BYP","",hasSw?620+i:0,hasSw&&!active(sw));
      add(670,rowY,66,30,"e","",has?600+i:0);
     }else{
      const int logical=sub==3?i:8+i/2,send=nuageRouteSend(tr,logical);
      bool pan=sub==3?processingPage==1:i%2!=0;
      add(8,rowY,68,30,sub==3?"S"+std::to_string(i+1):pan?"PAN":"AUX "+std::to_string(i/2+9));
      const COLORREF rackCol=rackSendColor(sub==4,auxSendValid(tr,send)&&auxValue(tr,send,"I_SENDMODE",0)!=0);
       add(78,rowY,sub==3?280:310,30,"",p.value,has?600+i:0,false,rackCol);
      Binding pre=sw;pre.preSwitch=true;if(hasSw)bindings[660+i]=pre;
      if(sub==3||!pan){
        const int sh=sub==3?30:64,xx=sub==3?365:394;
        add(xx,rowY,62,sh,"ON","",hasSw?620+i:0,hasSw&&active(sw),rackCol);
        add(xx+66,rowY,62,sh,"PRE","",hasSw?660+i:0,hasSw&&active(pre),rgb(164,95,46));
        add(xx+132,rowY,sub==3?294:266,sh,auxSendValid(tr,send)?auxDestinationName(tr,send):"No Bus","",!isSurfaceMaster(tr)?(sub==3?SendPicker+i:CuePicker+i/2):0,false,rackCol);
      }
      add(3+i*99,400,97,48,sub==3?"Aux "+std::to_string(i+1):"Aux "+std::to_string(i/2+9)+(pan?" Pan":" Level"),p.value,has?600+i:0,false,col);
      if(hasSw){add(3+i*99,449,47,28,"ON","",620+i,active(sw),rgb(35,140,80));add(52+i*99,449,48,28,"PRE","",660+i,active(pre),rgb(164,95,46));}
     }
    }else parameterCard(i,p,b,sw,col,switchLabel);
   }
  }
 }else if(page==1){
  add(5,47,68,28,"OVERVIEW","",27,overviewTracks);add(76,47,68,28,"TRACK","",28,!overviewTracks);
  const char* modeTabs[]={"Select","Mute","Solo","Tr Arming"};for(int i=0;i<4;++i)add(150+i*83,47,80,28,modeTabs[i],"",200+i,sub==i);
  const auto mixTracks=CRNative::mixTracks();const int count=(int)mixTracks.size();
  offset=std::clamp(offset,0,count>0?((count-1)/TrackGridSize)*TrackGridSize:0);
  gridGUIDs.fill("");
  const char* modeNames[]={"SELECT","MUTE","SOLO","REC","VISIBLE"};
  const char* props[]={"I_SELECTED","B_MUTE","I_SOLO","I_RECARM","B_SHOWINMIXER"};
  const COLORREF lamps[]={rgb(49,161,190),rgb(218,180,49),rgb(209,99,43),rgb(198,43,45),rgb(47,157,90)};
  const int mode=std::clamp(sub,0,4);
  add(575,47,68,28,"<","",offset>0?23:0);
  add(647,47,68,28,">","",offset+TrackGridSize<count?24:0);
  add(719,47,73,28,std::to_string(offset/TrackGridSize+1)+"/"+std::to_string(std::max(1,(count+TrackGridSize-1)/TrackGridSize)));
  if(overviewTracks){
   int blockStart=(offset/(TrackGridSize*12))*12;
   for(int i=0;i<12;++i){int bank=blockStart+i,first=bank*TrackGridSize,x=6+(i%4)*198,y=82+(i/4)*103;
    if(first>=count){add(x,y,194,98,"");continue;}
    add(x,y,194,98,std::to_string(first+1)+" - "+std::to_string(std::min(count,first+TrackGridSize)),"",800+i,offset/TrackGridSize==bank,rgb(49,161,190));
   }
  }else for(int i=0;i<TrackGridSize;++i){
   const int idx=offset+i,x=6+(i%8)*99,y=82+(i/8)*78;
   MediaTrack* t=idx<count?mixTracks[idx]:nullptr;
   if(!routeValid(t)){
    add(x,y,96,75,"","",0,false,rgb(38,40,42));continue;
   }
   gridGUIDs[i]=focusGuid(t);
   const bool on=apiGetVal&&apiGetVal(t,props[mode])>.5;
   const COLORREF tc=channelTextColor(t);
   // Each track owns one hit surface. Header color, name and status are
   // painted separately without adding overlapping interactive cells.
   add(x,y,96,75,std::to_string(idx+1),trackName(t,idx),300+i,on,tc);
  }
  for(int i=0;i<5;++i)bottom(i,modeNames[i],"",200+i,mode==i,lamps[i]);
  bottom(5,"Previous","32 Tracks",offset>0?23:0);
  bottom(6,"Next","32 Tracks",offset+TrackGridSize<count?24:0);
  bottom(7,"Tracks",count?std::to_string(offset+1)+"-"+std::to_string(std::min(count,offset+TrackGridSize))+" / "+std::to_string(count):"0");
 }else if(page==2){
  AutomationPanel::refreshShared();
  auto button=[&](int x,int y,int w,int h,const char* name,int id){
   add(x,y,w,h,name,"",AutomationPanel::controlEnabled(id)?AutomationBase+id:0,AutomationPanel::controlOn(id));
  };
  add(6,37,600,23,"Automation");add(660,37,132,23,"Operations v","",29300);
  add(8,62,57,33,"PANEL","",29301,AutomationPanel::window!=nullptr);button(68,62,106,33,"Global",7);
  button(178,62,55,33,"R",1);button(235,62,55,33,"Bypass",6);
  button(292,62,55,33,"W",2);add(349,62,55,33,"W Off");
  button(416,62,57,33,"Touch",3);button(475,62,60,33,"Auto Latch",4);
  button(537,62,60,33,"Off",42);button(599,62,91,33,"Trim Sel",43);button(692,62,101,33,"Trim All",44);
  const char* groups[]={"Join","Fill","Preview","Suspend Read","Suspend Write","Show"};
  const char* labels[6][9]={{"Join Now","Auto Join"},{"To Punch","To Start","To End","Loop","Gaps"},{"Preview","Suspend","Punch","Punch on Play"},{"Volume","Pan","EQ","Dynamics","Sends","Inserts","Mute","Others","All"},{"Volume","Pan","EQ","Dynamics","Sends","Inserts","Mute","Others","All"},{"Volume","Pan","EQ","Dynamics","Sends","Inserts","Mute","Used Only","All"}};
  const int ids[6][9]={{40,-1},{8,9,10,11,-1},{5,36,37,38},{20,21,23,24,25,26,22,-1,27},{12,13,15,16,17,18,14,-1,19},{28,29,31,32,33,34,30,-1,35}};
  const int counts[]={2,5,4,9,9,9};
  for(int i=0;i<6;++i){int x=6+i*132;add(x,98,128,24,groups[i]);for(int j=0;j<counts[i];++j)button(x+8,122+j*38,112,37,labels[i][j],ids[i][j]);}
  button(278,350,112,37,"Clear Preview",39);
  add(278,388,112,37,"Auto Punch");
  button(278,426,112,37,"Touch Assist",41);
 }else if(page==5){
  SoftKeys::model();
  MediaItem* item=itemAt&&itemCount&&itemCount(nullptr)==1?itemAt(nullptr,0):nullptr;
  const char* n[]={"Start","Length","Offset","Volume","Fade-In","Fade-Out","Snap Point","Muted"};
  const char* props[]={"D_POSITION","D_LENGTH","D_SNAPOFFSET","D_VOL","D_FADEINLEN","D_FADEOUTLEN","D_SNAPOFFSET","B_MUTE"};
  for(int i=0;i<8;++i){std::string v="--";if(item&&itemValue&&i!=2){double x=itemValue(item,props[i]);v=i==3?num(ampDB(x))+" dB":i==7?(x>.5?"ON":"OFF"):time(x);}bottom(i,n[i],v);}

 }else if(page==3){
   crModel();
  }else if(page==6){
  SoftKeys::model();
 }else if(page==9){
    if(sub>0)SoftKeys::model();else{crModel();SoftKeys::tabs();}
  }else if(page==7||page==8){
    crModel();
  }else if(page==10){
  add(8,42,390,33,"SECTION CONTROL","",200,sub==0);
  add(402,42,390,33,"CHANNEL CONTROL","",201,sub==1);
  const int editor=PluginEdit::target(-1);
  const int unit=unitFocused(g_focusOwner)?g_focusOwner:-1;
  const auto k=activeKnobset(unit);
  const int pageCount=editor>=0?PluginEdit::count(editor):k.count;
  const int rack=unitFocused(unit)?g_unitFocus[unit].rack:currentInlineRack();
  const int count=surfaceTrackCount();
  const bool ready=g_surfaceControl!=nullptr;
  if(sub==0){
   const int pg=editor>=0?PluginEdit::current(editor):k.page?*k.page:0;
   if(upperPages&&pageCount<=8)upperPages=false;
   for(int i=0;i<8;++i){
    const int p=i+(upperPages?8:0);
    add(10+i*98,84,94,47,std::to_string(p+1),"",ready&&p<pageCount?FaderBase+p:0,p==pg&&p<pageCount);
   }
   add(10,137,190,40,"PAGES 1 - 8","",FaderBase+16,!upperPages);
   add(204,137,190,40,"PAGES 9 - 16","",pageCount>8?FaderBase+17:0,upperPages&&pageCount>8);
   add(398,137,190,40,"PREVIOUS","",ready&&pg>0?FaderBase+18:0,pg>0);
   add(592,137,198,40,"NEXT","",ready&&pg+1<pageCount?FaderBase+19:0,pg+1<pageCount);
   const char* labels[]={"METER","VCA","FILTERS","PATH","PAN","AUX 1-8","AUX 9-12","PLUGIN","DYN","EQ","QUICK CTRL","EDIT"};
   const int racks[]={-99,RackVCA,RackPre,RackRouting,-1,RackSends,RackCues,RackInserts,RackStrip,RackEQ,-98,-97};
   const COLORREF colors[]={rgb(100,112,120),rgb(133,171,191),rgb(47,191,47),rgb(133,171,191),rgb(191,47,47),rgb(47,119,191),rgb(47,191,167),rgb(47,191,191),rgb(191,95,47),rgb(35,140,35),rgb(100,112,120),rgb(133,171,191)};
   for(int i=0;i<12;++i){
    const bool available=ready&&i!=10;
    const bool active=editor>=0?(i==11||i==7):i==0?g_openRack<0&&!g_channelSettings:i==11?g_channelSettings:racks[i]==rack;
    add(10+(i%4)*196,184+(i/4)*68,192,64,labels[i],i==10?"Not mapped":"",available?FaderBase+20+i:0,active,colors[i]);
   }
   if(editor>=0){
    for(int u=0;u<2;++u){const int fx=PluginEdit::resolve(u);add(10+u*390,394,386,54,"FADER UNIT "+std::to_string(u+1),fx>=0?insertName(PluginEdit::units[u].track,fx):"No plug-in open",fx>=0?FaderBase+84+u:0,editor==u);}
   }
   bottom(0,"Knobset",editor>=0?"PLUG-IN "+std::to_string(editor+1):rack<0?"PAN":rack==RackStrip?"DYN":rack==RackInserts?"INSERT":rack==RackSends?"AUX 1-8":rack==RackCues?"AUX 9-12":rack==RackPre?"PRE":rack==RackRouting?"PATH":rack==RackVCA?"VCA":"EQ");
   bottom(1,"Page",std::to_string(pg+1)+" / "+std::to_string(pageCount));
   bottom(3,"Q-LINK","",FaderBase+60,g_qLink);
    bottom(4,"ABS","",FaderBase+61,g_qAbs);
    bottom(5,"SUS","",FaderBase+62,g_qSus);
    bottom(6,"FLIP","",ready?FaderBase+32:0,g_flip);
   bottom(7,"ALT LAYER","",ready?FaderBase+33:0,isAltHeld());
  }else{
   // Original NUAGE control order. No channel list.
    add(211,83,378,23,"CHANNEL VIEW CONTROL");
    for(int i=0;i<4;++i)add(235+i*100,112,42,42,std::to_string(i+1),"",ready&&trackViewAction(i,isShiftHeld())?FaderBase+40+i:0,false);
    const char* types[]={"INSTRUMENT","AUDIO","OUTPUT","FX","GROUP","VCA"};
    for(int i=0;i<6;++i)add(218+(i%3)*124,160+(i/3)*43,116,38,types[i],"",ready?FaderBase+70+i:0,(g_channelTypes&(1u<<i))!=0);
    const char* agents[]={"EVENT ON TR","EVENT CYCLE","PLAYING CH","SEL CH","EXPAND","ALL CH"};
    const int ops[]={76,77,78,45,ExpandOp,46};
    for(int i=0;i<6;++i){
     bool on=i<5?g_channelAgent==i+1:g_channelAllVisible;
     bool enabled=ready&&(i!=2||on||(apiPlayState&&(apiPlayState()&1)));
     add(218+(i%3)*124,253+(i/3)*43,116,38,agents[i],"",enabled?FaderBase+ops[i]:0,on);
    }
    add(218,345,190,18,"< LOCK >");add(421,345,70,18,"LINK");add(519,345,70,18,"HIDE");
    add(235,364,42,42,"","",0);add(335,364,42,42,"","",0);add(435,364,42,42,"","",ready?FaderBase+83:0);
    add(535,364,42,42,"","",ready?FaderBase+79:0,false);
    add(218,420,116,48,"<","",ready&&g_bank>0?FaderBase+80:0);
    add(342,420,116,48,"BANK","",ready?FaderBase+81:0,g_channelBankMode);
    add(466,420,116,48,">","",ready&&g_bank+1<count?FaderBase+82:0);
  }
 }
}

// Include the graph's complete live state, not just the currently visible
// parameter bank. A change on a QCon or plug-in GUI must refresh the MFD
// even when its corresponding parameter is not in the bottom eight cells.
static void graphSignature(std::string& sig){
 if(page==3&&sub==0&&CRNative::present()){
   for(int d=0;d<2;++d){auto it=bindings.find(600+d);if(it!=bindings.end()&&routeValid(it->second.track))sig+="|crmeter:"+it->second.trackGuid+":"+std::to_string(channelCount(it->second.track));}
 }

 if(page==0&&(graphPage()||sub==0)){MediaTrack* t=selected();if(routeValid(t))sig+="|meter:"+focusGuid(t)+":"+std::to_string(channelCount(t));}
 if(!graphPage())return;
 RenderCacheScope cache;
 MediaTrack* tr=selected();sig+="|graph:"+std::to_string(sub)+":"+std::to_string(processingPage)+":"+focusGuid(tr);
 if(!routeValid(tr)||!apiFXNormalized)return;
 const int fx=sub==5?surroundPanFX(tr):sub==1?channelEQFX(tr):stripModuleFX(tr,std::clamp(processingPage,0,4));
 sig+=":"+std::to_string(fx);
 if(sub==2){for(int m:stripOrder(tr)){sig+=":"+std::to_string(m);if(m==5)continue;const int f=stripModuleFX(tr,m);sig+=":"+std::to_string(f)+":"+stripTitle(tr,m)+":"+std::to_string(stripOn(tr,f,m));if(f>=0&&apiFXNumParams)for(int p=0;p<apiFXNumParams(tr,f);++p)sig+=":"+std::to_string(apiFXNormalized(tr,f,p));}return;}
 if(fx<0){
   if(sub==5){const auto p=nativePanState(tr);sig+=":"+std::to_string(p.mode)+":"+std::to_string(p.first)+":"+std::to_string(p.second);}
   return;
 }
 if(apiFXGUID){if(const GUID* id=apiFXGUID(tr,fx))sig.append(reinterpret_cast<const char*>(id),sizeof(GUID));}
 sig+=apiFXGetEnabled&&!apiFXGetEnabled(tr,fx)?"off":"on";
 auto append=[&](int p){if(p>=0){sig+=":"+std::to_string(apiFXNormalized(tr,fx,p));}};
 if(sub==1){
  append(preParam(tr,fx,"EQ Enabled"));
   const int pf=channelPreFX(tr);sig+="|pre:"+std::to_string(pf);
   if(pf>=0){if(apiFXGUID){if(const GUID* id=apiFXGUID(tr,pf))sig.append(reinterpret_cast<const char*>(id),sizeof(GUID));}
    sig+=apiFXGetEnabled&&!apiFXGetEnabled(tr,pf)?"off":"on";
    auto preAppend=[&](const char* name){const int k=preParam(tr,pf,name);if(k>=0)sig+=":"+std::to_string(apiFXNormalized(tr,pf,k));};
    preAppend("Pre Enabled");for(const auto& pre:preSpecs){preAppend(pre.name);preAppend(pre.press);}}
  
  for(int band=0;band<4;++band)for(const char* suffix:{"Enabled","Gain","Frequency","Type","Q"})append(nuageEQParam(tr,fx,band,suffix));
  sig+=":"+std::to_string(airEQSampleRate());
 }else if(sub==2){
  const int mod=std::clamp(processingPage,0,4);
  append(preParam(tr,fx,stripSpecs[mod].enabled));
  for(int layer=0;layer<2;++layer)for(int i=0;i<8;++i){const auto d=mappedDynSpec(tr,mod,i,layer!=0);append(dynParam(tr,fx,mod,d.param));append(dynParam(tr,fx,mod,d.toggle));}

 }else{
  const auto& map=nuagePanMap(16,tr,fx);
  sig+=":"+std::to_string(map.inputs)+":"+std::to_string(map.axes.size());
  for(const auto& pair:map.axes){sig+=":"+std::to_string(pair.first);append(pair.second.x);append(pair.second.y);append(pair.second.z);}
  append(exactPanParam(tr,fx,"pan defeat"));
 }
}
static void refresh(bool force=false){
 if(!window||!IsWindowVisible(window)||IsIconic(window))return;
 if(pickerOpen()&&!pickerValid())closePicker();
 refreshRackPalette();
 model();std::string sig=std::to_string(g_rackTintRevision)+"|";if(page==2){const auto p=AutomationPanel::palette();sig+=std::to_string(p.bg)+":"+std::to_string(p.ink)+"|";}if(page==4&&sub==1&&cursor)sig+=std::to_string(cursor(nullptr));if(page==1)for(const auto& id:gridGUIDs){sig+=id;sig+='|';}for(const auto& c:cells){sig+=c.name;sig+='|';sig+=c.value;sig+=c.on?'1':'0';sig+=std::to_string(c.action);sig+=std::to_string(c.color);}
 graphSignature(sig);
 if(!g_routeNotice.empty()&&(LONG)(g_routeNoticeUntil-GetTickCount())>0)sig+="|notice:"+g_routeNotice;
 if(force||sig!=fingerprint){fingerprint=std::move(sig);meterOnlyPaint=false;InvalidateRect(window,nullptr,FALSE);}
}
static void invoke(int a){
 if(a==29100&&page==0&&sub==2){MediaTrack* tr=selected();if(!routeValid(tr)||channelStripFX(tr)>=0)return;int role=std::clamp(processingPage,0,4);SelectionIdentity sel;sel.set(tr);const int state=apiProjectChangeCount?apiProjectChangeCount(nullptr):-1;HMENU menu=CreatePopupMenu();if(!menu)return;std::vector<std::string> ids{""};AppendMenuA(menu,MF_STRING,1,"No Module");auto cur=stripModel(tr,role);for(auto& m:g_stripModels)if(m.role==role){ids.push_back(m.id);AppendMenuA(menu,MF_STRING|(cur==&m?MF_CHECKED:0),(UINT_PTR)ids.size(),m.name.c_str());}POINT pt{};GetCursorPos(&pt);int pick=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,pt.x,pt.y,0,window,nullptr);DestroyMenu(menu);if(pick>0&&pick<=(int)ids.size()&&sel.get()==selected()&&(!apiProjectChangeCount||state==apiProjectChangeCount(nullptr)))selectStrip(tr,role,ids[pick-1]);refresh(true);return;}
 if(page==0&&sub==5&&a>=29000&&a<29042){
  MediaTrack* tr=selected();const int fx=surroundPanFX(tr);
  if(fx<0||!routeValid(tr))return;
  if(a==29000){
    HMENU menu=CreatePopupMenu();if(menu){for(int i=0;i<PanLayoutCount;++i)AppendMenuA(menu,MF_STRING|(i==panOutputIndex(tr,fx)?MF_CHECKED:0),i+1,panLayouts[i].label);
      POINT pt{};GetCursorPos(&pt);SelectionIdentity identity;identity.set(tr);GUID guid{};const GUID* old=apiFXGUID?apiFXGUID(tr,fx):nullptr;bool has=old!=nullptr;if(old)guid=*old;
      const int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY|TPM_RIGHTBUTTON,pt.x,pt.y,0,window,nullptr);DestroyMenu(menu);
      if(choice&&has&&identity.get()==selected()&&surroundPanFX(tr)==fx&&apiFXGUID){const GUID* now=apiFXGUID(tr,fx);if(now&&!std::memcmp(now,&guid,sizeof(GUID)))setPanConfig(tr,fx,true,choice-1);}
    }
  }else if(a==29001){dumpPanParameters(tr,fx);routeNotice("Panner parameter log written");}
  else if(a==29002){stepPanParameter(tr,fx,8,1,8);}
  else{const int steps=panShapeSteps(tr,fx),p=panParameter(tr,fx,8,1),shape=a-29010;if(p>=0&&shape>=0&&shape<steps&&steps>1)apiFXSetNormalized(tr,fx,p,shape/(double)(steps-1));}
  redrawNuageRacks();refresh(true);return;
 }
 if(a==SoftKeys::Settings&&SoftKeys::group()>=0)SoftKeys::open(SoftKeys::group(),SoftKeys::bank(),0);
 else if(SoftKeys::activePage()&&SoftKeys::pad(a)){if(selectionCtrl())SoftKeys::open(SoftKeys::group(),SoftKeys::bank(),a-SoftKeys::Base);else SoftKeys::run(a);}
 else if(crAction(a))crInvoke(a);
 else if(page==0&&sub==5&&(a==29303||a==29304)&&pressedTrack==focusGuid(selected())){auto* t=selected();if(nativePanModeAvailable(t)&&((nativePanState(t).mode==6)!=(a==29303)))toggleNativePanMode(t);}
 else if(page==0&&sub==0&&a==29302&&pressedTrack==focusGuid(selected()))trackModeMenu();
 else if(page==2&&a==29300)AutomationPanel::operationsMenu(window);
 else if(page==2&&a==29301)AutomationPanel::show();
 else if(page==2&&a>=AutomationBase&&a<AutomationBase+AutomationPanel::count)AutomationPanel::execute(a-AutomationBase);
 else if(page==4&&a>=2100&&a<2100+ExtraCount)toggleExtraTransport(a-2100);
 else if((page==4||(page==3&&sub==2))&&a==2140){if(!CRClick::configureLevel(-1))routeNotice("Check CLICK track configuration");}
 else if((page==4||(page==3&&(sub==0||sub==2)))&&a>=2141&&a<2147){if(!CRClick::toggleSend(a-2141))routeNotice("Check CLICK post-fader send");}
 else if((page==4||(page==3&&(sub==0||sub==2)))&&a>=2151&&a<2157){if(!CRClick::configureLevel(a-2151))routeNotice("Check CLICK post-fader send or level");}
 else if(page==10&&faderAction(a)){
  const int op=a-FaderBase;
  if(op>=60&&op<=62)qLinkAction(op==60?0:op==61?3:4);
  else if(op==16||op==17)upperPages=op==17;
  else if(op>=40&&op<44){
    invokeChannelViewAction((isShiftHeld()?210:200)+op-40);
   }else if(g_surfaceControl)g_surfaceControl(g_surfaceControlContext,op);
 }
 else if(a==91){ShowWindow(window,IsZoomed(window)?SW_RESTORE:SW_MAXIMIZE);}
 else if(a>=100&&a<111){page=a-100;sub=offset=processingPage=0;dynAlt=false;}
 else if(a>=200&&a<208){sub=a-200;if(page!=1)offset=0;processingPage=0;dynAlt=false;}
 else if(a>=240&&a<245){processingPage=a-240;dynAlt=false;}
  else if(a==245&&page==0&&sub==2){dynAlt=!dynAlt;}
 else if(a==1&&apiStop){cancelTransportSeek();AutomationPanel::beforeStop();apiStop();}
 else if(a==2&&apiPlay){cancelTransportSeek();apiPlay();}
 else if(a==3&&apiRecord){cancelTransportSeek();apiRecord();}
 else if(a==4&&apiRepeat)apiRepeat(apiRepeat(-1)?0:1);
 else if(a==5||a==6)toggleTransportSeek(a==5?-1:1);
 else if(a==21)offset=std::max(0,offset-MarkerBankSize);
 else if(a==22&&marker){bool rg;double p,e;const char* n;int i,c;if(marker(nullptr,offset+MarkerBankSize,&rg,&p,&e,&n,&i,&c))offset+=MarkerBankSize;}
 else if(a==27)overviewTracks=true;
 else if(a==28)overviewTracks=false;
 else if(page==1&&overviewTracks&&a>=800&&a<812){int bank=(offset/(TrackGridSize*12))*12+a-800;offset=bank*TrackGridSize;overviewTracks=false;}
 else if(a==23)offset=std::max(0,offset-TrackGridSize*(overviewTracks?12:1));
 else if(a==24&&offset+TrackGridSize*(overviewTracks?12:1)<(int)CRNative::mixTracks().size())offset+=TrackGridSize*(overviewTracks?12:1);
 else if((a==31||a==32)&&loop&&locate){double l=0,r=0;loop(nullptr,false,true,&l,&r,false);stationaryLocate(a==31?l:r);}
 else if(a==33&&(page==4||(page==3&&sub==2))){if(!CRClick::toggle())routeNotice("Check CLICK track configuration");}
 else if(a>=400&&a<400+MarkerBankSize&&marker&&locate){bool rg=false;double p=0,e=0;const char* n=nullptr;int i=0,c=0;if(marker(nullptr,offset+a-400,&rg,&p,&e,&n,&i,&c))stationaryLocate(p);}
 else if(page==1&&gridAction(a)&&apiGetTrack){const auto tracks=CRNative::mixTracks();const int idx=offset+a-300;MediaTrack* t=idx>=0&&idx<(int)tracks.size()?tracks[idx]:nullptr;if(routeValid(t)&&apiGetVal&&!pressedGridGUID.empty()&&focusGuid(t)==pressedGridGUID){
  if(sub==0){
   if(selectionCtrl()&&apiSetTrackSelected)apiSetTrackSelected(t,!trackIsSelected(t));
   else if(apiSetOnlySelected)apiSetOnlySelected(t);
   if(trackIsSelected(t)){g_primarySelection.set(t);g_selectionAnchor.set(t);requestSelectionBank(t);}
   reconcileChannelSettings();
  }
  else if(sub==1&&apiMuteChange)qMute(t,apiGetVal(t,"B_MUTE")>.5?0:1);
  else if(sub==2&&apiSoloChange)qSolo(t,apiGetVal(t,"I_SOLO")>.5?0:1);
  else if(sub==3&&apiSetVal)qDiscrete(t,"I_RECARM",apiGetVal(t,"I_RECARM")>.5?0.:1.);
  else if(sub==4&&apiSetVal){apiSetVal(t,"B_SHOWINMIXER",apiGetVal(t,"B_SHOWINMIXER")>.5?0.:1.);g_lastMixerMapScan=0;}
 }}
 else if(MediaTrack* tr=selected()){
  if(a==41&&apiMuteChange)qMute(tr,apiGetVal(tr,"B_MUTE")>.5?0:1);
  else if(a==42&&apiSoloChange)qSolo(tr,apiGetVal(tr,"I_SOLO")>.5?0:1);
  else if(a==43)toggleChannelFocus();
  else if(a==44&&apiSetVal)qDiscrete(tr,"I_RECARM",apiGetVal(tr,"I_RECARM")>.5?0.:1.);
  else if(a==45&&apiSetVal)qDiscrete(tr,"I_RECMON",apiGetVal(tr,"I_RECMON")>.5?0.:1.);
  else if(a>=60&&a<66&&apiSetAutoMode)qAuto(tr,a-60);
  else if(a>=500&&a<508)openInsertEditor(tr,a-500);
 }
 redrawNuageRacks();refresh(true);
}
static void freeBuffer(){g_gpu[2].reset();g_gpuActive[2]=false;if(buffer&&oldBitmap)SelectObject(buffer,oldBitmap);if(bitmap)DeleteObject(bitmap);if(buffer)DeleteDC(buffer);buffer=nullptr;bitmap=nullptr;oldBitmap=nullptr;bw=bh=0;meterOnlyPaint=false;for(auto& m:masterMeters)m={};g_masterLiveGR.clear();}
static void save(){if(!window)return;WINDOWPLACEMENT wp{};wp.length=sizeof(wp);if(!GetWindowPlacement(window,&wp))return;auto ini=windowSettingsPath();auto set=[&](const char* key,int v){auto str=std::to_string(v);WritePrivateProfileStringA("Master",key,str.c_str(),ini.c_str());};set("Left",wp.rcNormalPosition.left);set("Top",wp.rcNormalPosition.top);set("Right",wp.rcNormalPosition.right);set("Bottom",wp.rcNormalPosition.bottom);set("Maximized",IsZoomed(window)?1:0);}
static void masterMeter(HDC dc,MediaTrack* tr,int x,int y,int w,int h,int slot=0,bool caption=true){
  auto& m=masterMeters[slot];
  const COLORREF bg=rgb(12,16,19);rect(dc,x,y,w,h,bg);if(!routeValid(tr))return;
  POINT corners[2]={{x+3,y+7},{x+w-3,y+h-(caption?24:4)}};
  if(!LPtoDP(dc,corners,2))return;
  m.track=tr;m.rect={corners[0].x,corners[0].y,corners[1].x,corners[1].y};
  m.ink=themeColor("col_vudbscale",rgb(166,169,170));
  const int saved=SaveDC(dc);if(saved){
    SetMapMode(dc,MM_TEXT);SetWindowOrgEx(dc,0,0,nullptr);SetViewportOrgEx(dc,0,0,nullptr);
    const auto& r=m.rect;
    paintMeterBars(dc,nullptr,tr,r.left,r.top,r.right-r.left,r.bottom-r.top,bg,m.pixels,true,true,m.ink,std::max(6,MulDiv(9,bh,480)));
    RestoreDC(dc,saved);
  }
  if(caption)label(dc,isSurfaceMaster(tr)?"MASTER LEVEL":"LEVEL",x,y+h-21,w,20,11,rgb(189,194,198),true,true);
}
// Master meter-only drawing uses device pixels for peak bars and the
// existing logical coordinates for its GR graph. Never repaint the UI
// or overwrite a picker/status overlay during these fast ticks.
static void masterDirty(int x,int y,int w,int h){
  if(w<=0||h<=0)return;
  RECT r{MulDiv(x,bw,800)-1,MulDiv(y,bh,480)-1,MulDiv(x+w,bw,800)+1,MulDiv(y+h,bh,480)+1};
  InvalidateRect(window,&r,FALSE);
}
static void masterFastMeters(){
  if(!buffer||(!g_gpuActive[2]&&(!bitmap||!oldBitmap))||!IsWindowVisible(window)||IsIconic(window)||pickerOpen()||
    GetUpdateRect(window,nullptr,FALSE)||page!=meterPage||sub!=meterSub||processingPage!=meterModule||
    (!g_routeNotice.empty()&&(LONG)(g_routeNoticeUntil-GetTickCount())>0))return;
  auto* tr=selected();
  const bool cr=page==3&&sub==0;
  if(!cr&&(!routeValid(tr)||(tr!=masterMeters[0].track&&g_masterLiveGR.empty())))return;
  GPUPaintScope scope(2);PerfScope perf(PerfLive);++g_meterPerf.meterTicks[2];bool dirty=false;
  for(int i=0;i<2;++i){
    auto& m=masterMeters[i];const auto binding=bindings.find(i==0?601:600);
    auto* expected=cr?(binding!=bindings.end()&&binding->second.kind==BCRNative?binding->second.track:nullptr):tr;
    if(!m.track||m.track!=expected||!routeValid(m.track))continue;
    const auto& r=m.rect;
    dirty|=paintMeterBars(buffer,window,m.track,r.left,r.top,r.right-r.left,r.bottom-r.top,rgb(12,16,19),m.pixels,false,true,m.ink,std::max(6,MulDiv(9,bh,480)));
  }
  if(!g_masterLiveGR.empty()){
    const int saved=SaveDC(buffer);if(saved){
      SetMapMode(buffer,MM_ANISOTROPIC);SetWindowExtEx(buffer,800,480,nullptr);SetViewportExtEx(buffer,bw,bh,nullptr);
      for(auto& m:g_masterLiveGR){
        if(m.tr!=tr)continue;
        const int old=m.lastPixels,oldText=m.lastText;
        if(!paintLiveGR(buffer,m))continue;
        if(old!=m.lastPixels)masterDirty(m.x,m.y,m.w,m.h);
        if(oldText!=m.lastText&&m.vertical)masterDirty(m.tx,m.ty,m.tw,m.th);
        dirty=true;
      }
      RestoreDC(buffer,saved);
    }
  }
  meterOnlyPaint=dirty;
}
static void paintGraphs(HDC dc){
 if(page==3&&sub==0&&CRNative::present()){
   rect(dc,8,78,212,314,rgb(70,73,76));nuageFrame(dc,8,78,212,314,rgb(21,23,25));
   rect(dc,224,78,384,314,rgb(70,73,76));nuageFrame(dc,224,78,384,314,rgb(21,23,25));
   rect(dc,612,78,180,314,rgb(55,59,63));nuageFrame(dc,612,78,180,314,rgb(21,23,25));
   const bool ready=CRSources::ready()&&CRLevels::ready();
   masterMeter(dc,ready?CRLevels::track(1):nullptr,82,148,132,162,0,false);
   masterMeter(dc,ready?CRLevels::track(0):nullptr,230,148,246,162,1,false);
   return;
 }

 if(page==0&&sub==0){rect(dc,5,110,790,283,rgb(5,5,5));line(dc,312,111,312,392,rgb(82,82,82),2);line(dc,612,142,612,392,rgb(82,82,82),2);masterMeter(dc,selected(),635,181,143,174);return;}
 if(!graphPage())return;
 RenderCacheScope cache;
 MediaTrack* tr=selected();
 const COLORREF ink=rgb(225,225,225),bg=rgb(17,21,24),muted=rgb(147,160,169),base=rgb(52,57,63);
 rect(dc,5,110,790,283,bg);
 if(!routeValid(tr)){label(dc,"Select a channel",12,134,776,263,18,muted,true);return;}
 if(sub==1){
  const int fx=channelEQFX(tr);
  label(dc,"EQUALIZER",23,111,650,23,14,ink,false,true);
  const int gx=65,gy=137,gw=608,gh=224;
  paintNuageEQGraph(dc,tr,fx,gx,gy,gw,gh);
  for(int db=-24;db<=24;db+=12){int yy=gy+3+(int)std::lround((.5-db/48.)*(gh-7));label(dc,(db>0?"+":"")+std::to_string(db),15,yy-7,36,14,11,muted,true);}
  const double hz[]={20,100,1000,10000,20000};
  const char* names[]={"20 Hz","100","1 k","10 k","20 kHz"};
  for(int i=0;i<5;++i){int xx=gx+3+(int)std::lround(nuageCurve::hzToX(hz[i])*(gw-7));label(dc,names[i],xx-25,370,50,19,11,muted,true);}
  if(fx>=0&&apiFXGetEnabled&&!apiFXGetEnabled(tr,fx))label(dc,"FX BYPASSED",gx+gw-130,139,130,22,12,muted,true,true);
 }else if(sub==2){
  // Reuse the shared module controls and actual plug-in GR reader.
  // panel=-1 prevents the Master from touching either QCon meter list.
  const int mod=std::clamp(processingPage,0,4);
  const auto order=stripOrder(tr);int j=0;
  for(int m:order){
    if(m==5)continue;
    const int x=8+j*157,w=155; ++j;
    const int fx=stripModuleFX(tr,m);const bool on=stripOn(tr,fx,m);
    const COLORREF accent=rackStripColor(m),face=shade(base,3);
    rect(dc,x,111,w,282,face);consoleSlot(dc,x+2,113,w-4,23,on?accent:shade(base,-7),shade(base,-25),4);
    label(dc,stripTitle(tr,m),x+4,113,w-8,23,11,ink,true,true);
    paintStripBody(dc,tr,-1,-1,m,x+4,139,w-8,250,face,ink,true,false);
    if(m==mod)consoleOutline(dc,x,111,w,282,mixColor(base,ink,.55),5);
  }
  return;
 }else{
  const int fx=surroundPanFX(tr);
  if(fx<0){
    consoleSlot(dc,222,114,254,275,rgb(17,21,24),rgb(82,86,90),8);
    paintNativePanInstrument(dc,tr,236,125,224,216,false,ink);
    
    masterMeter(dc,tr,486,114,100,275);return;
   }
  const auto& map=nuagePanMap(16,tr,fx);
  const int viewW=323,viewH=196;
  for(int i=0;i<2;++i){
   const int x=17+i*334;
   rect(dc,x,139,viewW,224,bg);
   label(dc,i==0?"TOP VIEW   /   L-R - F-R":"ELEVATION   /   L-R - B-T",x,142,viewW,20,13,ink,true,true);
   bool available=false;
   for(const auto& pair:map.axes){const auto& a=pair.second;if(a.x>=0&&(i==0?a.y:a.z)>=0){available=true;break;}}
   if(available)paintChannelPanView(dc,tr,2,x,163,viewW,viewH,i==1,ink);
   else label(dc,"View unavailable",x,163,viewW,viewH,15,muted,true);
  }
 }
 masterMeter(dc,tr,692,113,99,280);
}
static void paintMarkerOverview(HDC dc){
 if(page!=4||sub!=1||!marker)return;
 const int x=8,y=110,w=784,h=30;rect(dc,x,y,w,h,rgb(13,18,21));
 double end=1.;if(apiJogArrange){double l=0,r=0;apiJogArrange(nullptr,false,0,0,&l,&r);end=std::max(end,r);}
 for(int i=0;i<4096;++i){bool rg=false;double p=0,e=0;const char* name=nullptr;int id=0,col=0;if(!marker(nullptr,i,&rg,&p,&e,&name,&id,&col))break;end=std::max(end,rg?e:p);}
 if(cursor)end=std::max(end,cursor(nullptr));
 auto px=[&](double p){return x+3+(int)std::lround(clamp01(p/end)*(w-6));};
 for(int i=0;i<4096;++i){bool rg=false;double p=0,e=0;const char* name=nullptr;int id=0,col=0;if(!marker(nullptr,i,&rg,&p,&e,&name,&id,&col))break;int xx=px(p);if(rg)rect(dc,xx,y+7,std::max(2,px(e)-xx),8,rgb(135,94,152));else line(dc,xx,y+6,xx,y+h-3,rgb(115,165,177),2);}
 if(cursor){int xx=px(cursor(nullptr));line(dc,xx,y,xx,y+h-1,rgb(235,235,235));}
}
// Shared reference-style silver keys and dark navigation tabs.
static void masterKey(HDC dc,const Cell& c,bool enabled,bool tab=false){
  COLORREF top=enabled?rgb(188,193,195):rgb(58,59,60),bot=enabled?rgb(113,120,125):rgb(31,32,33);
  if(tab){top=c.on?rgb(232,233,234):rgb(93,95,97);bot=c.on?rgb(169,173,175):rgb(39,40,42);}
  else if(enabled&&c.on){top=mixColor(c.color,rgb(220,235,242),.48);bot=mixColor(c.color,rgb(10,12,14),.18);}
  rect(dc,c.x,c.y,c.w,c.h,rgb(12,13,14));
  nuageGradient(dc,c.x+1,c.y+1,c.w-2,c.h-2,top,bot);
  line(dc,c.x+1,c.y+1,c.x+c.w-1,c.y+1,shade(top,15));
  const COLORREF fg=!enabled?rgb(94,96,98):tab&&!c.on?rgb(211,213,214):contrastInk(mixColor(top,bot,.42));
  label(dc,c.name,c.x+3,c.y,c.w-6,c.h,tab?11:12,fg,true,true);
}
static void paint(HDC dc,int w,int h){
 g_masterLiveGR.clear();for(auto& m:masterMeters)m.track=nullptr;meterPage=page;meterSub=sub;meterModule=processingPage;
 if(g_gpuPaintPanel==2){g_gpu[2].clearCurves();g_gpu[2].setSceneScale(w/800.f,h/480.f);}
 const int saved=SaveDC(dc);SetMapMode(dc,MM_ANISOTROPIC);SetWindowExtEx(dc,800,480,nullptr);SetViewportExtEx(dc,w,h,nullptr);
 rect(dc,0,0,800,480,rgb(0,0,0));rect(dc,5,36,790,358,rgb(91,91,91));line(dc,5,36,795,36,rgb(149,149,149));rect(dc,3,397,794,83,rgb(46,47,46));line(dc,4,397,796,397,rgb(160,160,160),2);
 const bool crOverview=page==3&&sub==0&&CRNative::present();
 paintGraphs(dc);paintMarkerOverview(dc);
 if(page==10&&sub==1){rect(dc,5,77,790,403,rgb(47,49,51));rect(dc,205,79,390,397,rgb(88,90,92));rect(dc,211,83,378,23,rgb(22,24,26));line(dc,218,247,582,247,rgb(27,29,30),2);}
  if(page==2){
    rect(dc,5,36,790,442,rgb(91,91,91));rect(dc,5,36,790,25,rgb(5,5,5));
    for(int i=0;i<6;++i){int x=6+i*132;rect(dc,x,97,128,378,rgb(91,91,91));nuageFrame(dc,x,97,128,378,rgb(14,14,14));}
  }else{
    if(page!=10)for(int i=0;i<8;++i){rect(dc,3+i*99,400,97,77,i%2?rgb(46,49,46):rgb(87,88,88));nuageFrame(dc,3+i*99,400,97,77,rgb(10,10,10));}
    if(page==0&&(sub==3||sub==4||sub==6||sub==7))rect(dc,5,110,790,283,rgb(5,5,5));
  }
 for(const auto& c:cells){
   if(SoftKeys::activePage()&&SoftKeys::pad(c.action)){SoftKeys::paint(dc,c);continue;}
   if(page==10&&sub==1&&c.y>=83){
    bool circle=c.y==112||c.y==364;
    if(c.y==83||c.y==345){label(dc,c.name,c.x,c.y,c.w,c.h,13,rgb(235,235,235),true,true);continue;}
    COLORREF face=c.on?rgb(57,143,187):c.action?rgb(43,46,48):rgb(65,67,69);
    COLORREF ink=c.action?rgb(242,242,242):rgb(145,148,151);
    auto pen=SelectObject(dc,cachedPen(rgb(16,18,20),2));auto brush=SelectObject(dc,cachedBrush(face));
    if(circle){Ellipse(dc,c.x,c.y,c.x+c.w,c.y+c.h);SelectObject(dc,cachedPen(rgb(160,164,168),1));Ellipse(dc,c.x+5,c.y+5,c.x+c.w-5,c.y+c.h-5);}
    else{RoundRect(dc,c.x,c.y,c.x+c.w,c.y+c.h,7,7);SelectObject(dc,cachedPen(rgb(135,139,143),1));RoundRect(dc,c.x+3,c.y+3,c.x+c.w-3,c.y+c.h-3,5,5);}
    SelectObject(dc,brush);SelectObject(dc,pen);
    if(c.y==420&&(c.name=="<"||c.name==">")){int cx=c.x+c.w/2,cy=c.y+c.h/2,dir=c.name=="<"?-1:1;POINT pts[]={{cx+dir*10,cy},{cx-dir*8,cy-9},{cx-dir*8,cy+9}};auto p=SelectObject(dc,cachedPen(ink,1));auto b=SelectObject(dc,cachedBrush(ink));Polygon(dc,pts,3);SelectObject(dc,b);SelectObject(dc,p);}
    else label(dc,c.name,c.x+3,c.y,c.w-6,c.h,circle?15:12,ink,true,true);
    continue;
   }
   if(page==2&&c.y>=37){
            if((c.y==37&&!c.action)||c.y==98){label(dc,c.name,c.x+3,c.y,c.w-6,c.h,13,rgb(228,228,228),c.y==98,true);continue;}
      masterKey(dc,c,c.action!=0,false);continue;
    }
   if(page==1&&!overviewTracks&&c.y>=82&&c.y<398&&c.w==96&&c.h==75){
   const bool assigned=gridAction(c.action);
   const int mode=std::clamp(sub,0,4);
   const COLORREF lamps[]={rgb(49,161,190),rgb(218,180,49),rgb(209,99,43),rgb(198,43,45),rgb(47,157,90)};
   const char* names[]={"SEL","M","S","REC","VIS"};
   const COLORREF accent=lamps[mode];
   const COLORREF bg=assigned?(c.on&&mode==0?rgb(35,76,89):rgb(32,35,38)):rgb(52,55,58);
   rect(dc,c.x,c.y,c.w,c.h,bg);
   line(dc,c.x,c.y,c.x+c.w,c.y,rgb(101,106,110));
   line(dc,c.x,c.y,c.x,c.y+c.h,rgb(101,106,110));
   if(assigned){
    rect(dc,c.x+2,c.y+2,c.w-4,17,c.color);
    label(dc,c.name,c.x+5,c.y+2,c.w-10,17,11,contrastInk(c.color),false,true);
    label(dc,c.value,c.x+3,c.y+21,c.w-6,28,12,rgb(230,230,230),true,true);
    const COLORREF button=c.on?accent:rgb(16,19,22);
    rect(dc,c.x+5,c.y+51,c.w-10,20,button);
    label(dc,names[mode],c.x+5,c.y+51,c.w-10,20,11,c.on?contrastInk(button):rgb(154,160,164),true,true);
    if(c.on){line(dc,c.x+1,c.y+c.h-2,c.x+c.w-1,c.y+c.h-2,accent,2);}
   }
   continue;
  }
  if(page==0&&sub==2&&c.y==113&&c.action>=240&&c.action<245)continue; // header is painted with the module itself
   if(page==0&&c.x==5&&c.y==39){
     rect(dc,c.x,c.y,c.w,c.h,rgb(5,5,5));
     if(!c.value.empty()){rect(dc,c.x,c.y,54,c.h,c.color);label(dc,c.value,c.x+2,c.y,50,c.h,17,contrastInk(c.color),true,true);}
     label(dc,c.name,c.x+57,c.y,c.w-60,c.h,13,rgb(240,240,240),false,true);continue;
   }
   if(page==0&&c.action==29302){rect(dc,c.x,c.y,c.w,c.h,rgb(14,14,14));label(dc,c.name,c.x+5,c.y,c.w-10,c.h,12,rgb(230,230,230),false,true);continue;}
   if(crOverview&&c.y>=79&&c.y<397){
     if(c.y==82){label(dc,c.name,c.x+4,c.y,c.w-8,c.h,12,rgb(225,229,231),false,true);continue;}
     if(c.action>=CRBase+140&&c.action<=CRBase+143){
       rect(dc,c.x,c.y,c.w,c.h,rgb(21,24,27));nuageFrame(dc,c.x,c.y,c.w,c.h,rgb(12,14,16));
       label(dc,c.name,c.x+5,c.y+2,c.w-26,15,10,rgb(155,166,172),false,true);
       label(dc,c.value,c.x+5,c.y+16,c.w-26,c.h-17,12,rgb(232,235,236),false,true);
       label(dc,"v",c.x+c.w-22,c.y,19,c.h,13,rgb(176,187,194),true,true);continue;
     }
     if(c.action>=600&&c.action<602){
       rect(dc,c.x,c.y,c.w,c.h,rgb(14,17,19));rect(dc,c.x+1,c.y+1,3,c.h-2,c.color);
       label(dc,c.name,c.x+8,c.y,c.w/2-8,c.h,11,rgb(190,198,203),false,true);
       label(dc,c.value,c.x+c.w/2,c.y,c.w/2-5,c.h,17,rgb(240,243,244),true,true);continue;
     }
     if(c.value.empty()){masterKey(dc,c,c.action!=0);continue;}
   }
   if(c.y<35){masterKey(dc,c,c.action!=0,true);continue;}
   if(c.y<110&&c.action&&c.value.empty()){masterKey(dc,c,true,true);continue;}
   if(c.y>=110&&c.y<397&&c.action&&c.value.empty()&&!pickerAction(c.action)){
     const auto it=bindings.find(c.action);
     if((it!=bindings.end()&&it->second.sw)||(it==bindings.end()&&c.w<=115)){masterKey(dc,c,true);continue;}
   }
   if(c.y>=400&&page!=10){
     auto it=bindings.find(c.action);
     if(c.h<32&&c.action){masterKey(dc,c,true);continue;}
     if(c.value.empty()&&c.name.empty())continue;
     rect(dc,c.x,c.y,c.w,c.h,rgb(12,13,14));
     if(!c.name.empty()){rect(dc,c.x+1,c.y+1,c.w-2,3,c.color);rect(dc,c.x+1,c.y+5,c.w-2,17,rgb(58,60,62));label(dc,c.name,c.x+3,c.y+5,c.w-6,17,11,rgb(238,238,238),true,true);}
     if(it!=bindings.end()&&!it->second.sw&&it->second.kind!=BInsert&&valid(it->second)){
       const int ww=std::max(1,c.w-8),yy=c.y+c.h-8;rect(dc,c.x+4,yy,ww,5,rgb(42,43,44));rect(dc,c.x+4,yy,(int)std::lround(ww*norm(it->second)),5,c.color);
     }
     label(dc,c.value,c.x+3,c.y+23,c.w-6,std::max(1,c.h-29),12,rgb(240,240,240),true);continue;
   }
   if(page==0&&c.y>=110&&c.y<397&&c.w>=250&&c.action>=600&&c.action<608){
     auto it=bindings.find(c.action);
     if(it!=bindings.end()&&!it->second.sw&&it->second.kind!=BInsert&&valid(it->second)){
       rect(dc,c.x,c.y,c.w,c.h,rgb(10,10,10));nuageGradient(dc,c.x+1,c.y+1,c.w-2,c.h-2,rgb(109,123,136),rgb(49,57,64));
       const int fill=(int)std::lround((c.w-2)*norm(it->second));if(fill>0)nuageGradient(dc,c.x+1,c.y+1,fill,c.h-2,mixColor(c.color,rgb(220,225,230),.25),shade(c.color,-25));
       label(dc,c.name,c.x+5,c.y,c.w/2-7,c.h,13,rgb(245,245,245),false,true);label(dc,c.value,c.x+c.w/2,c.y,c.w/2-5,c.h,13,rgb(245,245,245),true,true);continue;
     }
   }
   COLORREF bg=c.on?c.color:rgb(17,17,17);if(c.y<110&&c.action)bg=c.on?rgb(176,182,183):rgb(68,70,71);if(c.y>=400&&!c.action&&c.value.empty())bg=rgb(55,57,55);rect(dc,c.x,c.y,c.w,c.h,bg);if(c.y<110&&c.action){for(int k=0;k<c.h;++k){int level=(c.on?190:91)-k*(c.on?40:42)/std::max(1,c.h);line(dc,c.x+1,c.y+k,c.x+c.w-2,c.y+k,rgb(level,level,level));}}
  line(dc,c.x,c.y,c.x+c.w,c.y,c.on?rgb(180,180,180):rgb(100,100,100));line(dc,c.x,c.y,c.x,c.y+c.h,rgb(80,80,80));
  if(((c.y>=140&&c.y<400)||(graphPage()&&c.y==400))&&c.w<=195&&!c.value.empty())rect(dc,c.x,c.y,3,c.h,c.color);
  if(page==0&&c.y>=115&&c.y<394&&(sub==0||sub==3||sub==4||sub==6||sub==7)&&(!c.value.empty()||pickerAction(c.action)||c.action>=600&&c.action<708))rect(dc,c.x,c.y,3,c.h,c.color);
  COLORREF fg=c.y<110&&c.on?rgb(18,18,18):c.action||c.on?rgb(230,230,230):rgb(177,177,177);
  bool two=!c.value.empty();int ts=c.y<35?10:c.y<80?13:c.y>=400?12:14;
  if(c.y>=400&&c.h>=48&&c.action>=600&&c.action<608){auto it=bindings.find(c.action);if(it!=bindings.end()&&!it->second.sw&&it->second.kind!=BInsert&&valid(it->second)){const int bw=c.w-10;const int yy=c.y+c.h-8;rect(dc,c.x+5,yy,bw,5,rgb(5,5,5));rect(dc,c.x+5,yy,(int)std::lround(bw*norm(it->second)),5,c.color);if(editing&&dragAction==c.action){line(dc,c.x+1,c.y+1,c.x+c.w-2,c.y+1,c.color,2);}}}
  if(page==4&&sub==0&&c.y==211){const int fs=std::clamp((int)(c.w*1.55/std::max<size_t>(1,c.value.size())),22,62);label(dc,c.value,c.x+5,c.y,c.w-10,c.h,fs,rgb(245,245,245),true,true);continue;}
  if(two){int hh=std::min(23,c.h/2);label(dc,c.name,c.x+5,c.y+2,c.w-10,hh,ts,fg,false,true);label(dc,c.value,c.x+5,c.y+hh,c.w-10,c.h-hh-1,c.y>=400?13:c.h>=65?22:13,rgb(226,226,226),true);}
  else if(pickerAction(c.action)){label(dc,c.name,c.x+5,c.y,c.w-29,c.h,ts,fg,false,true);label(dc,"v",c.x+c.w-24,c.y,20,c.h,12,rgb(150,175,188),true,true);}
  else label(dc,c.name,c.x+5,c.y,c.w-10,c.h,ts,fg,true,true);
 }
 if(!pickerOpen()&&!g_routeNotice.empty()&&(LONG)(g_routeNoticeUntil-GetTickCount())>0){rect(dc,15,360,770,31,rgb(36,31,26));label(dc,g_routeNotice,20,360,760,31,13,rgb(255,205,132),true);}
 paintPicker(dc);
 RestoreDC(dc,saved);
}
static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
 switch(msg){
 case WM_ERASEBKGND:return 1;
 case WM_TIMER:serviceCRTalk(hwnd);if(g_perfDisplay&&IsWindowVisible(hwnd)&&!IsIconic(hwnd)){
   const DWORD now=GetTickCount();if(!lastModelRefresh||now-lastModelRefresh>=100){lastModelRefresh=now;refreshRackPalette();refresh();}
   masterFastMeters();
 }return 0;
 case WM_SIZE:refresh(true);InvalidateRect(hwnd,nullptr,FALSE);return 0;
 case WM_PAINT:{PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);RECT r{};GetClientRect(hwnd,&r);int w=std::max(1,(int)r.right),h=std::max(1,(int)r.bottom);
   const bool fullRegion=ps.rcPaint.left==0&&ps.rcPaint.top==0&&ps.rcPaint.right>=w&&ps.rcPaint.bottom>=h;
   const bool notice=!g_routeNotice.empty()&&(LONG)(g_routeNoticeUntil-GetTickCount())>0;
   bool want=gpuRequested()&&!g_gpuFailed[2]&&!pickerOpen()&&!notice&&!SoftKeys::activePage()&&!(page==10&&sub==1);
   const bool resized=bw!=w||bh!=h;
   if(resized)freeBuffer();
   const bool wasGPU=g_gpuActive[2];
   if(want&&!g_gpu[2].prepare(hwnd,w,h)){failGPU(2);want=false;}
   const bool changed=want!=wasGPU;
   if(changed&&buffer){
     if(oldBitmap)SelectObject(buffer,oldBitmap);if(bitmap)DeleteObject(bitmap);DeleteDC(buffer);
     buffer=nullptr;bitmap=nullptr;oldBitmap=nullptr;
   }
   if(!want&&wasGPU)g_gpu[2].reset();
   g_gpuActive[2]=want;bw=w;bh=h;
   const bool fast=meterOnlyPaint&&!fullRegion&&!changed&&!resized;meterOnlyPaint=false;
   if(want){
     if(!buffer)buffer=CreateCompatibleDC(dc);
     if(buffer){
       if(!fast){GPUPaintScope scope(2,true);paint(buffer,w,h);}
       bool presented=false;
       {PerfScope perf(PerfBlit);presented=g_gpu[2].setRamp(meterRamp(),g_rackTintRevision,meterDimRamp())&&g_gpu[2].present([&](NuageGPU::Renderer& out){
         for(const auto& m:masterMeters)if(m.track&&m.pixels.channels>0){
           const auto& r=m.rect;
           gpuPeakBars(out,m.pixels,r.left,r.top,r.right-r.left,r.bottom-r.top,rgb(12,16,19),m.ink,std::max(6,MulDiv(9,bh,480)),true);
         }
         out.liveScale(bw/800.f,bh/480.f);for(const auto& meter:g_masterLiveGR)gpuModuleGR(out,meter);out.liveScale(1.f,1.f);
       });}
       if(presented){EndPaint(hwnd,&ps);return 0;}
     }
     failGPU(2);InvalidateRect(hwnd,nullptr,FALSE);freeBuffer();bw=w;bh=h;
   }
   bool created=false;
   if(!buffer||!bitmap||!oldBitmap){
     freeBuffer();buffer=CreateCompatibleDC(dc);bitmap=CreateCompatibleBitmap(dc,w,h);
     if(buffer&&bitmap){oldBitmap=SelectObject(buffer,bitmap);if(oldBitmap&&oldBitmap!=HGDI_ERROR){bw=w;bh=h;created=true;}else{oldBitmap=nullptr;freeBuffer();}}
   }
   if(buffer&&bitmap&&oldBitmap){
     if(created||changed||!fast)paint(buffer,w,h);
     const RECT& r=ps.rcPaint;PerfScope perf(PerfBlit);BitBlt(dc,r.left,r.top,r.right-r.left,r.bottom-r.top,buffer,r.left,r.top,SRCCOPY);
   }else paint(dc,w,h);
  EndPaint(hwnd,&ps);return 0;}
 case WM_NCCALCSIZE:if(wp)return 0;break;
 case WM_GETMINMAXINFO:{
  HMONITOR mon=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST);MONITORINFO info{sizeof(info)};
  if(GetMonitorInfoA(mon,&info)){auto* mm=reinterpret_cast<MINMAXINFO*>(lp);mm->ptMaxPosition.x=info.rcWork.left-info.rcMonitor.left;mm->ptMaxPosition.y=info.rcWork.top-info.rcMonitor.top;mm->ptMaxSize.x=info.rcWork.right-info.rcWork.left;mm->ptMaxSize.y=info.rcWork.bottom-info.rcWork.top;mm->ptMinTrackSize.x=440;mm->ptMinTrackSize.y=264;return 0;}break;}
 case WM_NCHITTEST:{
  if(IsZoomed(hwnd))return HTCLIENT;RECT r{};GetWindowRect(hwnd,&r);int x=(short)LOWORD(lp),y=(short)HIWORD(lp);
  bool l=x<r.left+5,rr=x>=r.right-5,t=y<r.top+5,b=y>=r.bottom-5;
  if(t&&l)return HTTOPLEFT;if(t&&rr)return HTTOPRIGHT;if(b&&l)return HTBOTTOMLEFT;if(b&&rr)return HTBOTTOMRIGHT;
  if(l)return HTLEFT;if(rr)return HTRIGHT;if(t)return HTTOP;if(b)return HTBOTTOM;return HTCLIENT;}
 case WM_LBUTTONDOWN:{
  RECT r{};GetClientRect(hwnd,&r);if(r.right<=0||r.bottom<=0)return 0;
  const int x=(int)(short)LOWORD(lp)*800/r.right,y=(int)(short)HIWORD(lp)*480/r.bottom;
  if(pickerOpen()){pressedAction=-100;SetCapture(hwnd);return 0;}
  if(beginPanJoystick(x,y)){pressedAction=0;SetCapture(hwnd);refresh(true);return 0;}
  pressedAction=0;pressedTrack=focusGuid(selected());pressedGridGUID.clear();
  for(auto it=cells.rbegin();it!=cells.rend();++it)if(it->action&&x>=it->x&&x<it->x+it->w&&y>=it->y&&y<it->y+it->h){pressedAction=it->action;break;}
  if(pressedAction==CRBase+45){SetCapture(hwnd);if(GetCapture()==hwnd&&startCRTalk())refresh(true);else{pressedAction=0;if(GetCapture()==hwnd)ReleaseCapture();refresh(true);}return 0;}
   if(page==1&&gridAction(pressedAction))pressedGridGUID=gridGUIDs[pressedAction-300];
  if(pressedAction==90){pressedAction=0;if(IsZoomed(hwnd))ShowWindow(hwnd,SW_RESTORE);GetCursorPos(&moveOrigin);GetWindowRect(hwnd,&moveBounds);moving=true;SetCapture(hwnd);return 0;}
  auto it=bindings.find(pressedAction);
  if(it!=bindings.end()&&valid(it->second)&&!it->second.sw&&it->second.kind!=BInsert){
   dragBinding=it->second;dragAction=pressedAction;horizontalDrag=y>=397||(page==0&&(sub==3||sub==4));dragY=horizontalDrag?x:y;dragNorm=norm(dragBinding);editing=true;changed=false;
  }
  if(pressedAction)SetCapture(hwnd);return 0;}
 case WM_MOUSEMOVE:{
  if(joystick.active){RECT r{};GetClientRect(hwnd,&r);if(r.right>0&&r.bottom>0)movePanJoystick((int)(short)LOWORD(lp)*800/r.right,(int)(short)HIWORD(lp)*480/r.bottom);refresh();return 0;}
  if(moving){POINT pt{};GetCursorPos(&pt);SetWindowPos(hwnd,nullptr,moveBounds.left+pt.x-moveOrigin.x,moveBounds.top+pt.y-moveOrigin.y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);return 0;}
  if(editing){RECT r{};GetClientRect(hwnd,&r);if(r.bottom>0&&valid(dragBinding)){
   int dy=horizontalDrag?((int)(short)LOWORD(lp)*800/std::max(1L,r.right)-dragY):(dragY-(int)(short)HIWORD(lp)*480/r.bottom);
   if(std::abs(dy)>=2||changed){changed=true;double n=dragNorm+dy*dragBinding.dir*((isShiftHeld()||(GetKeyState(VK_SHIFT)&0x8000))?.001:.006);
    if(dragBinding.steps>1)n=dragNorm+std::round(dy/18.0)*dragBinding.dir/(dragBinding.steps-1);
    write(dragBinding,n);refresh();}
  }return 0;}break;}
 case WM_LBUTTONUP:{
  if(joystick.active){endPanJoystick();if(GetCapture()==hwnd)ReleaseCapture();refresh(true);return 0;}
  if(crTalkHeld){releaseCRTalk();pressedAction=0;if(GetCapture()==hwnd)ReleaseCapture();refresh(true);return 0;}
   if(moving){moving=false;if(GetCapture()==hwnd)ReleaseCapture();save();return 0;}
  if(editing){editing=false;pressedAction=0;dragAction=0;if(GetCapture()==hwnd)ReleaseCapture();refresh(true);return 0;}
  int a=pressedAction;pressedAction=0;if(GetCapture()==hwnd)ReleaseCapture();
  RECT r{};GetClientRect(hwnd,&r);if(r.right<=0||r.bottom<=0)return 0;int x=(int)(short)LOWORD(lp)*800/r.right,y=(int)(short)HIWORD(lp)*480/r.bottom;
  if(a==-100){if(pickerOpen())touchPicker(x,y);refresh(true);return 0;}
  if(pickerAction(a)){if(pressedTrack==focusGuid(selected()))for(const auto& c:cells)if(c.action==a&&x>=c.x&&x<c.x+c.w&&y>=c.y&&y<c.y+c.h){Cell anchor=c;openPicker(a,anchor);break;}refresh(true);return 0;}
  bool hit=false;for(const auto& c:cells)if(c.action==a&&x>=c.x&&x<c.x+c.w&&y>=c.y&&y<c.y+c.h){hit=true;break;}
  if(a&&hit){auto it=bindings.find(a);if(it!=bindings.end()){if(pressedTrack==focusGuid(selected()))clickBinding(it->second);refresh(true);}
   else if(!(page==0&&a>=41&&a<=45)||pressedTrack==focusGuid(selected()))invoke(a);}
  return 0;}
 case WM_MOUSEWHEEL:{
  if(pickerOpen()){pickerScroll(-(short)HIWORD(wp)/120*3);return 0;}
  POINT p{(short)LOWORD(lp),(short)HIWORD(lp)};ScreenToClient(hwnd,&p);RECT r{};GetClientRect(hwnd,&r);if(r.right<=0||r.bottom<=0)return 0;int x=p.x*800/r.right,y=p.y*480/r.bottom;
  for(auto it=cells.rbegin();it!=cells.rend();++it)if(it->action&&x>=it->x&&x<it->x+it->w&&y>=it->y&&y<it->y+it->h){
   auto b=bindings.find(it->action);if(b!=bindings.end()&&valid(b->second)&&!b->second.sw&&b->second.kind!=BInsert){const auto& v=b->second;double ticks=(short)HIWORD(wp)/120.;if(ticks!=0)write(v,norm(v)+ticks*v.dir*(v.steps>1?1./(v.steps-1):(isShiftHeld()||(GetKeyState(VK_SHIFT)&0x8000))?.001:.01));refresh(true);}break;}return 0;}
 case WM_KEYDOWN:if(pickerOpen()){if(wp==VK_ESCAPE)closePicker();else if(wp==VK_PRIOR)pickerScroll(-PickerRows);else if(wp==VK_NEXT)pickerScroll(PickerRows);else if(wp==VK_UP)pickerScroll(-1);else if(wp==VK_DOWN)pickerScroll(1);}return 0;
 case WM_CHAR:if(pickerOpen()){if(wp==8){if(!picker.query.empty())picker.query.pop_back();filterPicker();}else if(wp>=32&&wp<127&&picker.query.size()<128){picker.query+=(char)wp;filterPicker();}}return 0;
 case WM_KEYUP:case WM_SYSKEYDOWN:case WM_SYSKEYUP:case WM_SYSCHAR:return 0;
 case WM_RBUTTONDOWN:case WM_NCRBUTTONDOWN:{
  if(pickerOpen()){closePicker();return 0;}
  if(IsZoomed(hwnd))ShowWindow(hwnd,SW_RESTORE);GetCursorPos(&moveOrigin);GetWindowRect(hwnd,&moveBounds);moving=true;SetCapture(hwnd);return 0;}
 case WM_RBUTTONUP:if(moving){moving=false;if(GetCapture()==hwnd)ReleaseCapture();save();}return 0;
 case WM_RBUTTONDBLCLK:case WM_NCRBUTTONDBLCLK:moving=false;if(GetCapture()==hwnd)ReleaseCapture();ShowWindow(hwnd,IsZoomed(hwnd)?SW_RESTORE:SW_MAXIMIZE);save();return 0;
 case WM_CANCELMODE:case WM_CAPTURECHANGED:endPanJoystick();releaseCRTalk();moving=editing=false;pressedAction=dragAction=0;return 0;
 case WM_CLOSE:endPanJoystick();releaseCRTalk();save();ShowWindow(hwnd,SW_MINIMIZE);return 0;
 case WM_DESTROY:releaseCRTalk();CRTalk::release();KillTimer(hwnd,1);freeBuffer();return 0;
 }return DefWindowProc(hwnd,msg,wp,lp);
}
static void open(){
 if(window||!g_host)return;
 auto load=[](const char* n){return g_host->GetFunc(n);};
 cursor=(decltype(cursor))load("GetCursorPositionEx");playpos=(decltype(playpos))load("GetPlayPositionEx");
 fmt=(decltype(fmt))load("format_timestr_pos");fmtLength=(decltype(fmtLength))load("format_timestr_len");loop=(decltype(loop))load("GetSet_LoopTimeRange2");locate=(decltype(locate))load("SetEditCurPos2");
 marker=(decltype(marker))load("EnumProjectMarkers3");tempo=(decltype(tempo))load("Master_GetTempo");toggle=(decltype(toggle))load("GetToggleCommandState");command=(decltype(command))load("Main_OnCommand");
 itemCount=(decltype(itemCount))load("CountSelectedMediaItems");itemAt=(decltype(itemAt))load("GetSelectedMediaItem");itemValue=(decltype(itemValue))load("GetMediaItemInfo_Value");
 WNDCLASSA wc{};wc.hInstance=g_dll;wc.lpfnWndProc=proc;wc.lpszClassName="ReaNuageMasterMFD";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.style=CS_DBLCLKS;
 if(!RegisterClassA(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return;
 page=4;sub=offset=processingPage=0;dynAlt=false;moving=editing=false;pressedAction=0;
 window=CreateWindowExA(WS_EX_APPWINDOW,wc.lpszClassName,"ReaNuage Master",WS_POPUP|WS_THICKFRAME|WS_MAXIMIZEBOX|WS_MINIMIZEBOX,160,120,800,480,nullptr,nullptr,g_dll,nullptr);
 if(!window)return;
 auto ini=windowSettingsPath();RECT r{(LONG)GetPrivateProfileIntA("Master","Left",160,ini.c_str()),(LONG)GetPrivateProfileIntA("Master","Top",120,ini.c_str()),(LONG)GetPrivateProfileIntA("Master","Right",960,ini.c_str()),(LONG)GetPrivateProfileIntA("Master","Bottom",600,ini.c_str())};
 if(r.right-r.left>=400&&r.bottom-r.top>=240&&r.right-r.left<16000&&r.bottom-r.top<16000&&MonitorFromRect(&r,MONITOR_DEFAULTTONULL))SetWindowPos(window,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
 ShowWindow(window,GetPrivateProfileIntA("Master","Maximized",0,ini.c_str())?SW_SHOWMAXIMIZED:SW_SHOWNORMAL);
 lastModelRefresh=0;refresh(true);SetTimer(window,1,16,nullptr);
}
static void close(){endPanJoystick();SoftKeys::close();releaseCRTalk();CRTalk::release();closePicker();if(window){save();DestroyWindow(window);window=nullptr;}cells.clear();bindings.clear();fingerprint.clear();moving=editing=false;pressedAction=0;}
}

#include "reavo_xynergi_pad.h"
#include "reavo_edit_dispatch.h"
#include "control_room_persistence.h"
#include "control_room_panel.h"
#include "reavo_deck_host.h"


// REAPER's accelerator callback is called before its normal keyboard
// dispatch. -667 routes to the main accelerator table even when a
// floating extension window owns focus. No posted/synthetic keys or
// focus stealing: the host resolves the user's existing action bindings.
static int surfaceKeyboardAccelerator(MSG* msg,accelerator_register_t*){
  if(!msg||!msg->hwnd)return 0;
  ReaVoPad::noteKeyboardMessage(msg);
  switch(msg->message){
    case WM_KEYDOWN:case WM_KEYUP:case WM_SYSKEYDOWN:case WM_SYSKEYUP:
    case WM_CHAR:case WM_SYSCHAR:break;
    default:return 0;
  }
  const HWND target=msg->hwnd;
  auto belongs=[&](HWND w){return w&&(target==w||IsChild(w,target));};
  if(belongs(CRPanel::window)||belongs(CRPanel::compact)||belongs(ReaVoPad::window))return -667;
  if(belongs(MasterMFD::SoftKeys::dialog))return -1;
  if(belongs(MasterMFD::window)){
    // The custom search picker must receive text and navigation normally,
    // not trigger project edits for each character entered.
    if(MasterMFD::pickerOpen())return -1;
    return -667;
  }
  for(int panel=0;panel<2;++panel)if(belongs(g_windows[panel])){
    if(g_routeMenu.open&&g_routeMenu.panel==panel&&
       !(GetKeyState(VK_CONTROL)&0x8000)&&!(GetKeyState(VK_SHIFT)&0x8000)&&!(GetKeyState(VK_MENU)&0x8000)){
      if(msg->wParam==VK_ESCAPE||msg->wParam==VK_RETURN||msg->wParam==VK_UP||msg->wParam==VK_DOWN)return -1;
    }
    return -667;
  }
  return 0; // Other REAPER windows and native config dialogs are unaffected.
}
static accelerator_register_t g_surfaceKeyboardRegistration{surfaceKeyboardAccelerator,true,nullptr};
static bool g_surfaceKeyboardRegistered=false;
static void registerSurfaceKeyboard(){
  if(!g_host||g_surfaceKeyboardRegistered)return;
  g_surfaceKeyboardRegistered=g_host->Register("<accelerator",&g_surfaceKeyboardRegistration)!=0;
  if(!g_surfaceKeyboardRegistered)
    g_surfaceKeyboardRegistered=g_host->Register("accelerator",&g_surfaceKeyboardRegistration)!=0;
  if(!g_surfaceKeyboardRegistered)OutputDebugStringA("[ReaNuage] Keyboard accelerator registration failed.\n");
}
static void unregisterSurfaceKeyboard(){
  if(g_host&&g_surfaceKeyboardRegistered)g_host->Register("-accelerator",&g_surfaceKeyboardRegistration);
  g_surfaceKeyboardRegistered=false;
}
static void closeWindows(){EvoArt::clear();clearGRCache();g_meterSamples.clear();ReaVoPad::close();MasterMFD::close();finishEQDrag();closeRouteMenu();for(HWND &w:g_windows){if(w){DestroyWindow(w);w=nullptr;}}for(int i=0;i<2;++i)releaseFrameBuffer(i);g_meterGradients.clear();g_grGradients.clear();clearArtCache();releaseDrawObjects();}
// Hardware bank: two individually connected MCU-compliant eight-fader QCons.
class ILP2Surface final:public IReaperControlSurface{
  struct Unit {
    midi_Input* input=nullptr;
    midi_Output* output=nullptr;
    bool touched[8]{};
    bool altTouchUnity[8]{}; // one unity action per physical fader contact
    int lastFader[8]{-1,-1,-1,-1,-1,-1,-1,-1};
    int lastAlt=-1,lastShift=-1,lastCtrl=-1;
    int lastKnobsetLED[18]{};
    int extraTransportLED[ExtraCount]{-1,-1,-1,-1,-1,-1};
    int seekLED[2]{-1,-1};
    FlipBinding flipTouch[8]{};
    bool blockedTouch[8]{};
    int lastLights[8][4]{};
    std::string lcd[2][8]{};
    Unit(){for(auto &v:lastLights)for(int &x:v)x=-1;for(int &x:lastKnobsetLED)x=-1;}
  };
  Unit units[2];
  midi_Input* deckInput=nullptr;
  midi_Output* deckOutput=nullptr;
  int deckCache[8][128]{};
  bool deckHeld[8][128]{};
  bool deckScrub=false;
  int deckWheelHeld=-1;
  WheelMode deckWheelPrevious=WheelMode::Jog;
  unsigned deckWheelRevision=0;
  DWORD deckWheelDownAt=0;
  bool deckWheelUsed=false;
  DWORD deckPress[8]{};
  bool deckDownmix=false;
  midi_Input* transportInput=nullptr;
  midi_Output* transportOutput=nullptr;
  int transportLEDs[8+ExtraCount]{-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1};
  int transportKnobsetLED[18]{-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1};
  DWORD lastFeedbackTick=0;
  SelectionIdentity lastSelectPress;
  int lastSelectUnit=-1,lastSelectStrip=-1;
  DWORD lastSelectAt=0;
  bool selectHeld[2][8]{};
  EvoSelectors::Buttons evoButtons;
  static constexpr DWORD SelectDoublePressMs=350;
  void resetSelectDoublePress(){lastSelectPress.set(nullptr);lastSelectUnit=lastSelectStrip=-1;lastSelectAt=0;}
  int transportLastCtrl=-1,transportLastShift=-1;
  // MCU ZOOM is a wheel-mode selector, not an encoder assignment.
  bool jogZoomHeld=false,jogZoomUsed=false;
  WheelMode jogZoomPrevious=WheelMode::Jog;
  unsigned jogZoomPressRevision=0,jogSeenRevision=0;
  DWORD jogZoomDownAt=0;
  static constexpr DWORD JogZoomHoldMs=300;
  static constexpr int MCUZoomNote=0x64,MCUScrubNote=0x65;
  // The Artist Transport supplies direction but not acceleration in MCU mode.
  struct JogTick {int delta;int offset;};
  double lastJogTime=-1.0,jogInterval=80.0,lastJogBatch=-1.0;
  int lastJogDirection=0,lastJogSnap=-1;
  void resetJogAcceleration(){lastJogTime=-1.0;jogInterval=80.0;lastJogBatch=-1.0;lastJogDirection=0;lastJogSnap=-1;}
  static int decodeJog(const MIDI_event_t* event){
    if(!event||event->size<3||event->midi_message[0]!=0xB0||event->midi_message[1]!=0x3C)return 0;
    const int value=event->midi_message[2];
    // Keep the tested Artist Transport direction, including the nonstandard 0/64 values.
    if(value==0)return 1;
    if(value==64||value==65)return -1;
    if(value>0&&value<64)return -value;
    return value>65?value-64:0;
  }
  void applyZoomBatch(const std::vector<JogTick>& ticks){
    if(!apiJogCommand)return;
    // Momentary surface modifiers, not the latched QCon ALT knobset layer.
    const bool shift=selectionShift(),ctrl=selectionCtrl();
    const bool alt=isAltMomentary();
    int in=1012,out=1011; // horizontal
    if(alt&&shift){in=40155;out=40156;} // waveform display only
    else if(alt&&ctrl){in=41325;out=41326;} // selected track heights
    else if(alt){in=40111;out=40112;} // all-track vertical zoom
    int steps=0;
    for(const auto& t:ticks)steps+=t.delta>0?std::clamp(t.delta,1,8):-std::clamp(-t.delta,1,8);
    if(!steps)return;
    // Zoom is deliberately not accelerated like cursor navigation:
    // each detent is one native zoom step, bounded per UI batch.
    steps=std::clamp(steps,-16,16);
    {
      JogRefreshScope refresh;
      for(int i=0;i<std::abs(steps);++i)apiJogCommand(steps>0?in:out,0);
      // Native zoom actions honor REAPER's horizontal/vertical zoom center
      // preferences. Stationary-cursor jogging must not recenter the view
      // after a zoom action, whether stopped or playing.
    }
    if(apiJogUpdateArrange)apiJogUpdateArrange();
  }
  void applyScrollBatch(const std::vector<JogTick>& ticks){
    if(!apiJogArrange||!apiJogZoom)return;
    const double zoom=apiJogZoom();
    if(!std::isfinite(zoom)||zoom<=0.0)return;
    double start=0,end=0;apiJogArrange(nullptr,false,0,0,&start,&end);
    const double width=end-start;
    if(!std::isfinite(width)||width<=0.0)return;
    int steps=0;for(const auto& t:ticks)steps+=std::clamp(t.delta,-8,8);
    // View-only movement, independent of snap and stationary cursor.
    const double next=std::max(0.0,start+steps*24.0/zoom);
    if(next==start)return;
    {JogRefreshScope refresh;start=next;end=next+width;apiJogArrange(nullptr,true,0,0,&start,&end);}
    if(apiJogUpdateArrange)apiJogUpdateArrange();
  }
  void applyJogBatch(const std::vector<JogTick>& ticks){
    if(ticks.empty())return;
    int monitorSteps=0;for(const auto& t:ticks)monitorSteps+=std::clamp(t.delta,-8,8);
    if(ReaVoDeckHost::jog(monitorSteps)){cancelTransportSeek();resetJogAcceleration();return;}
    cancelTransportSeek();
    markAltUsed();
    if(jogSeenRevision!=g_wheelRevision){jogSeenRevision=g_wheelRevision;resetJogAcceleration();}
    if(jogZoomHeld)jogZoomUsed=true;
    if(deckWheelHeld>=0)deckWheelUsed=true;
    if(g_wheelMode==WheelMode::Zoom){applyZoomBatch(ticks);return;}
    if(g_wheelMode==WheelMode::Scroll){applyScrollBatch(ticks);return;}
    if(g_wheelMode==WheelMode::Shuttle||(deckScrub&&g_wheelMode==WheelMode::Jog)){
      if(apiScrubAmt&&apiPlayState&&(apiPlayState()&4)==0)
        for(const auto& t:ticks)apiScrubAmt((double)std::clamp(t.delta,-8,8));
      return;
    }
    if(wheelItemMode(g_wheelMode)){
      int steps=0;for(const auto& t:ticks)steps+=std::clamp(t.delta,-8,8);
      // Deliberately use precise non-accelerated steps for destructive edits.
      struct Internal {Internal(){g_wheelInternal=true;}~Internal(){g_wheelInternal=false;}} internal;
      applyWheelItems(g_wheelMode,std::clamp(steps,-32,32));return;
    }
    if(g_wheelMode==WheelMode::Select&&!stoppedForJog())return;
    if(g_wheelMode==WheelMode::Select&&isAltMomentary()){
      resetJogAcceleration();
      int steps=0;for(const auto& t:ticks)steps+=std::clamp(t.delta,-8,8);
      wheelSelectVertical(std::clamp(steps,-32,32));return;
    }
    // Do not replace native transport/scrub behavior while playing, paused or recording.
    if(!stoppedForJog()||!apiJogCursor||!apiJogLocate||!apiJogZoom||!apiJogToggle||!apiJogCommand){
      resetJogAcceleration();
      for(const auto& t:ticks)if(apiScrubAmt)apiScrubAmt((double)t.delta);
      return;
    }
    const int snap=apiJogToggle(JogSnapAction)==1?1:0;
    const double now=(double)GetTickCount64();
    const double elapsed=lastJogBatch>=0?now-lastJogBatch:80.0;
    const double fallbackInterval=std::clamp(elapsed/(double)ticks.size(),4.0,200.0);
    int steps=0;
    for(size_t i=0;i<ticks.size();++i){
      const auto& t=ticks[i];
      const int direction=t.delta>0?1:-1;
      // Input MIDI frame offsets use 1/1024000-second units. Relative offsets
      // within this buffer preserve event timing even when Run() delivers a burst.
      const double offsetMs=((double)t.offset-(double)ticks.back().offset)/1024.0;
      double eventTime=now+std::clamp(offsetMs,-250.0,0.0);
      if(i&&eventTime<=lastJogTime)eventTime=lastJogTime+fallbackInterval;
      double dt=lastJogTime>=0?eventTime-lastJogTime:200.0;
      if(i==0&&dt<=0.0)dt=fallbackInterval;
      const bool reset=lastJogTime<0||elapsed>180.0||dt>180.0||direction!=lastJogDirection||snap!=lastJogSnap;
      if(reset)jogInterval=80.0;
      else jogInterval=0.55*jogInterval+0.45*std::clamp(dt,4.0,180.0);
      // Slow turns are one grid division or two screen pixels per detent.
      // Smooth the rate, not the cursor, and reset acceleration immediately on reversal.
      const int multiplier=reset?1:jogInterval>=45.0?1:jogInterval>=27.0?2:jogInterval>=17.0?3:jogInterval>=10.0?5:8;
      steps+=direction*std::clamp(std::abs(t.delta),1,8)*multiplier;
      lastJogTime=eventTime;lastJogDirection=direction;lastJogSnap=snap;
    }
    // Never let inferred timing from a burst run ahead of real wall time.
    lastJogTime=now;lastJogBatch=now;
    if(!steps)return;
    const double before=apiJogCursor(nullptr);
    double start=0,end=0;if(apiJogArrange)apiJogArrange(nullptr,false,0,0,&start,&end);
    bool moved=false;
    {
      JogRefreshScope refresh;
      if(snap){
        const int action=steps>0?JogGridRight:JogGridLeft;
        // Use REAPER's own grid navigation (tempo, timecode, swing, visible grid).
        for(int i=0,n=std::abs(steps);i<n;++i){
          const double p=apiJogCursor(nullptr);
          apiJogCommand(action,0);
          if(apiJogCursor(nullptr)==p)break;
        }
      }else{
        const double zoom=apiJogZoom();
        if(std::isfinite(zoom)&&zoom>0.0){
          const double target=std::max(0.0,before+steps*2.0/zoom);
          if(target!=before)apiJogLocate(nullptr,target,!g_stationaryCursor||!apiJogArrange,false);
        }
      }
      const double after=apiJogCursor(nullptr);
      moved=after!=before;
      if(moved)centerJogView(after,end-start);
    }
    if(moved&&apiJogUpdateArrange)apiJogUpdateArrange();
    if(moved&&g_wheelMode==WheelMode::Select&&g_wheelRangeTool)updateWheelRange(apiJogCursor(nullptr));
    else if(moved&&(g_wheelMode==WheelMode::Select||(g_wheelMode==WheelMode::Jog&&g_wheelAutoSelect)))selectWheelObjects();
  }
  char configString[80]{};
  static std::string field(const std::string& text){
    std::string v;
    for(unsigned char c:text){
      if(v.size()>=7)break;
      v.push_back(c>=32&&c<127?(char)c:'?');
    }
    while(v.size()<7)v.push_back(' ');
    return v;
  }
  static std::string modeText(int mode){
    switch(mode){
      case 0:return "Off";
      case 1:return "Read";
      case 2:return "Touch";
      case 3:return "Write";
      case 4:return "Latch";
      case 5:return "Preview";
      default:return "Off";
    }
  }
  static int toFader(double vol){
    if(!apiDB2Slider)return 0;
    double db=vol<=0?-150.0:20.0*std::log10(vol);
    double slider=apiDB2Slider(db);
    return std::clamp((int)std::lround(slider*16383.0/1000.0),0,16383);
  }
  static double fromFader(int v){
    if(!apiSlider2DB)return 1.;
    if(v==0)return 0.;
    return std::pow(10.0,apiSlider2DB(v*1000.0/16383.0)/20.0);
  }
  static std::string levelText(double vol){
    if(vol<=0)return "-inf";
    double db=20.0*std::log10(vol);
    char buf[24]{};
    std::snprintf(buf,sizeof(buf),"%+.1fdB",db);
    return buf;
  }
  void sendLCD(int unit,int row,int strip,const std::string& wanted){
    Unit &u=units[unit];
    if(!u.output)return;
    const std::string value=field(wanted);
    if(u.lcd[row][strip]==value)return;
    u.lcd[row][strip]=value;
    // 67 15 13 addresses ONLY the Icon lower LCD; 56 chars per row.
    unsigned char data[16]{0xF0,0x00,0x00,0x67,0x15,0x13,
                            (unsigned char)(row*56+strip*7)};
    std::memcpy(data+7,value.data(),7);
    data[14]=0xF7;
    // Variable-length MIDI_event_t payload, 4-byte aligned.
    const size_t bytes=offsetof(MIDI_event_t,midi_message)+15;
    std::vector<unsigned int> storage((bytes+sizeof(unsigned int)-1)/sizeof(unsigned int));
    auto *event=reinterpret_cast<MIDI_event_t*>(storage.data());
    event->frame_offset=0;event->size=15;
    std::memcpy(event->midi_message,data,15);
    u.output->SendMsg(event,-1);
  }
  void light(int unit,int strip,int column,int note,bool on){
    Unit &u=units[unit];
    if(!u.output)return;
    int v=on?127:0;
    if(u.lastLights[strip][column]==v)return;
    u.lastLights[strip][column]=v;
    u.output->Send(0x90,(unsigned char)note,(unsigned char)v,-1);
  }
  void resetUnit(int unit){
    Unit &u=units[unit];
    if(!u.output)return;
    // Clear both lines of the QCon-specific lower LCD. Bypass the value
    // cache: shutdown should blank hardware even if its state differs.
    for(int row=0;row<2;++row)for(int strip=0;strip<8;++strip){
      u.lcd[row][strip].clear();
      sendLCD(unit,row,strip,"");
    }
    // Clear the primary 56-character MCU scribble strip as well as the
    // QCon-specific secondary LCD (handled above). MCU display SysEx:
    // F0 00 00 66 <device> 12 <offset> <56 chars> F7.
    // Device 0x15 matches the existing QCon MCU reset profile.
    {
      unsigned char blank[64]{0xF0,0x00,0x00,0x66,0x15,0x12,0x00};
      std::memset(blank+7,' ',56);
      blank[63]=0xF7;
      const size_t bytes=offsetof(MIDI_event_t,midi_message)+sizeof(blank);
      std::vector<unsigned int> storage((bytes+3)/4);
      auto* event=reinterpret_cast<MIDI_event_t*>(storage.data());
      event->frame_offset=0;event->size=(int)sizeof(blank);
      std::memcpy(event->midi_message,blank,sizeof(blank));
      u.output->SendMsg(event,-1);
    }
    // Explicit standard MCU LED, VPOT and fader neutralization provides
    // a reliable offline state even if QCon firmware ignores MCU Reset.
    for(int note=0;note<=0x73;++note)
      u.output->Send(0x90,(unsigned char)note,0,-1);
    for(int strip=0;strip<8;++strip){
      u.output->Send(0xB0,(unsigned char)(0x30+strip),0,-1);
      u.output->Send((unsigned char)(0xE0+strip),0,0,-1);
    }
    // MCU seven-segment time display / assignment display characters.
    for(int cc=0x40;cc<=0x49;++cc)
      u.output->Send(0xB0,(unsigned char)cc,0,-1);
    // Standard MCU reset command; the QCon may or may not implement it.
    // Explicit clear messages above are sent first for compatibility.
    const unsigned char reset[]{0xF0,0x00,0x00,0x66,0x15,0x63,0xF7};
    const size_t bytes=offsetof(MIDI_event_t,midi_message)+sizeof(reset);
    std::vector<unsigned int> storage((bytes+sizeof(unsigned int)-1)/sizeof(unsigned int));
    auto* event=reinterpret_cast<MIDI_event_t*>(storage.data());
    event->frame_offset=0;event->size=(int)sizeof(reset);
    std::memcpy(event->midi_message,reset,sizeof(reset));
    u.output->SendMsg(event,-1);
  }
  void resetTransport(){
    if(!transportOutput)return;
    // The Artist Transport uses its own MCU MIDI output. Reset it before
    // closing the MIDI port, independently from both QCon consoles.
    // Clear every channel-zero MCU note including transport/modifier LEDs.
    for(int note=0;note<=0x7F;++note)
      transportOutput->Send(0x90,(unsigned char)note,0,-1);
    // Clear any MCU display/assignment and VPOT LED-ring CC feedback.
    for(int cc=0x30;cc<=0x49;++cc)
      transportOutput->Send(0xB0,(unsigned char)cc,0,-1);
    // The standard MCU reset command is harmless if unsupported by the
    // Artist Transport firmware / EuControl's MCU translation.
    const unsigned char reset[]{0xF0,0x00,0x00,0x66,0x14,0x63,0xF7};
    const size_t bytes=offsetof(MIDI_event_t,midi_message)+sizeof(reset);
    std::vector<unsigned int> storage((bytes+sizeof(unsigned int)-1)/sizeof(unsigned int));
    auto* message=reinterpret_cast<MIDI_event_t*>(storage.data());
    message->frame_offset=0;message->size=(int)sizeof(reset);
    std::memcpy(message->midi_message,reset,sizeof(reset));
    transportOutput->SendMsg(message,-1);
    for(int &led:transportLEDs)led=-1;
  }
  static void syncKnobsetLEDs(midi_Output* output,int (&cache)[18],int unit){
    if(!output){for(int& v:cache)v=-1;return;}
    for(int i=0;i<18;++i){
      const int note=i==17?0x31:i==16?0x30:i==15?0x32:i==14?0x33:i<6?0x28+i:0x36+i-6;
      const int value=unit==-1&&note>=0x36&&note<=0x3b?ReaVoDeckHost::fixedLED(note):knobsetLED(note,unit);
      if(cache[i]!=value){output->Send(0x90,(unsigned char)note,(unsigned char)value,-1);cache[i]=value;}
    }
  }
  void sync(){
    if(!g_perfFeedback)return;
    PerfScope perf(PerfFeedback);
    std::unique_ptr<RenderCacheScope> flipCache;if(g_flip)flipCache=std::make_unique<RenderCacheScope>();
    // Read the global override once for both QCon banks. Global mode 5 is bypass,
    // unlike per-track mode 5 (Latch Preview).
    const int globalAuto=AutomationPanel::currentMode();
    // Shared ALT indicator, cached to avoid MIDI floods.
    for(int unit=0;unit<2;++unit){
      Unit &u=units[unit];
      syncKnobsetLEDs(u.output,u.lastKnobsetLED,unit);
      if(!u.output){u.lastAlt=u.lastShift=u.lastCtrl=-1;for(auto& v:u.extraTransportLED)v=-1;for(auto& v:u.seekLED)v=-1;continue;}
      for(int i=0;i<2;++i){const int v=g_seekDirection==(i?1:-1)?127:0;if(u.seekLED[i]!=v){u.output->Send(0x90,(unsigned char)(0x5B+i),(unsigned char)v,-1);u.seekLED[i]=v;}}
      for(int i=0;i<ExtraCount;++i){const int v=extraTransportOn(i)?127:0;if(u.extraTransportLED[i]!=v){u.output->Send(0x90,(unsigned char)extraTransportNotes[i],(unsigned char)v,-1);u.extraTransportLED[i]=v;}}
      const int alt=isAltHeld()?127:0;
      if(u.lastAlt!=alt){u.output->Send(0x90,0x49,(unsigned char)alt,-1);u.lastAlt=alt;}
      const int shift=isShiftHeld()?127:0;
      if(u.lastShift!=shift){u.output->Send(0x90,0x46,(unsigned char)shift,-1);u.lastShift=shift;}
      const int ctrl=isCtrlHeld()?127:0;
      if(u.lastCtrl!=ctrl){u.output->Send(0x90,0x48,(unsigned char)ctrl,-1);u.lastCtrl=ctrl;}
      for(int strip=0;strip<8;++strip){
        const auto selectorMode=evoActiveMode(unit);
        const bool selectorOn=strip==0?evoButtons.blue():strip==7?isAltHeld():EvoSelectors::buttonForMode(selectorMode)==strip;
        light(unit,strip,0,strip,selectorOn);
        MediaTrack* t=trackAt(g_bank+unit*8+strip);
        const auto binding=g_flip?flipBinding(unit,strip):FlipBinding{};
        if(!t){
          sendLCD(unit,0,strip,g_flip&&binding.valid()?"FLIP":"");
          sendLCD(unit,1,strip,g_flip&&binding.valid()?(u.touched[strip]?flipValue(binding):binding.title):"");
          for(int c=1;c<4;++c)light(unit,strip,c,
              (c==0?0:c==1?8:c==2?16:24)+strip,false);
          // Explicitly park a banked-out QCon fader at the bottom.
          // Send only on transition, so we do not flood the MIDI port.
          const int value=g_flip&&binding.valid()?(int)std::lround(flipNorm(binding)*16383.):0;
          if(!u.touched[strip]&&u.lastFader[strip]!=value){
            u.lastFader[strip]=value;
            u.output->Send((unsigned char)(0xE0+strip),(unsigned char)(value&127),(unsigned char)((value>>7)&127),-1);
          }
          continue;
        }
        const int trackMode=apiGetAutoMode?apiGetAutoMode(t):0;
        const bool bypass=globalAuto==5;
        const int mode=globalAuto<0?trackMode:globalAuto==6?5:globalAuto;
        const double vol=surfaceVolume(t);
        sendLCD(unit,0,strip,g_flip?"FLIP":bypass?"Bypass":modeText(mode));
        sendLCD(unit,1,strip,g_flip?(u.touched[strip]?flipValue(binding):binding.valid()?binding.title:"--"):u.touched[strip]?levelText(vol):trackName(t,g_bank+unit*8+strip));
        light(unit,strip,1,8+strip,apiGetVal&&apiGetVal(t,"I_SOLO")>0.5);
        light(unit,strip,2,16+strip,apiGetVal&&apiGetVal(t,"B_MUTE")>0.5);
        light(unit,strip,3,24+strip,apiGetVal&&apiGetVal(t,"I_SELECTED")>0.5);
        const int value=g_flip?(int)std::lround(flipNorm(binding)*16383.):toFader(vol);
        if(!u.touched[strip]&&u.lastFader[strip]!=value){
          u.lastFader[strip]=value;
          u.output->Send((unsigned char)(0xE0+strip),
                         (unsigned char)(value&127),(unsigned char)((value>>7)&127),-1);
        }
      }
    }
  }
  void applyAltTouchUnity(int unit,int strip){
    if(g_flip||unit<0||unit>=2||strip<0||strip>=8||!isAltMomentary())return;
    Unit &u=units[unit];
    if(!u.touched[strip]||u.altTouchUnity[strip]||u.blockedTouch[strip])return;
    MediaTrack* track=trackAt(g_bank+unit*8+strip);
    if(!track)return; // Never operate on an unassigned strip
    // Use the direct track-value API: CSurf_OnVolumeChange returns a
    // calculated surface volume, and needn't commit it by itself.
    // D_VOL is linear gain, so exactly 1.0 is 0.0 dB.
    if(!apiSetVal||!apiSetVal(track,"D_VOL",1.0))return;
    markAltUsed();
    u.altTouchUnity[strip]=true;
    u.lastFader[strip]=-1; // Force motor reposition when touch releases
    OutputDebugStringA("[ReaNuage] ALT+fader touch: D_VOL=1.0 (unity)\\n");
    for(HWND w:g_windows)if(w)InvalidateRect(w,nullptr,FALSE);
  }
  void bankBy(int amount){
    // Explicit banking takes precedence over a queued selection follow.
    g_pendingSelectionBank.set(nullptr);
    resetSelectDoublePress();
    refreshMixerTracks(true);
    const int count=surfaceTrackCount();
    g_bank=std::clamp(g_bank+amount,0,std::max(0,count-1));
    for(auto &u:units)for(int i=0;i<8;++i){
      u.lastFader[i]=-1;
      u.touched[i]=false;
      u.altTouchUnity[i]=false;u.flipTouch[i]=FlipBinding{};u.blockedTouch[i]=false;
    }
    reconcileChannelSettings();
    if(g_routeMenu.open&&!routeMenuValid())closeRouteMenu();
    sync();
    for(HWND w:g_windows)if(w)InvalidateRect(w,nullptr,FALSE);
  }
  bool followTrackSelection(){
    if(!g_bankFollowsSelection){g_pendingSelectionBank.set(nullptr);return false;}
    MediaTrack* tr=g_pendingSelectionBank.get();
    if(!trackIsSelected(tr)){g_pendingSelectionBank.set(nullptr);return false;}
    // Never move a motor bank out from under a touched fader. Consume the
    // latest selection only after the MIDI batch has processed releases.
    for(const auto& u:units)for(bool touched:u.touched)if(touched)return false;
    refreshMixerTracks(true);
    const int index=mixerSelectionIndex(tr);
    g_pendingSelectionBank.set(nullptr);
    // Hidden tracks are intentionally not revealed; the MCP is authoritative.
    if(index<0||(index>=g_bank&&index<g_bank+16))return false;
    const int next=(index/16)*16;
    finishEQDrag();closeRouteMenu();
    bankBy(next-g_bank);
    return true;
  }
  void transportLight(int slot,int note,bool enabled){
    if(!transportOutput)return;
    const int value=enabled?127:0;
    if(transportLEDs[slot]==value)return;
    transportLEDs[slot]=value;
    transportOutput->Send(0x90,(unsigned char)note,(unsigned char)value,-1);
  }
  void syncTransport(){
    if(!g_perfFeedback)return;
    PerfScope perf(PerfFeedback);
    syncKnobsetLEDs(transportOutput,transportKnobsetLED,-1);
    if(!transportOutput)return;
    const int ctrl=isCtrlHeld()?127:0,shift=isShiftHeld()?127:0;
    if(transportLastCtrl!=ctrl){transportOutput->Send(0x90,0x48,(unsigned char)ctrl,-1);transportLastCtrl=ctrl;}
    if(transportLastShift!=shift){transportOutput->Send(0x90,0x46,(unsigned char)shift,-1);transportLastShift=shift;}
    const int state=apiPlayState?apiPlayState():0;
    transportLight(0,0x56,apiRepeat&&apiRepeat(-1)!=0);
    transportLight(1,0x5D,(state&1)==0&&!g_seekDirection);
    transportLight(2,0x5E,(state&1)!=0);
    transportLight(3,0x5F,(state&4)!=0);
    transportLight(4,MCUZoomNote,g_wheelMode==WheelMode::Zoom);
    for(int i=0;i<ExtraCount;++i)transportLight(5+i,extraTransportNotes[i],extraTransportOn(i));
    transportLight(5+ExtraCount,MCUScrubNote,g_wheelMode==WheelMode::Select);
    transportLight(6+ExtraCount,0x5B,g_seekDirection<0);
    transportLight(7+ExtraCount,0x5C,g_seekDirection>0);
  }
  void processTransport(const MIDI_event_t* event){
    if(!event||event->size<3)return;
    const unsigned char* msg=event->midi_message;
    const int status=msg[0]&0xF0;
    if((msg[0]&0x0F)==1){CRRemote::midi(event);return;}
    if((msg[0]&0x0F)==0&&(status==0x90||status==0x80)&&ReaVoDeckHost::fixedKey(msg[1],status==0x90&&msg[2]!=0)){resetJogAcceleration();return;}
    if((status==0x90||status==0x80)&&msg[1]==MCUScrubNote){
      // SCRUB invokes the same Select toggle as the native keyboard action.
      if(status==0x90&&msg[2]!=0){
        markAltUsed();
        finishWheelUndo();
        activateWheelSelect();
        resetJogAcceleration();
        transportLight(4,MCUZoomNote,g_wheelMode==WheelMode::Zoom);
        transportLight(5+ExtraCount,MCUScrubNote,g_wheelMode==WheelMode::Select);
      }
      return;
    }
    if((status==0x90||status==0x80)&&msg[1]==MCUZoomNote){
      const bool down=status==0x90&&msg[2]!=0;
      if(down&&!jogZoomHeld){
        markAltUsed();
        jogZoomHeld=true;jogZoomUsed=false;jogZoomDownAt=GetTickCount();
        jogZoomPrevious=g_wheelMode;
        setWheelMode(g_wheelMode==WheelMode::Zoom?WheelMode::Jog:WheelMode::Zoom);
        jogZoomPressRevision=g_wheelRevision;
        resetJogAcceleration();
      }else if(!down&&jogZoomHeld){
        // A short tap latches; holding and turning (or a long hold)
        // restores the previous mode on release, as on the Nuage Master.
        // A keyboard/MFD action issued while Zoom is held takes precedence.
        if(jogZoomPressRevision==g_wheelRevision&&(jogZoomUsed||GetTickCount()-jogZoomDownAt>=JogZoomHoldMs))setWheelMode(jogZoomPrevious);
        jogZoomHeld=false;jogZoomUsed=false;resetJogAcceleration();
      }
      transportLight(4,MCUZoomNote,g_wheelMode==WheelMode::Zoom);
      return;
    }
    if(processGlobalMCU(2,event))return;
    // Run() batches contiguous jog events before entering this handler.
    if(decodeJog(event)){applyJogBatch({{decodeJog(event),event->frame_offset}});return;}
    if(status!=0x90&&status!=0x80)return;
    if(status==0x80||msg[2]==0)return;
    switch(msg[1]){
      case 0x56: if(apiRepeat)apiRepeat(apiRepeat(-1)?0:1);break;
      // REW, FF, STOP, PLAY and REC are handled by processGlobalMCU.
      default:break;
    }
  }
  void changeEncoder(int unit,int strip,int ticks){
    if(!ticks)return;
    markAltUsed();
    if(PluginEdit::active(unit)){PluginEdit::turn(unit,strip,ticks);return;}
    if(g_routeMenu.open){
      if(g_routeMenu.panel==unit&&g_routeMenu.strip==strip)moveRouteMenu(ticks);
      return;
    }
    if(g_flip){
      MediaTrack* tr=trackAt(g_bank+unit*8+strip);
      if(tr&&apiGetVal&&apiVolumeChange){
        const double vol=surfaceVolume(tr),db=vol<=0?-90.:ampDB(vol);
        const double next=std::clamp(db+ticks*(isShiftHeld()?.1:.5),-90.,12.);
        qVolume(tr,next<=-90.?0.:std::pow(10.,next/20.),false);
        redrawNuageRacks();
      }
      return;
    }
    if(unitFocused(unit)){turnFocus(unit,strip,ticks);return;}
    if(g_vcaMode){
      if(g_vcaPage==0){openNuageRack(RackVCA);openVCAMenu(unit,strip);if(g_routeMenu.open)moveRouteMenu(ticks);}
      return;
    }
    if(g_insertMode){
      openNuageRack(RackInserts);openInsertMenu(unit,strip,g_insertPage);if(g_routeMenu.open)moveRouteMenu(ticks);return;
    }
    if(g_rackPreviewMode)return;
    if(g_routingMode){if(g_routingPage==1){openVCAMenu(unit,strip);if(g_routeMenu.open)moveRouteMenu(ticks);}else changePath(trackAt(g_bank+unit*8+strip),ticks);redrawNuageRacks();return;}
    const int index=unit*8+strip;
    MediaTrack* track=trackAt(g_bank+index);
    if(!track)return;
    if(g_stripMode){
      changeInlineStrip(track,ticks);
    }else if(g_auxMode){
      changeAuxEncoder(track,ticks);
    }else if(g_filterMode){
      changeInlinePre(track,ticks);
    }else if(g_eqMode){
      changeInlineEQ(track,unit,strip,ticks);
    }else if(g_panMode){
      const int fx=surroundPanFX(track);
      stepPanParameter(track,fx,g_panPage,isAltHeld()?1:0,ticks);
    }
    for(HWND w:g_windows)if(w)InvalidateRect(w,nullptr,FALSE);
  }
  // These commands are surface-global, regardless of which MIDI port
  // received them. Only strip-specific notes use a QCon unit index.
  bool processGlobalMCU(int source,const MIDI_event_t* event){
    if(!event||event->size<3)return false;
    const unsigned char* m=event->midi_message;
    const int kind=m[0]&0xF0;
    if(kind!=0x90&&kind!=0x80)return false;
    const bool down=kind==0x90&&m[2]!=0;
    const int note=m[1];
    if((m[0]&0x0F)==0&&source>=0&&source<3&&note>=0x5B&&note<=0x5F){
      // Artist Transport may deliver a press without a matching release.
      // Dispatch every nonzero Note On; both styles of Note Off are ignored.
      // Seek latches/clears on a press, never on the physical release.
      if(!down)return true;
      if(note==0x5B||note==0x5C)toggleTransportSeek(note==0x5B?-1:1);
      else{
        cancelTransportSeek();
        if(note==0x5D&&apiStop){AutomationPanel::beforeStop();apiStop();}
        else if(note==0x5E&&apiPlay)apiPlay();
        else if(note==0x5F&&apiRecord)apiRecord();
      }
      return true;
    }
    if(handleExtraTransportNote(note,down)){if(down)markAltUsed();return true;}
    if(note==0x46){ // Standard MCU SHIFT, shared momentary modifier.
      if(source>=0&&source<3)g_shiftHeld[source]=down;
      if(down)markAltUsed();
      redrawNuageRacks();return true;
    }
    if(note==0x48){ // Standard MCU CONTROL, momentary and shared across ports.
      if(source>=0&&source<3)g_ctrlHeld[source]=down;
      if(down)markAltUsed();
      return true;
    }
    if(note==0x49){
      if(source<0||source>=3)return true;
      if(down&&!g_altHeld[source]){
        const bool alreadyPhysical=isAltPhysical();
        if(alreadyPhysical)markAltUsed();
        g_altHeld[source]=true;g_altStart[source]=GetTickCount();
        g_altUsed[source]=alreadyPhysical||g_keyboardMods.alt;
        // Unity reset remains a momentary hold chord, never a latched action.
        if(!alreadyPhysical)
          for(int u=0;u<2;++u)
            for(int strip=0;strip<8;++strip)applyAltTouchUnity(u,strip);
      }else if(!down&&g_altHeld[source]){
        const bool tap=!g_altUsed[source]&&GetTickCount()-g_altStart[source]<AltTapMs;
        g_altHeld[source]=false;
        if(tap&&!isAltMomentary())g_altLatched=!g_altLatched;
      }
      redrawNuageRacks();
      return true;
    }
    if(down)markAltUsed();
    const int editor=PluginEdit::target(source);
    if(editor>=0&&note==0x33){
      if(down){if(isShiftHeld())PluginEdit::editor(editor);else PluginEdit::close(editor,true);}
      return true;
    }
    if(note==0x32){ // Standard MCU FLIP
      if(down){
        for(int u=0;u<2;++u)PluginEdit::close(u,true);
        finishEQDrag();closeRouteMenu();g_flip=!g_flip;
        for(auto& u:units)for(int i=0;i<8;++i){
          u.lastFader[i]=-1;u.altTouchUnity[i]=false;
          u.blockedTouch[i]=u.touched[i];u.flipTouch[i]=FlipBinding{};
        }
        sync();syncTransport();redrawNuageRacks();
      }
      return true;
    }
    if(note==0x33){ // Steinberg MCU EDIT (Global View on stock MCU overlay)
      if(down){resetSelectDoublePress();finishEQDrag();closeRouteMenu();refreshMixerTracks(true);toggleChannelFocus();}
      return true;
    }
    if(note>=0x36&&note<=0x3D){
      if(down){
        if(g_eqDrag.hwnd)finishEQDrag();
        if(g_routeMenu.open)closeRouteMenu();
        selectKnobsetPage(note-0x36,source);
      }
      return true;
    }
    if(down&&note>=0x2E&&note<=0x31&&g_eqDrag.hwnd)finishEQDrag();
    if(down&&g_routeMenu.open&&((note>=0x2E&&note<=0x31)))closeRouteMenu();
    if(note>=0x28&&note<=0x2D){
      return true; // EVO assignment lives on the REC row.
    }else if(note==0x30||note==0x31){
      if(down){const int delta=note==0x30?-1:1;if(!stepKnobsetPage(delta,source)&&!g_rackPreviewMode)bankBy(delta);}
    }else if(note==0x2E||note==0x2F){
      if(down){const int step=isAltMomentary()?1:8;bankBy(note==0x2E?-step:step);}
    }else return false;
    if(down)for(HWND w:g_windows)if(w)InvalidateRect(w,nullptr,FALSE);
    return true;
  }
  // Nuage Master Edit (MIDI ch 7) and Jog Wheel (ch 8).
  // Use the existing wheel/selection functions, not a second editing engine.
  static constexpr int DeckAutoScrollAction=40036;
  void deckEditSync(){
    deckLight(6,0,!g_wheelRangeTool);deckLight(6,1,g_wheelRangeTool);
    deckLight(6,2,g_wheelMode==WheelMode::Move);
    for(int n=3;n<=5;++n)deckLight(6,n,false);
    deckLight(6,6,apiJogToggle&&apiJogToggle(JogSnapAction)==1);
    deckLight(6,7,apiJogToggle&&apiJogToggle(DeckAutoScrollAction)==1);
    deckLight(6,8,g_wheelAutoSelect);
    deckLight(7,0,g_wheelMode==WheelMode::Shuttle);
    deckLight(7,1,g_wheelMode==WheelMode::Scroll);
    deckLight(7,2,g_wheelMode==WheelMode::Shuttle||(deckScrub&&g_wheelMode==WheelMode::Jog));
    deckLight(7,3,g_wheelMode==WheelMode::Select);
    deckLight(7,4,g_wheelMode==WheelMode::Zoom);
    deckLight(7,5,g_wheelMode==WheelMode::FadeIn);
    deckLight(7,6,g_wheelMode==WheelMode::Volume);
    deckLight(7,7,g_wheelMode==WheelMode::FadeOut);
    deckLight(7,8,g_wheelMode==WheelMode::TrimHead);
    deckLight(7,9,false);deckLight(7,10,g_wheelMode==WheelMode::TrimTail);
    deckLight(7,11,quickZoomActive());
    deckLight(7,12,false);deckLight(7,13,false);
  }
  void deckWheelModeButton(int id,WheelMode mode,bool down){
    if(down){
      // A tap latches; holding restores the previous wheel mode on release.
      // Finish the previous press logically if a second selector supersedes it.
      markAltUsed();finishWheelUndo();
      deckWheelHeld=id;deckWheelPrevious=g_wheelMode;
      deckWheelUsed=false;deckWheelDownAt=GetTickCount();
      setWheelMode(g_wheelMode==mode?WheelMode::Jog:mode);
      deckWheelRevision=g_wheelRevision;resetJogAcceleration();
    }else if(deckWheelHeld==id){
      if(deckWheelRevision==g_wheelRevision&&
          (deckWheelUsed||GetTickCount()-deckWheelDownAt>=JogZoomHoldMs)){
        // An active range selection cannot be reconstructed after a mode
        // switch: do not restore a Select mode whose range was finalized.
        setWheelMode(deckWheelPrevious==WheelMode::Select?WheelMode::Jog:deckWheelPrevious);
      }
      deckWheelHeld=-1;deckWheelUsed=false;resetJogAcceleration();
    }
  }
  void deckEditProcess(int ch,int n,bool down){
    if(ch==6&&n==2){deckWheelModeButton(128+n,WheelMode::Move,down);return;}
    if(ch==7){
      switch(n){
        case 0:deckWheelModeButton(n,WheelMode::Shuttle,down);return;
        case 1:deckWheelModeButton(n,WheelMode::Scroll,down);return;
        case 4:deckWheelModeButton(n,WheelMode::Zoom,down);return;
        case 5:deckWheelModeButton(n,WheelMode::FadeIn,down);return;
        case 6:deckWheelModeButton(n,WheelMode::Volume,down);return;
        case 7:deckWheelModeButton(n,WheelMode::FadeOut,down);return;
        case 8:deckWheelModeButton(n,WheelMode::TrimHead,down);return;
        case 10:deckWheelModeButton(n,WheelMode::TrimTail,down);return;
        case 12:case 13:
          if(down){resetJogAcceleration();applyJogBatch({{n==12?-1:1,0}});}
          return;
      }
    }
    if(!down)return;
    markAltUsed();finishWheelUndo();
    if(ch==6){
      switch(n){
        case 0:setWheelSelectionTool(false);break;
        case 1:setWheelSelectionTool(true);break;
        // Native main-section clipboard actions, including REAPER's
        // existing item/track/envelope focus and razor-edit behavior.
        case 3:if(apiJogCommand)apiJogCommand(40059,0);break;
        case 4:if(apiJogCommand)apiJogCommand(40057,0);break;
        case 5:if(apiJogCommand)apiJogCommand(40058,0);break;
        case 6:if(apiJogCommand)apiJogCommand(JogSnapAction,0);break;
        case 7:if(apiJogCommand)apiJogCommand(DeckAutoScrollAction,0);break;
        case 8:toggleWheelAutoSelect();break;
      }
    }else if(ch==7){
      switch(n){
        case 2:
          if(apiScrubAmt&&apiPlayState&&(apiPlayState()&4)==0){
            if(g_wheelMode==WheelMode::Shuttle){setWheelMode(WheelMode::Jog);deckScrub=false;}
            else if(g_wheelMode!=WheelMode::Jog){setWheelMode(WheelMode::Jog);deckScrub=true;}
            else deckScrub=!deckScrub;
          }
          break;
        case 3:activateWheelSelect();break;
        case 9:splitWheelObjects();break;
        case 11:toggleQuickZoom();break;
      }
    }
    resetJogAcceleration();
  }
  void deckLight(int ch,int note,bool on){
    if(!deckOutput)return;
    int v=on?127:0;
    if(deckCache[ch][note]!=v){deckCache[ch][note]=v;deckOutput->Send(0x90+ch,note,v,-1);}
  }
  void deckInvalidate(){for(auto& row:deckCache)for(int& v:row)v=-1;}
  void deckSync(){
    if(!deckOutput)return;
    const int rack=unitFocused(g_focusOwner)?g_unitFocus[g_focusOwner].rack:currentInlineRack();
    const int editor=PluginEdit::target(-1);
    const int racks[]={RackVCA,RackPre,RackRouting,-1,RackSends,RackCues,RackInserts,RackStrip,RackEQ};
    auto k=activeKnobset(unitFocused(g_focusOwner)?g_focusOwner:-1);
    int pg=editor>=0?PluginEdit::current(editor):k.page?*k.page:0;
    int count=editor>=0?PluginEdit::count(editor):k.count;
    deckLight(0,0,editor<0&&g_openRack<0&&!g_channelSettings&&!g_panMode);
    deckLight(0,1,pg>0);deckLight(0,2,pg+1<count);
    for(int i=0;i<9;++i)deckLight(0,i+3,editor>=0?i==6:racks[i]==rack&&(i!=3||g_panMode||unitFocused(g_focusOwner)));
    for(int i=0;i<6;++i)deckLight(1,i,(g_channelTypes&(1u<<i))!=0);
    for(int i=0;i<5;++i)deckLight(1,6+i,g_channelAgent==i+1);
    deckLight(1,11,g_channelAllVisible);
    for(int i=0;i<8;++i)deckLight(2,i,false);
    deckLight(2,8,g_qLink);deckLight(2,9,false);deckLight(2,10,false);deckLight(2,11,false);
    deckLight(3,0,g_bank>0);deckLight(3,1,g_channelBankMode);deckLight(3,2,g_bank+1<surfaceTrackCount());
    const int aa[]={7,4,5,37,36,40,43,41,0};
    for(int i=0;i<9;++i)deckLight(4,i,AutomationPanel::state(AutomationPanel::actions[aa[i]].cmd)>0);
    if(CRNative::present()){
      const bool cr=CRLevels::ready();
      const bool states[]={CRLevels::dimOn(),CRLevels::muted(0),CRSources::selected(0)==1,CRLevels::referenceOn(),CRLevels::muted(1),CRLevels::allMuted()};
      for(int i=0;i<6;++i)deckLight(5,i,cr&&states[i]);
      deckLight(5,6,cr&&CRSpeakers::mask()!=0);deckLight(5,7,cr&&deckDownmix);deckLight(5,8,false);
      deckLight(5,20,cr&&CRLevels::muted(0));deckLight(5,21,cr&&CRLevels::muted(1));deckLight(5,22,cr&&deckDownmix);
      deckEditSync();return;
    }
    bool cr=CRRemote::ready();
    const char* names[]={"CR Dim","CR Main Mute","CR External Active","CR Reference","CR Phones Mute","CR Output Enable"};
    for(int i=0;i<6;++i)deckLight(5,i,cr&&CRRemote::on(names[i]));
    deckLight(5,6,cr&&CRRemote::soloMask()!=0);
    deckLight(5,7,cr&&deckDownmix);
    deckLight(5,8,false);
    deckLight(5,20,cr&&CRRemote::on("CR Main Mute"));deckLight(5,21,cr&&CRRemote::on("CR Phones Mute"));deckLight(5,22,cr&&deckDownmix);
    deckEditSync();
  }
  void deckProcess(MIDI_event_t* e){
    if(!e||e->size<3)return;
    int status=e->midi_message[0],ch=status&15,n=e->midi_message[1],v=e->midi_message[2];
    if(ch>=8||n>=128||v>=128)return;
    if((status&0xF0)==0xB0){
      if(ch!=5)return;
      int delta=(v&64)?-(v&63):(v&63);
      if(!delta)return;
      if(CRNative::present()){if(!CRLevels::ready())return;if(n==20||n==21)CRLevels::stepVolume(n-20,delta);else if(n==22){if(deckDownmix)CRLevels::stepFold(delta);else CRMonitors::step(delta);}redrawNuageRacks();return;}
      if(!CRRemote::ready())return;
      if(n==20||n==21){const char* p=CRRemote::levels[n-20];CRRemote::set(p,CRRemote::value(p)+std::clamp(delta,-8,8)/80.);}
      else if(n==22){
        if(!deckDownmix){int x=CRRemote::integer("CR Monitor",3);CRRemote::set("CR Monitor",std::clamp(x+(delta>0?1:-1),0,3)/3.);}
        else{int x=CRRemote::integer("CR Downmix Slot",3);for(int i=x+(delta>0?1:-1);i>=0&&i<4;i+=(delta>0?1:-1))if(CRRemote::integer("CR Downmix "+std::to_string(i+1)+" Format",10)){CRRemote::set("CR Downmix Slot",i/3.);break;}}
      }
      return;
    }
    if((status&0xF0)!=0x90&&(status&0xF0)!=0x80)return;
    bool down=(status&0xF0)==0x90&&v>0;
    if(deckHeld[ch][n]==down)return;
    deckHeld[ch][n]=down;
    if(ch==6||ch==7){deckEditProcess(ch,n,down);return;}
    if(ch==2&&n<8){
      if(down){deckPress[n]=GetTickCount();return;}
      bool save=GetTickCount()-deckPress[n]>=650;
      invokeChannelViewAction((save?210:200)+n);
      return;
    }
    if(!down)return;
    if(ch==0&&n<12){const int ops[]={20,18,19,21,22,23,24,25,26,27,28,29};virtualFaderControl(ops[n]);}
    else if(ch==1&&n<12){const int ops[]={70,71,72,73,74,75,76,77,78,45,ExpandOp,46};if(ops[n]>=0)virtualFaderControl(ops[n]);}
    else if(ch==2){if(n==8)qLinkAction(0);else if(n==10)virtualFaderControl(83);else if(n==11)virtualFaderControl(79);}
    else if(ch==3&&n<3)virtualFaderControl(80+n);
    else if(ch==4&&n<9){const int aa[]={7,4,5,37,36,40,43,41,0};if(n==8)AutomationPanel::show();else AutomationPanel::execute(n==6&&isAltHeld()?44:aa[n]);}
    else if(ch==5&&CRNative::present()){
      if(CRLevels::ready()){
        if(n==0)CRLevels::toggleDim();else if(n==1||n==20)CRLevels::toggleMute(0);
        else if(n==2)CRSources::chooseDestination(0,CRSources::selected(0)==1?0:1);
        else if(n==3){if(isAltHeld())CRLevels::configureReference();else CRLevels::toggleReference();}
        else if(n==4||n==21)CRLevels::toggleMute(1);else if(n==5)CRLevels::muteAll();
        else if(n==6)CRSpeakers::clear();
        else if(n==7||n==22)deckDownmix=!deckDownmix;
        redrawNuageRacks();
      }
    }
    else if(ch==5&&CRRemote::ready()){
      const char* names[]={"CR Dim","CR Main Mute","CR External Active","CR Reference","CR Phones Mute","CR Output Enable"};
      if(n<6)CRRemote::toggle(names[n]);
      else if(n==6)CRRemote::setMask(0);
      else if(n==7||n==22)deckDownmix=!deckDownmix;
      else if(n==8)MasterMFD::crInvoke(MasterMFD::CRBase+80);
      else if(n==20||n==21)CRRemote::toggle(CRRemote::mutes[n-20]);
    }
    if(ch==5&&n==127)deckInvalidate();
  }
  void virtualFaderControl(int op){
    finishEQDrag();closeRouteMenu();markAltUsed();
    if(op>=10000){bankBy(op-10000-g_bank);return;}
    if(op>=0&&op<16)selectKnobsetAbsolutePage(op);
    else if(op==18||op==19)stepKnobsetPage(op==18?-1:1);
    else if(op==20){const int editor=PluginEdit::target(-1);if(editor>=0)PluginEdit::close(editor,true);openNuageRack(-1);}
    else if(op>=21&&op<=29){
      const int racks[]={RackVCA,RackPre,RackRouting,-1,RackSends,RackCues,RackInserts,RackStrip,RackEQ};
      const int notes[]={0x2D,0x28,0x28,0x2A,0x29,0x29,0x2B,0x2D,0x2C};
      if(!RackBypass::shortcut(racks[op-21]))assignSurfaceRack(racks[op-21],notes[op-21]);
    }else if(op==31){const int editor=PluginEdit::target(-1);if(editor>=0){if(isShiftHeld())PluginEdit::editor(editor);else PluginEdit::close(editor,true);}else{resetSelectDoublePress();toggleChannelFocus();}}
    else if(op==84||op==85)PluginEdit::choose(op-84);
    else if(op==32){
      for(int u=0;u<2;++u)PluginEdit::close(u,true);
      g_flip=!g_flip;
      for(auto& u:units)for(int i=0;i<8;++i){u.lastFader[i]=-1;u.altTouchUnity[i]=false;u.blockedTouch[i]=u.touched[i];u.flipTouch[i]=FlipBinding{};}
    }else if(op==33)g_altLatched=!g_altLatched;
    else if(op==45||op==46||op==ExpandOp||(op>=70&&op<=79)||(op>=160&&op<166)||(op>=170&&op<176)){
      const int target=channelViewApply(op);
      if(target>=0)bankBy(target-g_bank);
    }
     else if(op==83)channelLinkSelected();
     else if(op==81)g_channelBankMode=!g_channelBankMode;
     else if(op==80||op==82)bankBy((op==80?-1:1)*(g_channelBankMode&&!isAltHeld()?8:1));
    else if(op>=47&&op<=52){
      const int step=op==47?-8:op==48?-1:op==49?1:op==50?8:op==51?-g_bank:std::max(0,surfaceTrackCount()-16)-g_bank;
      bankBy(step);
    }
    sync();syncTransport();redrawNuageRacks();refreshChannelViewActionFeedback();
  }
  void selectStrip(int unit,int strip){
    const int target=g_bank+unit*8+strip;
    MediaTrack* track=trackAt(target);
    if(!routeValid(track)||!apiGetVal)return;
    if(evoButtons.blue()){
      if(isControlRoomTrack(track))return;
      resetSelectDoublePress();finishEQDrag();closeRouteMenu();
      auto& f=g_unitFocus[unit];
      if(f.active&&unitFocusTrack(unit)==track){f=UnitFocus{};if(g_focusOwner==unit)g_focusOwner=unitFocused(1-unit)?1-unit:-1;}
      else{f=UnitFocus{};f.active=true;f.rack=currentInlineRack();setUnitFocusTrack(unit,track);g_focusOwner=unit;}
      g_channelSettings=false;redrawNuageRacks();return;
    }
    if(isAltHeld()){resetSelectDoublePress();if(apiGetAutoMode&&apiSetAutoMode)apiSetAutoMode(track,(apiGetAutoMode(track)+1)%6);redrawNuageRacks();return;}
    const bool shift=false,ctrl=false;
    // Only two separate, unmodified presses of the same physical button
    // mapped to the same track can open Channel Settings.
    const bool plain=!shift&&!ctrl&&!isAltMomentary();
    const DWORD now=GetTickCount();
    const bool doublePress=plain&&lastSelectUnit==unit&&lastSelectStrip==strip&&
      lastSelectPress.get()==track&&now-lastSelectAt<=SelectDoublePressMs;
    if(!plain||doublePress)resetSelectDoublePress();
    else{lastSelectPress.set(track);lastSelectUnit=unit;lastSelectStrip=strip;lastSelectAt=now;}
    // Use the current physical bank map, not project track numbers.
    // A range includes all visible mixer tracks between the anchor and
    // target, even when the endpoints span different hardware banks.
    int anchor=mixerSelectionIndex(g_selectionAnchor.get());
    if(anchor<0)anchor=mixerSelectionIndex(g_primarySelection.get());
    if(anchor<0)anchor=mixerSelectionIndex(focusedTrack());
    if(anchor<0)anchor=target;
    if(g_routeMenu.open)closeRouteMenu();
    // Ignore synchronous host notifications caused by our own batch.
    g_pendingSelectionBank.set(nullptr);
    g_surfaceSelectionBusy=true;
    auto set=[&](MediaTrack* t,bool on){
      if(!routeValid(t)||trackIsSelected(t)==on)return;
      if(apiSetTrackSelected)apiSetTrackSelected(t,on);
      else if(apiSelectedChange)apiSelectedChange(t,on?1:0);
    };
    auto clearAll=[&](){
      // Clear hidden tracks and master too, not just the bankable list.
      if(apiGetMasterTrack)set(apiGetMasterTrack(nullptr),false);
      for(int i=0,n=apiCountTracks?apiCountTracks(nullptr):0;i<n;++i)
        if(apiGetTrack)set(apiGetTrack(nullptr,i),false);
    };
    if(shift){
      if(!ctrl)clearAll();
      for(int i=std::min(anchor,target);i<=std::max(anchor,target);++i)set(trackAt(i),true);
      // Keep the starting anchor fixed for successive Shift presses.
      g_selectionAnchor.set(trackAt(anchor));
    }else if(!doublePress){
      set(track,!trackIsSelected(track));
      if(trackIsSelected(track))g_selectionAnchor.set(track);
    }else{
      if(apiSetOnlySelected)apiSetOnlySelected(track);
      else{clearAll();set(track,true);}
      g_selectionAnchor.set(track);
    }
    g_surfaceSelectionBusy=false;
    if(trackIsSelected(track))g_primarySelection.set(track);
    else if(!trackIsSelected(g_primarySelection.get())){
      g_primarySelection.set(nullptr);
      // Prefer a remaining selected channel in either currently banked unit.
      for(int i=0;i<16;++i){MediaTrack* t=trackAt(g_bank+i);if(trackIsSelected(t)){g_primarySelection.set(t);break;}}
    }
    // Double-press is an explicit toggle, after exclusive selection.
    // The first press continues to select immediately as before.
    if(g_channelSettings)reconcileChannelSettings();
    redrawNuageRacks();
  }
  void process(int unit,const MIDI_event_t* event){
    if(!event || event->size<3)return;
    const unsigned char *m=event->midi_message;
    const int status=m[0]&0xF0;
    if(EvoSelectors::isRecordNote(m[0],m[1])){
      const int button=m[1];
      const bool down=status==0x90&&m[2]!=0;
      const bool rising=evoButtons.update(unit,button,down);
      if(rising&&button!=0){
        markAltUsed();
        finishEQDrag();closeRouteMenu();
        if(button==7)g_altLatched=!g_altLatched;
        else pressEvoMode(EvoSelectors::modeForButton(button,evoButtons.blue()),unit);
      }
      redrawNuageRacks();
      return;
    }
    if(processGlobalMCU(unit,event))return;
    // Standard MCU VPOT encoders: relative CC 0x10..0x17.
    if(status==0xB0&&(m[0]&0x0F)==0&&m[1]>=0x10&&m[1]<=0x17){
      const int value=m[2]&0x7F;
      const int ticks=(value&0x40)?-(value&0x3F):(value&0x3F);
      changeEncoder(unit,m[1]-0x10,ticks);
      return;
    }
    // Standard MCU VPOT push buttons: note 0x20..0x27.
    // Inline switch is associated with the current Fairlight page/layer.
    if((status==0x90||status==0x80)&&m[1]>=0x20&&m[1]<=0x27){
      const int strip=m[1]-0x20;
      if(isCtrlHeld()){
        if(status==0x90&&m[2]!=0)EncoderReset::press(unit,strip);
        return;
      }
      if(PluginEdit::active(unit)){if(status==0x90&&m[2]!=0)PluginEdit::turn(unit,strip,0,true);return;}
      if(g_routeMenu.open){
        if(status==0x90&&m[2]!=0&&g_routeMenu.panel==unit&&g_routeMenu.strip==strip)confirmRouteMenu();
        return;
      }
      if(unitFocused(unit)){if(status==0x90&&m[2]!=0)pressFocus(unit,strip);return;}
      if(g_routingMode){
        if(status==0x90&&m[2]!=0){if(g_routingPage==1)openVCAMenu(unit,strip);else pressPath(trackAt(g_bank+unit*8+strip),isAltHeld());}
        return;
      }
      if((g_vcaMode||g_insertMode)){
        if(status==0x90&&m[2]!=0){
          MediaTrack* tr=trackAt(g_bank+unit*8+strip);
          if(g_vcaMode){
            if(g_vcaPage==0){openNuageRack(RackVCA);openVCAMenu(unit,strip);}
            else toggleVCA(tr,g_vcaPage-1);
          }else if(isShiftHeld()||insertFX(tr,g_insertPage)<0){
            openNuageRack(RackInserts);openInsertMenu(unit,strip,g_insertPage);
          }else if(isAltHeld())openInsertEditor(tr,g_insertPage,unit);
          else toggleInsert(tr,g_insertPage);
          redrawNuageRacks();
        }
        return;
      }
      if(g_rackPreviewMode)return;
      if(status==0x90&&m[2]!=0&&g_stripMode){
        auto* tr=trackAt(g_bank+unit*8+strip);
        if(g_evoDynPage==0&&!isAltHeld())toggleStrip(tr,evoDynRole(g_evoDynFamily));
        else if(g_evoDynPage==1&&!isAltHeld()&&g_evoDynFamily!=1)toggleEvoDetector(tr,evoDynRole(g_evoDynFamily));
        redrawNuageRacks();
      }else if(status==0x90&&m[2]!=0&&g_auxMode){
        MediaTrack* track=trackAt(g_bank+unit*8+strip);
        // SHIFT takes priority over ALT, including a latched ALT layer.
        if(isShiftHeld()){const int rack=g_cueMode?RackCues:RackSends;openNuageRack(rack);openRouteMenu(unit,strip,g_auxPage,rack);}
        else if(isAltHeld()){if(track)toggleSendPre(track,auxSendIndex());}
        else if(track)toggleRouteMute(track,auxSendIndex());
        for(HWND w:g_windows)if(w)InvalidateRect(w,nullptr,FALSE);
      }else if(status==0x90&&m[2]!=0&&g_filterMode){
        MediaTrack* track=trackAt(g_bank+unit*8+(m[1]-0x20));
        if(track)pressInlineFilter(track);
        for(HWND w:g_windows)if(w)InvalidateRect(w,nullptr,FALSE);
      }else if(status==0x90&&m[2]!=0&&g_eqMode){
        MediaTrack* track=trackAt(g_bank+unit*8+(m[1]-0x20));
        if(track)pressInlineEQ(track,unit,strip);
        for(HWND w:g_windows)if(w)InvalidateRect(w,nullptr,FALSE);
      }else if(status==0x90&&m[2]!=0&&g_panMode){
        MediaTrack* track=trackAt(g_bank+unit*8+(m[1]-0x20));
        const int fx=surroundPanFX(track);
        const int param=inlinePanSwitchParam(track,fx);
        if(fx<0){
          if(inlineNativePanModeSlot())toggleNativePanMode(track);
          else resetNativePan(track,nativePanControl(track,g_panPage,isAltHeld()?1:0));
        }

        else if(g_panPage==8&&isAltHeld())stepPanParameter(track,fx,8,1,1);
        else if(track&&fx>=0&&param>=0&&apiFXNormalized&&apiFXSetNormalized){
          const double now=apiFXNormalized(track,fx,param);
          apiFXSetNormalized(track,fx,param,now>=0.5?0.0:1.0);
          for(HWND w:g_windows)if(w)InvalidateRect(w,nullptr,FALSE);
        }
      }
      return;
    }
    if(status==0xE0){
      const int strip=m[0]&0x0F;
      if(strip>=8)return;
      const int value=m[1]|(m[2]<<7);
      Unit& u=units[unit];
      // Motor feedback can itself produce pitch bend; only a physical
      // touch can write. A held fader cannot cross a FLIP reassignment.
      if(!u.touched[strip]||u.blockedTouch[strip]||u.altTouchUnity[strip])return;
      if(g_flip){
        const auto binding=flipBinding(unit,strip);
        if(!sameFlipBinding(binding,u.flipTouch[strip])){u.blockedTouch[strip]=true;return;}
        u.lastFader[strip]=value;setFlipNorm(binding,value/16383.);
        redrawNuageRacks();
      }else{
        u.lastFader[strip]=value;
        MediaTrack* t=trackAt(g_bank+unit*8+strip);
        if(t&&apiVolumeChange)qVolume(t,fromFader(value),false);
      }
      return;
    }
    if(status!=0x90 && status!=0x80)return;
    int note=m[1], velocity=(status==0x90?m[2]:0);
    if(note>=0x68 && note<=0x6F){
      const int strip=note-0x68;
      const bool touching=velocity!=0;
      const bool wasTouched=units[unit].touched[strip];
      units[unit].touched[strip]=touching;
      if(touching&&!wasTouched){
        units[unit].blockedTouch[strip]=false;
        units[unit].flipTouch[strip]=g_flip?flipBinding(unit,strip):FlipBinding{};
      }
      if(touching&&!g_flip)applyAltTouchUnity(unit,strip);
      if(!touching&&wasTouched){
        // A completed chord is rearmed only after physical release.
        units[unit].altTouchUnity[strip]=false;
        units[unit].blockedTouch[strip]=false;units[unit].flipTouch[strip]=FlipBinding{};
        units[unit].lastFader[strip]=-1;
        // Let REAPER process touch release before the next periodic motor update.
      }
      return;
    }
    if(note>=0x18&&note<=0x1F){
      const int strip=note-0x18;
      const bool down=velocity!=0,was=selectHeld[unit][strip];
      selectHeld[unit][strip]=down;
      if(down&&!was){
        if(routeValid(trackAt(g_bank+unit*8+strip)))selectStrip(unit,strip);
        else resetSelectDoublePress();
      }
      return;
    }
    if(!velocity)return;
    int strip=note&7;
    int group=note&~7;
    if(group>0x18)return;
    MediaTrack* t=trackAt(g_bank+unit*8+strip);
    if(!t)return;
    if(group==0){return; // REC notes never write a track or automation state.
    }else if(group==8){
      if(apiSoloChange)qSolo(t,apiGetVal&&apiGetVal(t,"I_SOLO")>0.5?0:1);
    }else if(group==16){
      if(apiMuteChange)qMute(t,apiGetVal&&apiGetVal(t,"B_MUTE")>0.5?0:1);
    }
  }
public:
  ILP2Surface(){
    OutputDebugStringA("[ReaNuage] MCU surface constructor\n");
    // Procedural ReaNuage drawing: no external artwork loaded.
    g_flip=false;g_primarySelection.set(nullptr);g_selectionAnchor.set(nullptr);g_pendingSelectionBank.set(nullptr);g_surfaceSelectionBusy=false;
    g_stripCache.clear();clearGRCache();
    g_keyboardMods=KeyboardModifiers{};updateKeyboardModifiers();
    for(int i=0;i<3;++i)g_ctrlHeld[i]=false;
    readMidiSettings();startPerfLog();g_folderCollapse.clear();
    resolveExtraTransportActions();
    for(int i=0;i<2;++i){
      // Input and output are distinct MIDI devices, selected independently.
      if(g_midiPorts[i*2]>=0 && apiCreateMIDIInput){
        units[i].input=apiCreateMIDIInput(g_midiPorts[i*2]);
        if(units[i].input)units[i].input->start();
      }
      if(g_midiPorts[i*2+1]>=0 && apiCreateMIDIOutput)
        units[i].output=apiCreateMIDIOutput(g_midiPorts[i*2+1],false,nullptr);
    }
    // Artist Transport has no fader/channel-strip assignment.
    if(g_midiPorts[4]>=0&&apiCreateMIDIInput){
      transportInput=apiCreateMIDIInput(g_midiPorts[4]);
      if(transportInput)transportInput->start();
    }
    if(g_midiPorts[5]>=0&&apiCreateMIDIOutput)
      transportOutput=apiCreateMIDIOutput(g_midiPorts[5],false,nullptr);
    if(g_midiPorts[6]>=0&&apiCreateMIDIInput){deckInput=apiCreateMIDIInput(g_midiPorts[6]);if(deckInput)deckInput->start();}
    if(g_midiPorts[7]>=0&&apiCreateMIDIOutput)deckOutput=apiCreateMIDIOutput(g_midiPorts[7],false,nullptr);
    deckInvalidate();
    std::snprintf(configString,sizeof(configString),"%d %d %d %d %d %d %d %d",
                  g_midiPorts[0],g_midiPorts[1],g_midiPorts[2],g_midiPorts[3],
                  g_midiPorts[4],g_midiPorts[5],g_midiPorts[6],g_midiPorts[7]);
    refreshMixerTracks(true);
    if(g_bankFollowsSelection)requestSelectionBank(channelSettingsSelection());
    ensureWindows();for(HWND w:g_windows)if(w)
      ShowWindow(w,IsZoomed(w)?SW_SHOWMAXIMIZED:SW_SHOWNORMAL);
    g_surfaceControlContext=this;g_surfaceControl=[](void* ctx,int op){static_cast<ILP2Surface*>(ctx)->virtualFaderControl(op);};
    ReaVoPad::start();
  }
  ~ILP2Surface() override{
    cancelTransportSeek();
    qFXGestureService(true);
    for(int u=0;u<2;++u){closeFocusEQ(u);PluginEdit::close(u,true);}
    finishWheelUndo();finishWheelRange();
    g_surfaceControl=nullptr;g_surfaceControlContext=nullptr;forgetChannelAgents();
    reportPerf(true);g_folderCollapse.clear();
    g_flip=false;g_altLatched=false;closeChannelSettings();g_primarySelection.set(nullptr);g_selectionAnchor.set(nullptr);g_pendingSelectionBank.set(nullptr);g_surfaceSelectionBusy=false;
    g_keyboardMods=KeyboardModifiers{};
    for(int i=0;i<3;++i){g_altHeld[i]=g_altUsed[i]=g_shiftHeld[i]=g_ctrlHeld[i]=false;g_altStart[i]=0;}
    // Capture both ILP2 placements while the HWNDs are still valid.
    saveWindowPositions();
    // Clear all three MCU surfaces before closing their MIDI ports.
    // Stop receiving before clearing outputs; motor-generated echoes
    // must not be interpreted as track volume changes on shutdown.
    for(auto& u:units)if(u.input)u.input->stop();
    if(deckInput){deckInput->stop();delete deckInput;deckInput=nullptr;}
    if(deckOutput){for(int ch=0;ch<8;++ch)for(int n=0;n<128;++n)if(deckCache[ch][n]>=0)deckOutput->Send(0x90+ch,n,0,-1);delete deckOutput;deckOutput=nullptr;}
    if(transportInput){transportInput->stop();ReaVoDeckHost::fixedKey(0x36,false);}
    for(int i=0;i<2;++i)resetUnit(i);
    resetTransport();
    // Let queued resets/LCD SysEx drain, then explicitly park the
    // faders as the last messages on both ports. Do not reset again.
    if(units[0].output||units[1].output){
      Sleep(100);
      for(auto& u:units)if(u.output)for(int strip=0;strip<8;++strip)
        u.output->Send((unsigned char)(0xE0+strip),0,0,-1);
      Sleep(60);
    }
    for(auto &u:units){
      if(u.input){delete u.input;u.input=nullptr;}
      delete u.output;u.output=nullptr;
    }
    if(transportInput){delete transportInput;transportInput=nullptr;}
    delete transportOutput;transportOutput=nullptr;
    closeWindows();g_panStrip.reset();g_meterBackground.reset();g_blueKnob.reset();g_yellowKnob.reset();g_filterKnob.reset();g_auxKnob.reset();g_panGraphBackground.reset();g_eqGraphBackground.reset();g_panDot.reset();
  }
  const char* GetTypeString() override{return "REANUAGE";}
  const char* GetDescString() override{return "ReaNuage + dual QCon MCU + Artist Transport";}
  const char* GetConfigString() override{return configString;}
  void SetTrackListChange() override{
    g_meterSamples.clear();g_folderCollapse.clear();g_lastMixerMapScan=0;
    // Project reloads and track duplication may reuse handles and reset the
    // state counter. Discard stale FX addresses on track-list changes.
    g_stripCache.clear();clearGRCache();
    for(auto &u:units)for(int i=0;i<8;++i)u.lastFader[i]=-1;
  }
  void OnTrackSelection(MediaTrack* tr) override{
    // Native mouse/keyboard selection also establishes an anchor when
    // REAPER reports a selected track. Never reset it inside our batch.
    if(g_surfaceSelectionBusy||!trackIsSelected(tr))return;
    if(lastSelectPress.get()!=tr)resetSelectDoublePress();
    g_primarySelection.set(tr);g_selectionAnchor.set(tr);
    requestSelectionBank(tr);
    redrawNuageRacks();
  }
  bool GetTouchState(MediaTrack* tr,int isPan) override{
    if(isPan!=0||g_flip)return false;
    for(int u=0;u<2;++u)for(int i=0;i<8;++i)
      if(units[u].touched[i] && trackAt(g_bank+u*8+i)==tr)return true;
    return false;
  }
  void Run() override{
    ReaVoPad::service();
    reportPerf();PerfScope total(PerfRun);
    PluginEdit::service();qFXGestureService();serviceFocusEQ();
    AutomationPanel::servicePreview();
    AutomationPanel::watchJoin();
    if(g_edgeProject&&(!stoppedForJog()||!edgeTargetsValid(wheelProject())||(GetAsyncKeyState(VK_LBUTTON)&0x8000)||(GetAsyncKeyState(VK_RBUTTON)&0x8000)))finishWheelUndo();
    if(g_wheelUndoProject&&(wheelProject()!=g_wheelUndoProject||!stoppedForJog()||
        (!g_edgeProject&&GetTickCount64()-g_wheelUndoAt>250)||(GetAsyncKeyState(VK_LBUTTON)&0x8000)||
        (GetAsyncKeyState(VK_RBUTTON)&0x8000)))finishWheelUndo();
    if(g_wheelRangeActive&&wheelProject()!=g_rangeProject){finishWheelRange();setWheelMode(WheelMode::Jog);}
    const bool keyboardAltBefore=g_keyboardMods.alt;
    const bool keyboardChanged=updateKeyboardModifiers();
    const bool keyboardAltPressed=!keyboardAltBefore&&g_keyboardMods.alt;
    bool midiActivity=keyboardChanged;
    if(keyboardChanged){
      // Refresh parameter labels and FLIP motor targets on both edges,
      // even if no MIDI event arrives while a keyboard key is held.
      markAltUsed();redrawNuageRacks();
    }
    reconcileChannelSettings();
    {PerfScope input(PerfInput);
    for(int i=0;i<2;++i){
      midi_Input* in=units[i].input;
      if(!in)continue;
      in->SwapBufs(GetTickCount());
      MIDI_eventlist *items=in->GetReadBuf();
      if(!items)continue;
      int pos=0;
      for(MIDI_event_t *event=items->EnumItems(&pos);event;event=items->EnumItems(&pos))
        {midiActivity=true;finishWheelUndo();process(i,event);}
    }
    if(deckInput){deckInput->SwapBufs(GetTickCount());if(auto* items=deckInput->GetReadBuf()){int pos=0;for(auto* e=items->EnumItems(&pos);e;e=items->EnumItems(&pos)){deckProcess(e);midiActivity=true;}}}
    if(transportInput){
      transportInput->SwapBufs(GetTickCount());
      MIDI_eventlist *items=transportInput->GetReadBuf();
      if(items){
        int pos=0;
        std::vector<JogTick> jog;
        auto flushJog=[&](){if(!jog.empty()){applyJogBatch(jog);jog.clear();}};
        for(MIDI_event_t *event=items->EnumItems(&pos);event;event=items->EnumItems(&pos)){
          midiActivity=true;
          // Channel 2 never enters the MCU or jog undo paths.
          if(event->size>=3&&(event->midi_message[0]&0x0F)==1&&event->midi_message[0]<0xF0){CRRemote::midi(event);continue;}
          const int delta=decodeJog(event);
          if(delta){
            if(!jog.empty()&&((delta>0)!=(jog.back().delta>0)))flushJog();
            jog.push_back({delta,event->frame_offset});
          }else{flushJog();finishWheelUndo();processTransport(event);}
        }
        flushJog();
      }
    }
    }
    serviceTransportSeek();
    // Handle keyboard ALT pressed after an existing fader touch as well
    // as ALT held before touching. Process pending touch releases first.
    if(keyboardAltPressed)
      for(int u=0;u<2;++u)for(int strip=0;strip<8;++strip)
        applyAltTouchUnity(u,strip);
    if(g_routeMenu.open&&!routeMenuValid())closeRouteMenu();
    if(refreshMixerTracks()){
      for(int u=0;u<2;++u){
        auto* t=unitFocusTrack(u);
        if(isSurfaceMaster(t)&&mixerSelectionIndex(t)<0){
          g_unitFocus[u]=UnitFocus{};
          if(g_focusOwner==u)g_focusOwner=unitFocused(1-u)?1-u:-1;
          g_channelSettings=false;
        }
      }
      g_bank=std::clamp(g_bank,0,std::max(0,surfaceTrackCount()-1));
      resetSelectDoublePress();
      midiActivity=true;
      if(g_routeMenu.open&&!routeMenuValid())closeRouteMenu();
      // A hidden or reordered track must never inherit the prior channel's
      // fader-touch lock or cached motor position.
      for(auto& unit:units)for(int strip=0;strip<8;++strip){
        unit.lastFader[strip]=-1;
        unit.touched[strip]=false;
        unit.altTouchUnity[strip]=false;unit.flipTouch[strip]=FlipBinding{};unit.blockedTouch[strip]=false;
      }
      for(HWND w:g_windows)if(w)InvalidateRect(w,nullptr,FALSE);
    }
    if(followTrackSelection())midiActivity=true;
    reconcileChannelSettings();
    if(g_routeMenu.open&&!routeMenuValid())closeRouteMenu();
    const DWORD now=GetTickCount();
    if(midiActivity||now-lastFeedbackTick>=33){lastFeedbackTick=now;sync();syncTransport();deckSync();}
  }
};
static IReaperControlSurface* createSurface(const char*,const char*,int*){return new ILP2Surface();}
// The four dropdowns use independent ports. Save selections immediately.
// Re-add the control surface after changing ports to reopen MIDI devices.
static LRESULT CALLBACK midiConfigProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
  if(msg==WM_COMMAND&&LOWORD(wp)==4108&&HIWORD(wp)==BN_CLICKED){
    g_bankFollowsSelection=SendMessageA(GetDlgItem(hwnd,4108),BM_GETCHECK,0,0)==BST_CHECKED;
    const auto path=midiSettingsPath();
    WritePrivateProfileStringA("Navigation","BankFollowsSelection",g_bankFollowsSelection?"1":"0",path.c_str());
    g_pendingSelectionBank.set(nullptr);
    if(g_bankFollowsSelection)requestSelectionBank(channelSettingsSelection());
    return 0;
  }
  if(msg==WM_COMMAND&&LOWORD(wp)==4109&&HIWORD(wp)==BN_CLICKED){
    g_autoFocusEQEditor=SendMessageA(GetDlgItem(hwnd,4109),BM_GETCHECK,0,0)==BST_CHECKED;
    const auto path=midiSettingsPath();
    WritePrivateProfileStringA("Display","AutoOpenEQFocusEditor",g_autoFocusEQEditor?"1":"0",path.c_str());
    serviceFocusEQ();
    redrawNuageRacks();
    return 0;
  }
  if(msg==WM_COMMAND && HIWORD(wp)==CBN_SELCHANGE){
    const int which=LOWORD(wp)-4100;
    if(which>=0 && which<8){
      HWND combo=GetDlgItem(hwnd,4100+which);
      const int index=(int)SendMessageA(combo,CB_GETCURSEL,0,0);
      if(index>=0){
        const int port=(int)SendMessageA(combo,CB_GETITEMDATA,index,0);
        writeMidiPort(which,port);
      }
      return 0;
    }
  }
  return DefWindowProcA(hwnd,msg,wp,lp);
}
static HWND showSurfaceConfig(const char*,HWND parent,const char*){
  static bool registered=false;
  if(!registered){
    WNDCLASSA wc{};wc.lpfnWndProc=midiConfigProc;wc.hInstance=g_dll;
    wc.lpszClassName="ReaNuageMIDIPorts";
    if(!RegisterClassA(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return nullptr;
    registered=true;
  }
  readMidiSettings();
  HWND panel=CreateWindowExA(0,"ReaNuageMIDIPorts","",
                WS_CHILD|WS_VISIBLE,0,0,460,328,parent,nullptr,g_dll,nullptr);
  if(!panel)return nullptr;
  const char* titles[8]={"QCon 1 MIDI Input","QCon 1 MIDI Output",
                           "QCon 2 MIDI Input","QCon 2 MIDI Output",
                           "Artist Transport In","Artist Transport Out","Stream Deck In","Stream Deck Out"};
  for(int i=0;i<8;++i){
    CreateWindowExA(0,"STATIC",titles[i],WS_CHILD|WS_VISIBLE,
                    8,8+30*i,160,19,panel,nullptr,g_dll,nullptr);
    HWND combo=CreateWindowExA(0,"COMBOBOX","",
                WS_CHILD|WS_VISIBLE|WS_VSCROLL|CBS_DROPDOWNLIST,
                170,5+30*i,270,250,panel,(HMENU)(INT_PTR)(4100+i),g_dll,nullptr);
    int sel=(int)SendMessageA(combo,CB_ADDSTRING,0,(LPARAM)"(Not connected)");
    SendMessageA(combo,CB_SETITEMDATA,sel,-1);
    int count=(i%2==0 ? (apiMIDIInputs?apiMIDIInputs():0)
                       : (apiMIDIOutputs?apiMIDIOutputs():0));
    for(int p=0;p<count;++p){
      char name[256]{};
      bool valid=(i%2==0 ? (apiMIDIInputName&&apiMIDIInputName(p,name,sizeof(name)))
                          : (apiMIDIOutputName&&apiMIDIOutputName(p,name,sizeof(name))));
      if(!valid)continue;
      sel=(int)SendMessageA(combo,CB_ADDSTRING,0,(LPARAM)name);
      SendMessageA(combo,CB_SETITEMDATA,sel,p);
    }
    int chosen=0;
    const int entries=(int)SendMessageA(combo,CB_GETCOUNT,0,0);
    for(int j=0;j<entries;++j)
      if((int)SendMessageA(combo,CB_GETITEMDATA,j,0)==g_midiPorts[i]){chosen=j;break;}
    SendMessageA(combo,CB_SETCURSEL,chosen,0);
  }
  HWND follow=CreateWindowExA(0,"BUTTON","Bank follows track selection",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_AUTOCHECKBOX,
      8,248,430,24,panel,(HMENU)(INT_PTR)4108,g_dll,nullptr);
  SendMessageA(follow,BM_SETCHECK,g_bankFollowsSelection?BST_CHECKED:BST_UNCHECKED,0);
  HWND autoEQ=CreateWindowExA(0,"BUTTON","Open EQ plug-in editor in EQ / Pre Focus",WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_AUTOCHECKBOX,
      8,272,430,24,panel,(HMENU)(INT_PTR)4109,g_dll,nullptr);
  SendMessageA(autoEQ,BM_SETCHECK,g_autoFocusEQEditor?BST_CHECKED:BST_UNCHECKED,0);
  CreateWindowExA(0,"STATIC","Re-add this surface after changing MIDI ports.",
      WS_CHILD|WS_VISIBLE,8,302,430,20,panel,nullptr,g_dll,nullptr);
  return panel;
}
#include "soft_key_native_actions.h"
static reaper_csurf_reg_t g_registration={"REANUAGE","ReaNuage - Dual QCon + Artist Transport",createSurface,showSurfaceConfig};
extern "C" REAPER_PLUGIN_DLL_EXPORT int REAPER_PLUGIN_ENTRYPOINT(REAPER_PLUGIN_HINSTANCE h,reaper_plugin_info_t* rec){
  if(!rec){ReaVoDeckHost::shutdown();ReaVoEdit::unregisterActions();ReaVoPad::unregisterAction();CRPanel::unregisterActions();CRPanel::close();CRPersistence::shutdown();SoftKeyNative::close();AutomationPanel::shutdown();unregisterSurfaceKeyboard();unregisterStationaryAction();closeWindows();ThemeArt::clear();g_panStrip.reset();g_meterBackground.reset();g_blueKnob.reset();g_panGraphBackground.reset();g_panDot.reset();if(g_gdiplusToken){Gdiplus::GdiplusShutdown(g_gdiplusToken);g_gdiplusToken=0;}g_host=nullptr;return 0;}
  if(rec->caller_version!=REAPER_PLUGIN_VERSION)return 0;
  g_dll=(HINSTANCE)h;g_host=rec;
  Gdiplus::GdiplusStartupInput gdiplusInput;
  if(Gdiplus::GdiplusStartup(&g_gdiplusToken,&gdiplusInput,nullptr)!=Gdiplus::Ok)return 0;
  auto load=[&](const char* name)->void*{return rec->GetFunc(name);};
  apiCountTracks=(CountTracks_t)load("CountTracks");
  apiGetTrack=(GetTrack_t)load("GetTrack");
  apiGetTrackName=(GetTrackName_t)load("GetTrackName");
  apiGetTrackColor=(GetTrackColor_t)load("GetTrackColor");
  apiInputChannelName=(GetInputChannelName_t)load("GetInputChannelName");
  apiNumAudioInputs=(int(*)())load("GetNumAudioInputs");
  apiCreateSend=(int(*)(MediaTrack*,MediaTrack*))load("CreateTrackSend");
  apiRemoveSend=(bool(*)(MediaTrack*,int,int))load("RemoveTrackSend");
  apiValidatePtr2=(bool(*)(ReaProject*,void*,const char*))load("ValidatePtr2");
  apiUndoBegin=(void(*)(ReaProject*))load("Undo_BeginBlock2");
  apiUndoEnd=(void(*)(ReaProject*,const char*,int))load("Undo_EndBlock2");
  apiProjectChangeCount=(int(*)(ReaProject*))load("GetProjectStateChangeCount");
  apiThemeColor=(GetThemeColor_t)load("GetThemeColor");
  ThemeArt::activeTheme=(decltype(ThemeArt::activeTheme))load("GetLastColorThemeFile");
  apiGetMasterTrack=(GetMasterTrack_t)load("GetMasterTrack");
  apiMasterVisibility=(decltype(apiMasterVisibility))load("GetMasterTrackVisibility");
  apiSendCount=(GetTrackNumSends_t)load("GetTrackNumSends");
  apiSendValue=(GetTrackSendInfo_Value_t)load("GetTrackSendInfo_Value");
  apiSetSendValue=(SetTrackSendInfo_Value_t)load("SetTrackSendInfo_Value");
  apiSendUIRead=(decltype(apiSendUIRead))load("GetTrackSendUIVolPan");
  apiSendUIMute=(decltype(apiSendUIMute))load("GetTrackSendUIMute");
  apiToggleSendUIMute=(decltype(apiToggleSendUIMute))load("ToggleTrackSendUIMute");
  apiSendUIVol=(decltype(apiSendUIVol))load("SetTrackSendUIVol");
  apiSendUIPan=(decltype(apiSendUIPan))load("SetTrackSendUIPan");
  apiGetSetSendInfo=(GetSetTrackSendInfo_t)load("GetSetTrackSendInfo");
  apiProjectConfigOffset=(ProjectConfigOffset_t)load("projectconfig_var_getoffs");
  apiProjectConfigAddress=(ProjectConfigAddress_t)load("projectconfig_var_addr");
  apiGetConfigVar=(GetConfigVar_t)load("get_config_var");
  apiGetParentTrack=(GetParentTrack_t)load("GetParentTrack");
  apiGetTrackStateChunk=(GetTrackStateChunk_t)load("GetTrackStateChunk");
  apiMIDIInputs=(GetNumMIDIInputs_t)load("GetNumMIDIInputs");
  apiMIDIOutputs=(GetNumMIDIOutputs_t)load("GetNumMIDIOutputs");
  apiMIDIInputName=(GetMIDIInputName_t)load("GetMIDIInputName");
  apiMIDIOutputName=(GetMIDIOutputName_t)load("GetMIDIOutputName");
  apiCreateMIDIInput=(CreateMIDIInput_t)load("CreateMIDIInput");
  apiCreateMIDIOutput=(CreateMIDIOutput_t)load("CreateMIDIOutput");
  apiVolumeChange=(CSurf_OnVolumeChange_t)load("CSurf_OnVolumeChange");
  apiMuteChange=(CSurf_OnMuteChange_t)load("CSurf_OnMuteChange");
  apiSoloChange=(CSurf_OnSoloChange_t)load("CSurf_OnSoloChange");
  apiSelectedChange=(CSurf_OnSelectedChange_t)load("CSurf_OnSelectedChange");
  apiGetAutoMode=(GetTrackAutomationMode_t)load("GetTrackAutomationMode");
  apiSetAutoMode=(SetTrackAutomationMode_t)load("SetTrackAutomationMode");
  apiDB2Slider=(DB2SLIDER_t)load("DB2SLIDER");
  apiSlider2DB=(SLIDER2DB_t)load("SLIDER2DB");
  apiDB2Val=(DB2VAL_t)load("DB2VAL");
  apiVal2DB=(VAL2DB_t)load("VAL2DB");
  apiSetOnlySelected=(SetOnlyTrackSelected_t)load("SetOnlyTrackSelected");
  apiPanChange=(CSurf_OnPanChange_t)load("CSurf_OnPanChange");
  apiSetVal=(SetMediaTrackInfo_Value_t)load("SetMediaTrackInfo_Value");
  apiFXSetNormalized=(TrackFX_SetParamNormalized_t)load("TrackFX_SetParamNormalized");
  apiAudioDeviceInfo=(GetAudioDeviceInfo_t)load("GetAudioDeviceInfo");
  fxNativeRaw=(decltype(fxNativeRaw))load("TrackFX_GetParam");
  apiFXParam=fxNativeRaw?effectiveFXRaw:nullptr;
  apiFXSteps=(TrackFX_GetParameterStepSizes_t)load("TrackFX_GetParameterStepSizes");
  apiPanFormatNormalized=(decltype(apiPanFormatNormalized))load("TrackFX_FormatParamValueNormalized");
  apiPlay=(CSurf_OnPlay_t)load("CSurf_OnPlay");
  apiStop=(CSurf_OnStop_t)load("CSurf_OnStop");
  apiRecord=(CSurf_OnRecord_t)load("CSurf_OnRecord");
  apiRewFwd=(CSurf_OnRewFwd_t)load("CSurf_OnRewFwd");
  apiScrubAmt=(CSurf_ScrubAmt_t)load("CSurf_ScrubAmt");
  apiRepeat=(GetSetRepeat_t)load("GetSetRepeat");
  apiPlayState=(GetPlayState_t)load("GetPlayState");
  apiJogCursor=(decltype(apiJogCursor))load("GetCursorPositionEx");
  channelViewPlayPos=(decltype(channelViewPlayPos))load("GetPlayPositionEx");
  channelViewInstrument=(decltype(channelViewInstrument))load("TrackFX_GetInstrument");
  channelViewActiveTake=(decltype(channelViewActiveTake))load("GetActiveTake");
  channelViewTakeIsMIDI=(decltype(channelViewTakeIsMIDI))load("TakeIsMIDI");
  channelViewTakeSource=(decltype(channelViewTakeSource))load("GetMediaItemTake_Source");
  channelViewSourceChannels=(decltype(channelViewSourceChannels))load("GetMediaSourceNumChannels");
  channelViewLoop=(decltype(channelViewLoop))load("GetSet_LoopTimeRange2");
  channelViewAdjustWindows=(decltype(channelViewAdjustWindows))load("TrackList_AdjustWindows");
  apiJogLocate=(decltype(apiJogLocate))load("SetEditCurPos2");
  apiJogArrange=(decltype(apiJogArrange))load("GetSet_ArrangeView2");
  apiJogZoom=(decltype(apiJogZoom))load("GetHZoomLevel");
  apiJogToggle=(decltype(apiJogToggle))load("GetToggleCommandState");
  apiJogCommand=(decltype(apiJogCommand))load("Main_OnCommand");
  apiTransportSection=(decltype(apiTransportSection))load("SectionFromUniqueID");
  apiTransportEnumAction=(decltype(apiTransportEnumAction))load("kbd_enumerateActions");
  apiJogRefresh=(decltype(apiJogRefresh))load("PreventUIRefresh");
  apiJogUpdateArrange=(decltype(apiJogUpdateArrange))load("UpdateArrange");
  apiJogRefreshToolbar=(decltype(apiJogRefreshToolbar))load("RefreshToolbar");
  apiWheelProject=(decltype(apiWheelProject))load("EnumProjects");
  wheelSelectedCount=(decltype(wheelSelectedCount))load("CountSelectedMediaItems");
  wheelSelectedItem=(decltype(wheelSelectedItem))load("GetSelectedMediaItem");
  wheelTrackItemCount=(decltype(wheelTrackItemCount))load("CountTrackMediaItems");
  wheelTrackItem=(decltype(wheelTrackItem))load("GetTrackMediaItem");
  wheelItemValue=(decltype(wheelItemValue))load("GetMediaItemInfo_Value");
  wheelItemString=(decltype(wheelItemString))load("GetSetMediaItemInfo_String");
  wheelSetItemValue=(decltype(wheelSetItemValue))load("SetMediaItemInfo_Value");
  wheelSetItemSelected=(decltype(wheelSetItemSelected))load("SetMediaItemSelected");
  wheelSplitItem=(decltype(wheelSplitItem))load("SplitMediaItem");
  wheelNudge=(decltype(wheelNudge))load("ApplyNudge");
  wheelSnap=(decltype(wheelSnap))load("SnapToGrid");
  wheelTrackInfo=(decltype(wheelTrackInfo))load("GetSetMediaTrackInfo");
  wheelItemTrack=(decltype(wheelItemTrack))load("GetMediaItemTrack");
  wheelMoveToTrack=(decltype(wheelMoveToTrack))load("MoveMediaItemToTrack");
  readMidiSettings();
  apiGetTrackUIPeak=(GetTrackUIPeak_t)load("Track_GetPeakInfo");

  apiGetVal=(GetMediaTrackInfo_Value_t)load("GetMediaTrackInfo_Value");
  apiTrackUIVolPan=(decltype(apiTrackUIVolPan))load("GetTrackUIVolPan");
  apiTrackUIPan=(decltype(apiTrackUIPan))load("GetTrackUIPan");
  apiSetTrackUIPan=(decltype(apiSetTrackUIPan))load("SetTrackUIPan");
  apiSetTrackUIWidth=(decltype(apiSetTrackUIWidth))load("SetTrackUIWidth");
  apiGetSelectedTrack=(GetSelectedTrack_t)load("GetSelectedTrack");
  apiFXCount=(TrackFX_GetCount_t)load("TrackFX_GetCount");
  apiFXNumParams=(TrackFX_GetNumParams_t)load("TrackFX_GetNumParams");
  apiFXGetName=(TrackFX_GetFXName_t)load("TrackFX_GetFXName");
  apiGroupLow=(decltype(apiGroupLow))load("GetSetTrackGroupMembership");
  apiGroupHigh=(decltype(apiGroupHigh))load("GetSetTrackGroupMembershipHigh");
  apiProjectString=(decltype(apiProjectString))load("GetSetProjectInfo_String");
  apiTrackString=(decltype(apiTrackString))load("GetSetMediaTrackInfo_String");
  RackBypass::sendString=(decltype(RackBypass::sendString))load("GetSetTrackSendInfo_String");
  RackBypass::newGuid=(decltype(RackBypass::newGuid))load("genGuid");
  apiFXGetEnabled=(decltype(apiFXGetEnabled))load("TrackFX_GetEnabled");
  apiFXSetEnabled=(decltype(apiFXSetEnabled))load("TrackFX_SetEnabled");
  apiFXGetOpen=(decltype(apiFXGetOpen))load("TrackFX_GetOpen");
  apiFXShow=(decltype(apiFXShow))load("TrackFX_Show");
  PluginEdit::floating=(decltype(PluginEdit::floating))load("TrackFX_GetFloatingWindow");
  PluginEdit::endEdit=(decltype(PluginEdit::endEdit))load("TrackFX_EndParamEdit");
  PluginEdit::getIdent=(decltype(PluginEdit::getIdent))load("TrackFX_GetParamIdent");
  PluginEdit::fromIdent=(decltype(PluginEdit::fromIdent))load("TrackFX_GetParamFromIdent");
  apiFXSetConfig=(decltype(apiFXSetConfig))load("TrackFX_SetNamedConfigParm");
  apiEnumFX=(decltype(apiEnumFX))load("EnumInstalledFX");
  apiFXAdd=(decltype(apiFXAdd))load("TrackFX_AddByName");
  apiFXDelete=(decltype(apiFXDelete))load("TrackFX_Delete");
  apiFXCopy=(decltype(apiFXCopy))load("TrackFX_CopyToTrack");
  apiFXNamedConfig=(TrackFX_GetNamedConfigParm_t)load("TrackFX_GetNamedConfigParm");
  apiResourcePath=(decltype(apiResourcePath))load("GetResourcePath");
  stripGetIdent=(decltype(stripGetIdent))load("TrackFX_GetParamIdent");
  stripFromIdent=(decltype(stripFromIdent))load("TrackFX_GetParamFromIdent");
  stripConsole=(decltype(stripConsole))load("ShowConsoleMsg");
  apiFXIOSize=(TrackFX_GetIOSize_t)load("TrackFX_GetIOSize");
  apiSetTrackSelected=(SetTrackSelected_t)load("SetTrackSelected");
  apiFXGUID=(GUID*(*)(MediaTrack*,int))load("TrackFX_GetFXGUID");
  apiFXName=(TrackFX_GetParamName_t)load("TrackFX_GetParamName");
  reaGetEQParam=(decltype(reaGetEQParam))load("TrackFX_GetEQParam");
  nativeFXNormalized=(decltype(nativeFXNormalized))load("TrackFX_GetParamNormalized");
  nativeFXFormatted=(decltype(nativeFXFormatted))load("TrackFX_GetFormattedParamValue");
  fxReadEnvelope=(decltype(fxReadEnvelope))load("GetFXEnvelope");
  fxEnvelopeUIState=(decltype(fxEnvelopeUIState))load("GetEnvelopeUIState");
  fxEnvelopeEvaluate=(decltype(fxEnvelopeEvaluate))load("Envelope_Evaluate");
  fxPlayPosition=(decltype(fxPlayPosition))load("GetPlayPosition");
  fxCursorPosition=(decltype(fxCursorPosition))load("GetCursorPosition");
  fxPlayState=(decltype(fxPlayState))load("GetPlayState");
  fxFormatNormalized=(decltype(fxFormatNormalized))load("TrackFX_FormatParamValueNormalized");
  fxEnvelopeScale=(decltype(fxEnvelopeScale))load("GetEnvelopeScalingMode");
  fxScaleFromEnvelope=(decltype(fxScaleFromEnvelope))load("ScaleFromEnvelopeMode");
  fxEnvelopeString=(decltype(fxEnvelopeString))load("GetSetEnvelopeInfo_String");
  fxGlobalMode=(decltype(fxGlobalMode))load("GetGlobalAutomationOverride");
  apiFXNormalized=nativeFXNormalized?effectiveFXNormalized:nullptr;
  apiFXFormatted=nativeFXFormatted?effectiveFXFormatted:nullptr;
  if(!apiCountTracks||!apiGetTrack||!apiGetVal||!apiGetTrackName) return 0;
  if(!rec->Register("csurf",&g_registration))return 0;
  reloadStripMaps(false);
  registerStationaryAction();
  CRPersistence::init();
  AutomationPanel::init();
  SoftKeyNative::init();
  registerSurfaceKeyboard();
  ReaVoPad::registerAction();CRPanel::registerActions();ReaVoEdit::registerActions();ReaVoDeckHost::init();
  return 1;
}
