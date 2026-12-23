// Standalone ReaVo wide Pad. Included after MasterMFD to reuse its
// validated host bindings, but never its window, model, cells or page state.
#include "reavo_xynergi_layout.h"
#include "reavo_pad_window.h"
namespace ReaVoPad {
using namespace ReaVoWideLayout;
using MasterMFD::Binding;
static HWND window=nullptr,canvas=nullptr;
static int modeIndex=0,bank=0;
static bool alternate=false;
static bool gpuFailed=false;
static bool retryPending=false;static ULONGLONG retryAt=0;
static std::string lastStartup;
struct Control {Param read;Binding value,sw;std::string switchName;};
static std::array<Control,8> controls{};
static std::array<Binding,8> buses{};
static Binding drag,pressedBinding;
static int press=-1,dragStart=0;
static double dragNorm=0;
static bool dragging=false,dragMoved=false;
static std::string pressTrack;
static double (*getCursor)(ReaProject*)=nullptr;
static double (*getPlay)(ReaProject*)=nullptr;
static void (*formatPos)(double,char*,int,int)=nullptr;
static const char* modeNames[]={"PATH","EQ","DYN","AUX","PAN","FX","PRE"};
static COLORREF background=RGB(21,25,34),surface=RGB(33,41,54),edge=RGB(66,77,90),ink=RGB(235,241,246),muted=RGB(150,166,181),accent=RGB(244,174,83),green=RGB(104,200,162);
static bool referenceGeometry=false;
static void inspectReference(){
 // Optional local user-supplied reference files. Only bitmap dimensions are
 // inspected; proprietary artwork is not copied into or rendered by ReaVo.
 const char* resource=apiResourcePath?apiResourcePath():nullptr;
 if(!resource)return;
 const std::string fallback=std::string(resource)+"\\ReaVo\\PadAssets";
 char path[MAX_PATH]{};GetPrivateProfileStringA("XynergiPad","AssetDirectory",fallback.c_str(),path,sizeof(path),windowSettingsPath().c_str());
 const std::string file=std::string(path)+"\\Dream II\\Xynergi Splash Screen.bmp";
 HBITMAP bm=static_cast<HBITMAP>(LoadImageA(nullptr,file.c_str(),IMAGE_BITMAP,0,0,LR_LOADFROMFILE|LR_CREATEDIBSECTION));
 if(!bm)return;BITMAP info{};referenceGeometry=GetObject(bm,sizeof(info),&info)==sizeof(info)&&info.bmWidth==W&&info.bmHeight==H;DeleteObject(bm);
}
static MediaTrack* trackSelected(){return channelSettingsSelection();}
static int bankCount(){return modeIndex==2?5:modeIndex==3||modeIndex==5?2:modeIndex==4?3:1;}
static std::string number(double d){char b[40]{};std::snprintf(b,sizeof(b),"%+.1f",d);return b;}
static void put(int i,Param p,Binding value={},Binding sw={},const std::string& sn=""){
 controls[i]={std::move(p),value,sw,sn};
}
static void model(){
 controls={};buses={};MediaTrack* tr=trackSelected();
 if(!routeValid(tr)||!apiGetVal)return;
 RenderCacheScope cache;
 for(int i=0;i<8;++i)buses[i]=MasterMFD::sendBind(tr,busSlot(i),false,true);
 if(modeIndex==0){
  put(0,{"Level",number(ampDB(surfaceVolume(tr)))+" dB",0},apiVolumeChange?MasterMFD::base(tr,MasterMFD::BVolume):Binding{});
  int fx=trimFX(tr);if(fx>=0&&apiFXNormalized)put(1,trimRead(tr,fx,"Trim"),MasterMFD::fxBind(tr,fx,0));
  const int pan=surroundPanFX(tr);
  for(int i=0;i<2;++i){if(pan>=0)put(2+i,panRead(tr,pan,0,i),MasterMFD::fxBind(tr,pan,panParameter(tr,pan,0,i)));else{auto c=nativePanControl(tr,0,i);put(2+i,nativePanRead(tr,c),MasterMFD::nativePanBind(tr,c));}}
  put(4,{"Polarity",pathSwitchState(tr,false)?"Inverted":"Normal",0});
  put(5,{"Parent send",pathSwitchState(tr,true)?"On":"Off",0});
  put(6,{"Automation",MasterMFD::trackModeName((int)apiGetVal(tr,"I_AUTOMODE")),0});
  put(7,{"Input",nuageInputRoute(tr),0});
 }else if(modeIndex==1){
  int fx=channelEQFX(tr);
  for(int i=0;i<8;++i){int band=i/2,k=i%2+(alternate?2:0);const char* suffix[]={"Gain","Frequency","Type","Q"};
   int p=nuageEQParam(tr,fx,band,suffix[k]);auto b=MasterMFD::fxBind(tr,fx,p,k==2?3:0);
   auto sw=MasterMFD::fxBind(tr,fx,nuageEQParam(tr,fx,band,"Enabled"),2,1,true);
   auto v=k<2?nuageEQRead(tr,fx,band,k==1):inlinePanParam(tr,fx,p,(std::string(nuageEQShort[band])+" "+suffix[k]).c_str());
   put(i,v,b,sw,"Band");
  }
 }else if(modeIndex==2){
  int mod=bank,fx=stripModuleFX(tr,mod);
  for(int i=0;i<8;++i){auto d=mappedDynSpec(tr,mod,i,alternate);if(!d.label)continue;
   auto p=stripModel(tr,mod)?mappedDynRead(tr,fx,mod,d):dynRead(tr,fx,d);auto profile=dynProfile(tr,mod,d.param);
   auto b=MasterMFD::fxBind(tr,fx,dynParam(tr,fx,mod,d.param),profile?profile->choices:0);if(profile){b.responseRole=mod;b.minChoice=profile->minChoice;}
   auto sw=i==0&&stripModel(tr,mod)?MasterMFD::moduleBind(tr,mod):MasterMFD::fxBind(tr,fx,dynParam(tr,fx,mod,d.toggle),2,1,true);
   put(i,p,b,sw,d.button?d.button:"In");
  }
 }else if(modeIndex==3){
  for(int i=0;i<(bank?4:8);++i){int logical=i+bank*8,send=nuageRouteSend(tr,logical);
   auto p=sendRead(tr,logical,alternate);p.title="A"+std::to_string(logical+1)+" "+(auxSendValid(tr,send)?auxDestinationName(tr,send):"Unassigned");
   auto sw=MasterMFD::sendBind(tr,logical,alternate,true);sw.preSwitch=alternate;
   put(i,p,MasterMFD::sendBind(tr,logical,alternate),sw,alternate?"Pre":"On");
  }
 }else if(modeIndex==4){
  int fx=surroundPanFX(tr);
  for(int i=0;i<8;++i){int pg=bank*4+i/2,layer=i%2;if(pg>=9)continue;
   if(fx<0){auto c=nativePanControl(tr,pg,layer);if(c!=NativeNone)put(i,nativePanRead(tr,c),MasterMFD::nativePanBind(tr,c),MasterMFD::nativePanBind(tr,c,true),"Reset");}
   else if(*panSpecs[pg][layer].title)put(i,panRead(tr,fx,pg,layer),MasterMFD::fxBind(tr,fx,panParameter(tr,fx,pg,layer),0,panSpecs[pg][layer].direction));
  }
 }else if(modeIndex==5){
  for(int i=0;i<8;++i){int slot=bank*8+i,fx=insertFX(tr,slot);
   put(i,{"FX "+std::to_string(slot+1),insertName(tr,fx),0},MasterMFD::insertBind(tr,slot,false),MasterMFD::insertBind(tr,slot,true),"In");
  }
 }else if(modeIndex==6){
  int fx=channelPreFX(tr);for(int i=0;i<6;++i){const auto& spec=preSpecs[i];int owner=preControlFX(tr,fx,i),p=preParam(tr,owner,spec.name);
   auto b=MasterMFD::fxBind(tr,owner,p,i==2||i==3?5:0);
   auto sw=spec.press?MasterMFD::fxBind(tr,owner,preParam(tr,owner,spec.press),2,1,true):Binding{};
   if(i==5){sw=MasterMFD::fxBind(tr,owner,p,2,1,true);b={};}
   put(i,preRead(tr,fx,i),b,sw,"In");
  }
 }
}
static void fillBox(HDC dc,Box b,COLORREF c){rect(dc,b.x,b.y,b.w,b.h,c);}
static void txt(HDC dc,Box b,const std::string& v,int size,COLORREF c,bool centered=true,bool bold=false){label(dc,v,b.x,b.y,b.w,b.h,size,c,centered,bold);}
static void keyFace(HDC dc,Box b,const std::string& name,bool on,bool enabled=true){
 fillBox(dc,b,on?RGB(86,67,43):surface);if(on)rect(dc,b.x,b.y+b.h-3,b.w,3,accent);
 txt(dc,b,name,12,enabled?ink:muted,true,true);
}
static void graphFace(HDC dc,MediaTrack* tr){
 fillBox(dc,graph,surface);
 if(!routeValid(tr)){txt(dc,graph,"Select a channel",16,muted);return;}
 RenderCacheScope cache;
 if(modeIndex==1||modeIndex==6){paintNuageEQGraph(dc,tr,channelEQFX(tr),graph.x+4,graph.y+4,graph.w-8,graph.h-8,modeIndex==6);}
 else if(modeIndex==0||modeIndex==4){if(surroundPanFX(tr)>=0){paintChannelPanView(dc,tr,2,graph.x+4,graph.y+3,184,99,false,ink);paintChannelPanView(dc,tr,2,graph.x+190,graph.y+3,184,99,true,ink);}else paintNativePanInstrument(dc,tr,graph.x+4,graph.y+4,graph.w-8,graph.h-8,false,ink);}
 else if(modeIndex==2){txt(dc,{graph.x+8,graph.y+5,graph.w-16,28},stripTitle(tr,bank),17,ink,false,true);const double gr=meterGR(tr,bank);
  txt(dc,{graph.x+8,graph.y+37,graph.w-16,25},gr>=0?number(-gr)+" dB GR":"Gain reduction unavailable",15,muted,false);
  if(gr>=0){rect(dc,graph.x+8,graph.y+73,graph.w-16,10,background);rect(dc,graph.x+8,graph.y+73,int((graph.w-16)*clamp01(gr/24)),10,accent);}}
 else if(modeIndex==3){for(int i=0;i<(bank?4:8);++i){auto p=sendRead(tr,i+bank*8,false);int x=graph.x+8+i*45;rect(dc,x,graph.y+8,37,70,background);int h=int(70*clamp01(p.norm));rect(dc,x+4,graph.y+78-h,29,h,green);txt(dc,{x,graph.y+80,37,20},"A"+std::to_string(i+bank*8+1),12,muted);}}
 else {txt(dc,{graph.x+8,graph.y+8,graph.w-16,26},"Insert slots "+std::to_string(bank*8+1)+"–"+std::to_string(bank*8+8),17,ink,false,true);txt(dc,{graph.x+8,graph.y+44,graph.w-16,28},"Touch an occupied slot to open its editor",12,muted,false);}
}
static void draw(HDC dc){
 fillBox(dc,{0,0,W,H},background);
 for(int i=0;i<7;++i)keyFace(dc,mode(i),modeNames[i],modeIndex==i);
 keyFace(dc,previous,"<",false,bank>0);keyFace(dc,next,">",false,bank+1<bankCount());
 keyFace(dc,alt,"ALT",alternate,modeIndex==1||modeIndex==2||modeIndex==3);
 txt(dc,page,std::to_string(bank+1)+" / "+std::to_string(bankCount()),13,muted);
 MediaTrack* tr=trackSelected();const bool ready=routeValid(tr)&&apiGetVal;
 fillBox(dc,track,surface);fillBox(dc,meter,surface);fillBox(dc,routing,surface);
 txt(dc,{track.x+7,track.y+4,track.w-14,27},ready?trackName(tr,0):"No selected channel",17,ink,false,true);
 if(ready){
  keyFace(dc,{track.x+6,track.y+34,63,26},"MUTE",apiGetVal(tr,"B_MUTE")>.5,apiMuteChange!=nullptr);
  keyFace(dc,{track.x+72,track.y+34,63,26},"SOLO",apiGetVal(tr,"I_SOLO")>.5,apiSoloChange!=nullptr);
  keyFace(dc,{track.x+138,track.y+34,64,26},"ARM",apiGetVal(tr,"I_RECARM")>.5,apiSetVal!=nullptr);
 }
 const bool playing=apiPlayState&&(apiPlayState()&1);const double pos=playing&&getPlay?getPlay(nullptr):getCursor?getCursor(nullptr):0;
 char time[96]{};if(formatPos)formatPos(pos,time,sizeof(time),5);else std::snprintf(time,sizeof(time),"%.03f s",pos);
 txt(dc,{track.x+6,track.y+66,track.w-12,32},time,19,ink,false,true);
 graphFace(dc,tr);
 if(ready){const int count=std::clamp(channelCount(tr),1,16),w=std::max(2,92/count);
  for(int i=0;i<count;++i){int x=meter.x+5+i*w;rect(dc,x,meter.y+4,w-1,78,background);
   const double p=apiGetTrackUIPeak?apiGetTrackUIPeak(tr,i):0;const int len=int(78*clamp01((ampDB(p)+60)/60));
   rect(dc,x,meter.y+82-len,w-1,len,p>=1?RGB(225,79,63):green);}
  txt(dc,{meter.x+4,meter.y+85,meter.w-8,17},"LEVEL",11,muted);}
 txt(dc,{routing.x+5,routing.y+3,115,27},"SUB BUSES",12,muted,false,true);
 keyFace(dc,mainBus,"MAIN",ready&&pathSwitchState(tr,true),ready&&pathSwitchAvailable(tr));
 for(int i=0;i<8;++i){bool has=MasterMFD::valid(buses[i]);keyFace(dc,bus(i),"B"+std::to_string(i+1),has&&MasterMFD::active(buses[i]),has);}
 for(int i=0;i<8;++i){auto b=encoder(i);auto& c=controls[i];fillBox(dc,b,surface);
  bool has=MasterMFD::valid(c.value),continuous=has&&!c.value.sw&&c.value.kind!=MasterMFD::BInsert;
  txt(dc,{b.x+5,b.y+3,b.w-10,18},c.read.title,11,muted,false,true);
  txt(dc,{b.x+5,b.y+22,b.w-10,26},c.read.value,16,ink,false,true);
  if(continuous){rect(dc,b.x+5,b.y+52,b.w-10,5,background);rect(dc,b.x+5,b.y+52,int((b.w-10)*MasterMFD::norm(c.value)),5,accent);}
  if(MasterMFD::valid(c.sw))keyFace(dc,key(i),c.switchName,MasterMFD::active(c.sw));
  else if(modeIndex==0&&(i==4||i==5))keyFace(dc,key(i),"Toggle",ready&&pathSwitchState(tr,i==5),ready&&pathSwitchAvailable(tr));
 }
}
static void paint(HWND hwnd){
 PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);RECT r{};GetClientRect(hwnd,&r);int w=r.right,h=r.bottom;
 if(w>0&&h>0){model();bool presented=false;
  if(gpuRequested()&&!gpuFailed&&!g_gpu[2].prepare(hwnd,w,h)){gpuFailed=true;g_gpuActive[2]=false;}
  if(gpuRequested()&&!gpuFailed){
   g_gpuActive[2]=true;g_gpu[2].clearCurves();g_gpu[2].setSceneScale(float(w)/W,float(h)/H);
   {GPUPaintScope scope(2,true);draw(nullptr);}
   presented=g_gpu[2].setRamp(meterRamp(),g_rackTintRevision,meterDimRamp())&&g_gpu[2].present([](NuageGPU::Renderer&){});
   if(!presented){g_gpu[2].reset();g_gpuActive[2]=false;gpuFailed=true;}
  }
  if(!presented){g_gpuActive[2]=false;HDC mem=CreateCompatibleDC(dc);HBITMAP bitmap=CreateCompatibleBitmap(dc,w,h);
   if(mem&&bitmap){auto old=SelectObject(mem,bitmap);SetMapMode(mem,MM_ANISOTROPIC);SetWindowExtEx(mem,W,H,nullptr);SetViewportExtEx(mem,w,h,nullptr);draw(mem);SetMapMode(mem,MM_TEXT);BitBlt(dc,0,0,w,h,mem,0,0,SRCCOPY);SelectObject(mem,old); }
   if(bitmap)DeleteObject(bitmap);if(mem)DeleteDC(mem);
  }
 }
 EndPaint(hwnd,&ps);
}
static int hit(int x,int y){
 for(int i=0;i<7;++i)if(contains(mode(i),x,y))return 100+i;
 if(contains(previous,x,y))return 110;if(contains(next,x,y))return 111;if(contains(alt,x,y))return 112;
 for(int i=0;i<8;++i){if(contains(encoder(i),x,y))return i;if(contains(key(i),x,y))return 20+i;if(contains(bus(i),x,y))return 40+i;}
 if(contains(mainBus,x,y))return 50;
 for(int i=0;i<3;++i)if(contains({track.x+6+i*66,track.y+34,63,26},x,y))return 60+i;
 return -1;
}
static void point(HWND h,LPARAM lp,int& x,int& y){RECT r{};GetClientRect(h,&r);x=logicalX((short)LOWORD(lp),r.right);y=logicalY((short)HIWORD(lp),r.bottom);}
static void cancel(){press=-1;dragging=dragMoved=false;drag={};pressedBinding={};pressTrack.clear();}
static void click(int id){
 if(id>=100&&id<107){modeIndex=id-100;bank=0;alternate=false;return;}
 if(id==110){bank=std::max(0,bank-1);return;}if(id==111){bank=std::min(bankCount()-1,bank+1);return;}
 if(id==112){if(modeIndex==1||modeIndex==2||modeIndex==3)alternate=!alternate;return;}
 auto* tr=trackSelected();if(!routeValid(tr)||pressTrack!=focusGuid(tr)||!apiGetVal)return;
 if(id>=0&&id<8){auto b=pressedBinding;if(MasterMFD::valid(b)&&(b.sw||b.kind==MasterMFD::BInsert))MasterMFD::clickBinding(b);}
 else if(id>=20&&id<28){int i=id-20;if(MasterMFD::valid(pressedBinding))MasterMFD::clickBinding(pressedBinding);else if(modeIndex==0&&(i==4||i==5))pressPath(tr,i==5);}
 else if(id>=40&&id<48){auto b=pressedBinding;if(MasterMFD::valid(b))toggleRouteMute(tr,b.logical);}
 else if(id==50)pressPath(tr,true);
 else if(id==60&&apiMuteChange)qMute(tr,apiGetVal(tr,"B_MUTE")>.5?0:1);
 else if(id==61&&apiSoloChange)qSolo(tr,apiGetVal(tr,"I_SOLO")>.5?0:1);
 else if(id==62&&apiSetVal)qDiscrete(tr,"I_RECARM",apiGetVal(tr,"I_RECARM")>.5?0.:1.);
}
static LRESULT CALLBACK canvasProc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
 switch(msg){
 case WM_ERASEBKGND:return 1;
 case WM_PAINT:paint(h);return 0;
 case WM_LBUTTONDOWN:{int x,y;point(h,lp,x,y);model();press=hit(x,y);pressTrack=focusGuid(trackSelected());
  pressedBinding={};if(press>=0&&press<8)pressedBinding=controls[press].value;else if(press>=20&&press<28)pressedBinding=controls[press-20].sw;else if(press>=40&&press<48)pressedBinding=buses[press-40];
  if(press>=0&&press<8){drag=pressedBinding;dragging=MasterMFD::valid(drag)&&!drag.sw&&drag.kind!=MasterMFD::BInsert;if(dragging){dragStart=y;dragNorm=MasterMFD::norm(drag);dragMoved=false;}}
  if(press>=0)SetCapture(h);return 0;}
 case WM_MOUSEMOVE:if(dragging){int x,y;point(h,lp,x,y);const int dy=dragStart-y;
  if(std::abs(dy)>=2||dragMoved){dragMoved=true;MasterMFD::write(drag,dragNorm+dy*drag.dir*((wp&MK_SHIFT)?.001:.006));InvalidateRect(h,nullptr,FALSE);}return 0;}break;
 case WM_LBUTTONUP:{int x,y;point(h,lp,x,y);if(!dragMoved&&press==hit(x,y))click(press);cancel();if(GetCapture()==h)ReleaseCapture();InvalidateRect(h,nullptr,FALSE);return 0;}
 case WM_MOUSEWHEEL:{POINT p{(short)LOWORD(lp),(short)HIWORD(lp)};ScreenToClient(h,&p);RECT r{};GetClientRect(h,&r);model();const int i=hit(logicalX(p.x,r.right),logicalY(p.y,r.bottom));if(i>=0&&i<8){auto b=controls[i].value;if(MasterMFD::valid(b)&&!b.sw&&b.kind!=MasterMFD::BInsert){double step=b.steps>1?1./(b.steps-1):(LOWORD(wp)&MK_SHIFT)?.001:.01;MasterMFD::write(b,MasterMFD::norm(b)+(short)HIWORD(wp)/120.*step*b.dir);InvalidateRect(h,nullptr,FALSE);}}return 0;}
 case WM_CAPTURECHANGED:case WM_CANCELMODE:cancel();return 0;
 case WM_DESTROY:g_gpu[2].reset();g_gpuActive[2]=false;return 0;
 case WM_NCDESTROY:if(canvas==h)canvas=nullptr;break;
 }
 return DefWindowProcW(h,msg,wp,lp);
}
static void resize(){if(!window||!canvas)return;RECT r{};GetClientRect(window,&r);auto b=fit(r.right,r.bottom);MoveWindow(canvas,b.x,b.y,b.w,b.h,TRUE);InvalidateRect(window,nullptr,TRUE);}
static void save(){if(!window)return;WINDOWPLACEMENT p{};p.length=sizeof(p);if(!GetWindowPlacement(window,&p))return;auto ini=windowSettingsPath();auto putInt=[&](const char* k,int v){auto str=std::to_string(v);WritePrivateProfileStringA("XynergiPad",k,str.c_str(),ini.c_str());};putInt("Left",p.rcNormalPosition.left);putInt("Top",p.rcNormalPosition.top);putInt("Right",p.rcNormalPosition.right);putInt("Bottom",p.rcNormalPosition.bottom);putInt("Maximized",IsZoomed(window)?1:0);}
static LRESULT CALLBACK frameProc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
 switch(msg){
 case WM_SIZE:resize();return 0;
 case WM_TIMER:if(canvas&&IsWindowVisible(h)&&!IsIconic(h))InvalidateRect(canvas,nullptr,FALSE);return 0;
 case WM_GETMINMAXINFO:{DefWindowProcW(h,msg,wp,lp);auto* mm=reinterpret_cast<MINMAXINFO*>(lp);mm->ptMinTrackSize.x=510;mm->ptMinTrackSize.y=165;return 0;}
 case WM_CLOSE:save();ShowWindow(h,SW_HIDE);return 0;
 case WM_DESTROY:KillTimer(h,1);return 0;
 case WM_NCDESTROY:if(window==h)window=nullptr;break;
 }
 return DefWindowProcW(h,msg,wp,lp);
}
static void startupStatus(const char* stage,DWORD error){
 lastStartup=std::string(stage)+" (Win32 "+std::to_string(error)+")";
 const auto ini=windowSettingsPath();
 WritePrivateProfileStringA("XynergiPad","LastStartup",lastStartup.c_str(),ini.c_str());
 OutputDebugStringA((std::string("[ReaVo Pad] ")+lastStartup+"\n").c_str());
}
static bool open(bool resetPosition=false){
 if(!g_host)return false;
 if(window&&!IsWindow(window))window=canvas=nullptr;
 if(window&&(!canvas||!IsWindow(canvas))){DestroyWindow(window);window=canvas=nullptr;}
 if(window){
  if(resetPosition){
   const RECT r=ReaVoPadWindow::defaultBounds(g_host->hwnd_main,W,H);
   ShowWindow(window,SW_RESTORE);
   SetWindowPos(window,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_SHOWWINDOW);
  }else ShowWindow(window,IsZoomed(window)?SW_SHOWMAXIMIZED:SW_RESTORE);
  resize();InvalidateRect(canvas,nullptr,FALSE);startupStatus("existing Pad shown",0);return IsWindowVisible(window)!=FALSE;
 }
 getCursor=(decltype(getCursor))g_host->GetFunc("GetCursorPositionEx");getPlay=(decltype(getPlay))g_host->GetFunc("GetPlayPositionEx");formatPos=(decltype(formatPos))g_host->GetFunc("format_timestr_pos");
 inspectReference();modeIndex=bank=0;alternate=false;gpuFailed=false;
 auto ini=windowSettingsPath();const RECT fallback=ReaVoPadWindow::defaultBounds(g_host->hwnd_main,W,H);
 RECT bounds{(LONG)GetPrivateProfileIntA("XynergiPad","Left",fallback.left,ini.c_str()),(LONG)GetPrivateProfileIntA("XynergiPad","Top",fallback.top,ini.c_str()),(LONG)GetPrivateProfileIntA("XynergiPad","Right",fallback.right,ini.c_str()),(LONG)GetPrivateProfileIntA("XynergiPad","Bottom",fallback.bottom,ini.c_str())};
 if(resetPosition||!ReaVoPadWindow::usableBounds(bounds))bounds=fallback;
 auto result=ReaVoPadWindow::create(g_dll,L"ReaVoWidePadFrameV14",L"ReaVoWidePadCanvasV14",frameProc,canvasProc,bounds,W,H);
 if(!result.frame||!result.canvas){startupStatus(result.stage,result.error);return false;}
 window=result.frame;canvas=result.canvas;
 resize();
 const bool maximize=!resetPosition&&GetPrivateProfileIntA("XynergiPad","Maximized",0,ini.c_str())!=0;
 ShowWindow(window,maximize?SW_SHOWMAXIMIZED:SW_SHOWNORMAL);
 UpdateWindow(window);UpdateWindow(canvas);
 if(!IsWindowVisible(window)||!IsWindowVisible(canvas)){startupStatus("created but not visible",0);DestroyWindow(window);window=canvas=nullptr;return false;}
 SetTimer(window,1,33,nullptr);startupStatus("Pad visible",0);return true;
}
static void start(){retryPending=!open();retryAt=GetTickCount64()+500;}
static void service(){if(retryPending&&GetTickCount64()>=retryAt){retryPending=false;open(true);}}
static int showCommand=0;static gaccel_register_t showAccel{};static bool actionRegistered=false,hookRegistered=false;
static bool commandHook(int cmd,int){
 if(!showCommand||cmd!=showCommand)return false;
 retryPending=false;
 if(!open(true)){if(stripConsole)stripConsole((std::string("ReaVo Pad could not open: ")+lastStartup+"\n").c_str());}
 else {SetForegroundWindow(window);save();}
 return true;
}
static void registerAction(){
 if(!g_host||actionRegistered)return;
 showCommand=g_host->Register("command_id",(void*)"REAVO_SHOW_PAD");
 if(!showCommand)return;
 showAccel.accel.cmd=(WORD)showCommand;showAccel.desc="ReaVo: Show / reset Pad window";
 actionRegistered=g_host->Register("gaccel",&showAccel)!=0;
 if(actionRegistered)hookRegistered=g_host->Register("hookcommand",(void*)commandHook)!=0;
 if(actionRegistered&&!hookRegistered){g_host->Register("-gaccel",&showAccel);actionRegistered=false;}
}
static void unregisterAction(){
 if(g_host&&hookRegistered)g_host->Register("-hookcommand",(void*)commandHook);
 if(g_host&&actionRegistered)g_host->Register("-gaccel",&showAccel);
 hookRegistered=actionRegistered=false;showCommand=0;
}
static void close(){retryPending=false;cancel();if(window&&IsWindow(window)){save();DestroyWindow(window);}window=canvas=nullptr;g_gpu[2].reset();g_gpuActive[2]=false;controls={};buses={};UnregisterClassW(L"ReaVoWidePadCanvasV14",g_dll);UnregisterClassW(L"ReaVoWidePadFrameV14",g_dll);}
}
