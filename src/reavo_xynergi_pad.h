// Standalone ReaVo wide Pad. Included after MasterMFD to reuse its
// validated host bindings, but never its window, model, cells or page state.
#include "reavo_xynergi_layout.h"
#include "reavo_pad_window.h"
#include "reavo_pad_art.h"
#include "reavo_mixer_softkeys.h"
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
static ReaVoMixKeys::Page mixPage=ReaVoMixKeys::Page::Root;
static int faderPage=0;
static bool panPreToggle=false;
static std::string mixMessage;
static std::unordered_map<int,ReaVoMixKeys::Entry> mixBindings;
static std::unordered_map<int,ReaVoMixKeys::ArtDef> mixArt;
static std::array<int,10> mixerButtons(){return ReaVoMixKeys::buttons(mixPage,faderPage);}
static Box mixerSoftBox(int i){return i<5?mode(i):Box{96+(i-5)*130,204,130,33};}
static std::string mixLabel(int id){
 if(id<0)return ReaVoMixKeys::fallback(id);
 auto found=mixBindings.find(id);
 if(found!=mixBindings.end()&&!found->second.label.empty())return found->second.label;
 return ReaVoMixKeys::fallback(id);
}

static COLORREF background=RGB(166,165,164),surface=RGB(205,208,216),edge=RGB(105,106,118),ink=RGB(28,29,38),muted=RGB(106,108,116),accent=RGB(239,225,93),green=RGB(65,91,72);
static bool art(HDC dc,const char* name,Box b){return ReaVoPadArt::draw(dc,name,b.x,b.y,b.w,b.h);}
static void inspectReference(){ReaVoPadArt::clear();ReaVoPadArt::initialize();
 const auto status=ReaVoPadArt::available()?"Original Pad artwork loaded":"Pad artwork missing or incomplete";
 WritePrivateProfileStringA("XynergiPad","AssetStatus",status,windowSettingsPath().c_str());
 mixBindings=ReaVoMixKeys::parseMixerMM(ReaVoPadArt::layoutText("Xynergi/Factory/MixerMM.txt"));
 mixArt=ReaVoMixKeys::parseMixerArtwork(ReaVoPadArt::layoutText("MFX4Layouts/Mixer2.txt"));
 const auto layoutStatus=std::string("MixerMM bindings: ")+std::to_string(mixBindings.size())+
  ", MFX4 button definitions: "+std::to_string(mixArt.size());
 WritePrivateProfileStringA("XynergiPad","MixerLayoutStatus",layoutStatus.c_str(),windowSettingsPath().c_str());
 mixMessage=mixBindings.empty()?"Xynergi.zip missing: using built-in key labels":"Factory MixerMM key mappings loaded";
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
  for(int i=0;i<8;++i){int band=3-(i%4),k=(i<4?1:0)+(alternate?2:0);const char* suffix[]={"Gain","Frequency","Type","Q"};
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
 if(!art(dc,on?"Dream II/softkeybackground.bmp":"Dream II/SoftKeyBackGround Off.BMP",b)){
  fillBox(dc,b,edge);fillBox(dc,{b.x+3,b.y+3,b.w-6,b.h-6},on?RGB(75,135,201):surface);
 }
 txt(dc,b,name,13,enabled?(on?RGB(250,250,250):ink):muted,true,false);
}
static bool mixKeyActive(int id,MediaTrack* tr){
 if(ReaVoMixKeys::isMode(id))return modeIndex==ReaVoMixKeys::modeIndex(id);
 if(id==606)return mixPage==ReaVoMixKeys::Page::Mix;
 if(id==607)return mixPage==ReaVoMixKeys::Page::Faders;
 if(id==506)return mixPage==ReaVoMixKeys::Page::Automation;
 if(id==409)return AutomationPanel::getMode&&AutomationPanel::getMode()==6;
 if(id==410)return routeValid(tr)&&apiGetVal&&apiGetVal(tr,"I_SOLO")>.5;
 if(id==411)return routeValid(tr)&&apiGetVal&&apiGetVal(tr,"B_MUTE")>.5;
 if(id==513)return routeValid(tr)&&apiGetVal&&apiGetVal(tr,"I_AUTOMODE")==3;
 if(id==514)return routeValid(tr)&&apiGetVal&&apiGetVal(tr,"I_AUTOMODE")==1;
 return false;
}
static void paintMixerKey(HDC dc,int slot,MediaTrack* tr){
 const int id=mixerButtons()[slot];const auto b=mixerSoftBox(slot);
 const bool active=mixKeyActive(id,tr),enabled=ReaVoMixKeys::isSupported(id);
 const std::string basename=ReaVoMixKeys::isMode(id)?"Background Pink ":id<0?"Background Blue ":"Background Teal ";
 const std::string asset=std::string("Xynergi/Factory/Resources/")+basename+(active?"On.bmp":"Off.bmp");
 if(!art(dc,asset.c_str(),b))keyFace(dc,b,"",active,enabled);
 const auto labelValue=mixLabel(id);
 txt(dc,{b.x+4,b.y+2,b.w-8,b.h-4},labelValue,12,enabled?(active?RGB(255,255,255):ink):RGB(112,112,112),true,true);
}
static void darkField(HDC dc,Box b,const std::string& value,int px,COLORREF c=RGB(232,236,231)){
 txt(dc,b,value,px,c,true,true);
}
static void graphFace(HDC dc,MediaTrack* tr){
 const char* file=modeIndex==2?"MFX4/XYN - DYN.BMP":modeIndex==3?"MFX4/XYN - AUX.bmp":modeIndex==4?"MFX4/XYN - PAN.BMP":modeIndex==5?"MFX4/XYN - BLANK.bmp":"MFX4/XYN - EQ.BMP";
 const bool original=art(dc,file,graph);
 const Box plot{graph.x+7,graph.y+37,graph.w-14,123};
 if(!original){fillBox(dc,graph,surface);fillBox(dc,plot,RGB(44,67,112));}
 const char* title=modeIndex==2?"Dynamics":modeIndex==3?"Auxiliary":modeIndex==4?"Panner":modeIndex==5?"Inserts":modeIndex==6?"Filters":"Equaliser";
 txt(dc,{graph.x+7,graph.y+3,graph.w-14,29},title,13,ink,false);
 if(!routeValid(tr)){txt(dc,plot,"No channel",12,RGB(235,235,235));return;}
 RenderCacheScope cache;
 if(modeIndex==0||modeIndex==1||modeIndex==6)paintNuageEQGraph(dc,tr,channelEQFX(tr),plot.x,plot.y,plot.w,plot.h,modeIndex==6,false,false,true);
 else if(modeIndex==4){
  int fx=surroundPanFX(tr);
  double n=.5;
  if(fx>=0){auto b=MasterMFD::fxBind(tr,fx,panParameter(tr,fx,0,0));if(MasterMFD::valid(b))n=MasterMFD::norm(b);}
  else {auto b=MasterMFD::nativePanBind(tr,nativePanControl(tr,0,0));if(MasterMFD::valid(b))n=MasterMFD::norm(b);}
  int x=plot.x+4+int(clamp01(n)*(plot.w-8)),y=plot.y+plot.h/2;
  rect(dc,x-3,y-3,7,7,accent);
 }else if(modeIndex==2){
  txt(dc,{plot.x+3,plot.y+6,plot.w-6,23},stripTitle(tr,bank),13,RGB(244,244,244));
  const double gr=meterGR(tr,bank);
  txt(dc,{plot.x+3,plot.y+40,plot.w-6,24},gr>=0?number(-gr)+" dB GR":"No GR data",13,RGB(244,244,244));
  if(gr>=0)rect(dc,plot.x+5,plot.y+78,int((plot.w-10)*clamp01(gr/24)),8,accent);
 }else if(modeIndex==3){
  for(int i=0;i<(bank?4:8);++i){auto p=sendRead(tr,i+bank*8,false);int x=plot.x+4+i*14;int h=int(88*clamp01(p.norm));rect(dc,x,plot.y+94-h,9,h,accent);txt(dc,{x-2,plot.y+96,14,20},std::to_string(i+bank*8+1),9,RGB(245,245,245));}
 }else{txt(dc,{graph.x+4,graph.y+52,graph.w-8,50},"FX "+std::to_string(bank*8+1)+"–"+std::to_string(bank*8+8),13,ink);}
}
static void peakBar(HDC dc,int x,int y,int w,int h,double amp){
 fillBox(dc,{x,y,w,h},RGB(66,69,77));
 int length=int(h*clamp01((ampDB(amp)+50)/50));
 if(length>0)rect(dc,x,y+h-length,w,length,amp>=1?RGB(185,56,43):green);
}
static void draw(HDC dc){
 fillBox(dc,{0,0,W,H},background);
 art(dc,"Dream II/Marquee.bmp",marquee);
 MediaTrack* tr=trackSelected();const bool ready=routeValid(tr)&&apiGetVal;
 for(int i=0;i<10;++i)paintMixerKey(dc,i,tr);
 keyFace(dc,mode(5),mixPage==ReaVoMixKeys::Page::Faders?"NEXT AUX":(panPreToggle?"PRE":"PAN"),
  mixPage==ReaVoMixKeys::Page::Faders||modeIndex==4||modeIndex==6);
 keyFace(dc,reload,mixPage==ReaVoMixKeys::Page::Root?"MORE":"BACK",
  mixPage!=ReaVoMixKeys::Page::Root);
 graphFace(dc,tr);
 if(!art(dc,"MFX4/Signal path background.bmp",path)){
  fillBox(dc,path,surface);fillBox(dc,track,RGB(14,18,18));fillBox(dc,routing,RGB(14,18,18));
  fillBox(dc,{path.x+146,path.y+43,39,120},RGB(14,18,18));fillBox(dc,{path.x+247,path.y+43,35,120},RGB(14,18,18));
  art(dc,"MFX4/Fader Background.bmp",fader);
 }
 darkField(dc,track,ready?trackName(tr,0):"No channel",21);
 const char* stateNames[]={"Solo","Mute","Insert","Safe","ARM","Auto"};
 for(int i=0;i<6;++i){
  bool active=ready&&(i==0?apiGetVal(tr,"I_SOLO")>.5:i==1?apiGetVal(tr,"B_MUTE")>.5:i==4?apiGetVal(tr,"I_RECARM")>.5:i==5?apiGetVal(tr,"I_AUTOMODE")!=0:false);
  txt(dc,state(i),stateNames[i],12,active?accent:RGB(128,135,133));
 }
 for(int i=0;i<8;++i){bool has=MasterMFD::valid(buses[i]);txt(dc,bus(i),"B"+std::to_string(i+1),12,has&&MasterMFD::active(buses[i])?accent:RGB(125,132,130));}
 darkField(dc,mainBus,"MAIN",13,ready&&pathSwitchState(tr,true)?accent:RGB(125,132,130));
 const char* proc[]={"EQ","Cmp","Exp","Lim"};
 for(int i=0;i<4;++i)txt(dc,{path.x+248,path.y+45+i*29,32,25},proc[i],12,RGB(130,138,135));
 if(ready){
  const double db=ampDB(surfaceVolume(tr));
  // Artwork's fader scale is piecewise, with increased resolution near unity.
  const std::array<double,8> dbs{{12,0,-10,-20,-40,-70,-90,-100}};
  const std::array<int,8> ys{{14,56,87,103,119,137,153,163}};
  double py=ys.back();
  for(size_t i=1;i<dbs.size();++i)if(db>=dbs[i]){double t=clamp01((dbs[i-1]-db)/(dbs[i-1]-dbs[i]));py=ys[i-1]+t*(ys[i]-ys[i-1]);break;}
  const int knobY=path.y+std::clamp(int(py)-16,0,139);
  if(!art(dc,"MFX4/Fader Knob.bmp",{path.x+26,knobY,16,32}))fillBox(dc,{path.x+25,knobY,18,24},edge);
  double a=apiGetTrackUIPeak?apiGetTrackUIPeak(tr,0):0,b=apiGetTrackUIPeak?apiGetTrackUIPeak(tr,1):0;
  peakBar(dc,path.x+91,path.y+46,25,107,std::max(a,b));
  darkField(dc,{path.x+57,path.y+7,81,26},number(ampDB(surfaceVolume(tr)))+" dB",13);
 }
 if(!art(dc,"MFX4/XYN - METERS.bmp",meter))fillBox(dc,meter,surface);
 if(ready){const int count=std::clamp(channelCount(tr),1,16),bw=std::max(2,113/count);
  for(int i=0;i<count;++i){int x=meter.x+23+i*bw;double a=apiGetTrackUIPeak?apiGetTrackUIPeak(tr,i):0;
   peakBar(dc,x,meter.y+31,std::max(1,bw-3),118,a);
   txt(dc,{x-1,meter.y+149,bw,16},count==2?(i?"R":"L"):std::to_string(i+1),10,ink);
  }
 }
 fillBox(dc,info,surface);
 const Box tc{info.x+8,info.y+5,info.w-16,29};
 if(!art(dc,"MFX4/Timecode background.bmp",tc))fillBox(dc,tc,RGB(12,18,18));
 const bool playing=apiPlayState&&(apiPlayState()&1);const double pos=playing&&getPlay?getPlay(nullptr):getCursor?getCursor(nullptr):0;
 char time[96]{};if(formatPos)formatPos(pos,time,sizeof(time),5);else std::snprintf(time,sizeof(time),"%.03f s",pos);
 darkField(dc,tc,time,23);
 txt(dc,{info.x+8,info.y+38,99,23},"Range Length:",12,ink);
 double ts=0,te=0;if(channelViewLoop)channelViewLoop(nullptr,false,false,&ts,&te,false);
 char range[80]{};if(formatPos)formatPos(std::max(0.,te-ts),range,sizeof(range),5);
 Box rangeBox{info.x+108,info.y+38,95,22};if(!art(dc,"MFX4/Range.bmp",rangeBox))fillBox(dc,rangeBox,RGB(15,17,20));darkField(dc,rangeBox,range,12);
 Box in{info.x+8,info.y+72,95,22},out{info.x+108,info.y+72,95,22};
 for(auto b:{in,out})if(!art(dc,"MFX4/Info.bmp",b))fillBox(dc,b,RGB(49,93,152));
 darkField(dc,in,ready?nuageInputRoute(tr):"",11);darkField(dc,out,ready?std::to_string(channelCount(tr))+" CH":"",11);
 Box help{info.x+8,info.y+103,info.w-16,60};if(!art(dc,"MFX4/Help Background.bmp",help))fillBox(dc,help,RGB(235,235,235));
 if(!ReaVoPadArt::available())txt(dc,help,"Install Pad assets",12,ink);
 else if(!mixMessage.empty())txt(dc,{help.x+4,help.y+2,help.w-8,help.h-4},mixMessage,10,ink);
 for(int i=0;i<8;++i){auto b=encoder(i);auto& c=controls[i];
  fillBox(dc,b,edge);fillBox(dc,{b.x+2,b.y+2,b.w-4,b.h-4},RGB(195,195,218));
  bool has=MasterMFD::valid(c.value);
  txt(dc,{b.x+2,b.y+2,b.w-4,17},c.read.title,11,ink);
  txt(dc,{b.x+2,b.y+19,b.w-4,20},c.read.value,14,ink);
  if(MasterMFD::valid(c.sw))keyFace(dc,key(i),c.switchName,MasterMFD::active(c.sw));
  else if(modeIndex==0&&(i==4||i==5))keyFace(dc,key(i),"Toggle",ready&&pathSwitchState(tr,i==5),ready&&pathSwitchAvailable(tr));
  else fillBox(dc,key(i),has?RGB(245,245,245):surface);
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
 for(int i=0;i<10;++i)if(contains(mixerSoftBox(i),x,y))return i<5?200+i:210+i-5;
 if(contains(mode(5),x,y))return 220;
 if(contains(reload,x,y))return 221;
 for(int i=0;i<8;++i){if(contains(encoder(i),x,y))return i;if(contains(key(i),x,y))return 20+i;if(contains(bus(i),x,y))return 40+i;}
 if(contains(mainBus,x,y))return 50;
 if(contains(state(0),x,y))return 61;if(contains(state(1),x,y))return 60;if(contains(state(4),x,y))return 62;if(contains(fader,x,y))return 80;
 return -1;
}
static void point(HWND h,LPARAM lp,int& x,int& y){RECT r{};GetClientRect(h,&r);x=logicalX((short)LOWORD(lp),r.right);y=logicalY((short)HIWORD(lp),r.bottom);}
static void cancel(){press=-1;dragging=dragMoved=false;drag={};pressedBinding={};pressTrack.clear();}
static void invokeMixerButton(int id){
 if(ReaVoMixKeys::isMode(id)){
  const int target=ReaVoMixKeys::modeIndex(id);
  if(target==modeIndex){
   if((GetKeyState(VK_SHIFT)&0x8000)!=0)alternate=!alternate;
   else bank=(bank+1)%std::max(1,bankCount());
  }else{modeIndex=target;bank=0;alternate=false;}
  mixMessage=mixLabel(id);return;
 }
 auto* tr=trackSelected();
 switch(id){
 case 606:mixPage=ReaVoMixKeys::Page::Mix;mixMessage="Mix menu";return;
 case 607:mixPage=ReaVoMixKeys::Page::Faders;faderPage=0;
  mixMessage="Fader targets: AUX view only (QCon flip not assigned)";return;
 case 506:mixPage=ReaVoMixKeys::Page::Automation;
  AutomationPanel::show();mixMessage="Automation panel: parameter enable controls";return;
 case 410:
  if(routeValid(tr)&&apiSoloChange&&apiGetVal)qSolo(tr,apiGetVal(tr,"I_SOLO")>.5?0:1);
  mixMessage="Selected-channel Solo";return;
 case 411:
  if(routeValid(tr)&&apiMuteChange&&apiGetVal)qMute(tr,apiGetVal(tr,"B_MUTE")>.5?0:1);
  mixMessage="Selected-channel Mute";return;
 case 513:
  if(routeValid(tr)&&apiSetAutoMode)qAuto(tr,3);
  mixMessage="IN: selected channels to Write";return;
 case 514:
  if(routeValid(tr)&&apiSetAutoMode)qAuto(tr,1);
  mixMessage="OUT: selected channels to Read";return;
 case 409:AutomationPanel::execute(5);mixMessage="Native REAPER Latch Preview";return;
 case 508:modeIndex=5;bank=0;mixMessage="Insert FX controls";return;
 default:
  if(id<0){const int aux=-id-1;modeIndex=3;bank=std::min(1,aux/8);
   mixMessage="Aux "+std::to_string(aux+1)+" view; QCon faders are NOT reassigned";return;}
  mixMessage=mixLabel(id)+" - original Dream II action not mapped to REAPER";return;
 }
}
static void click(int id){
 if(id>=200&&id<205){invokeMixerButton(mixerButtons()[id-200]);return;}
 if(id>=210&&id<215){invokeMixerButton(mixerButtons()[id-205]);return;}
 if(id==220){
  if(mixPage==ReaVoMixKeys::Page::Faders){faderPage=(faderPage+1)%3;return;}
  modeIndex=panPreToggle?6:4;panPreToggle=!panPreToggle;bank=0;alternate=false;return;
 }
 if(id==221){
  if(mixPage==ReaVoMixKeys::Page::Root)mixPage=ReaVoMixKeys::Page::Mix;
  else mixPage=ReaVoMixKeys::Page::Root;
  return;
 }
 if(id>=100&&id<107){modeIndex=id-100;bank=0;alternate=false;return;}
 if(id==110){bank=std::max(0,bank-1);return;}if(id==111){bank=std::min(bankCount()-1,bank+1);return;}
 if(id==113){inspectReference();return;}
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
  if(press==80&&routeValid(trackSelected()))pressedBinding=MasterMFD::base(trackSelected(),MasterMFD::BVolume);
  if((press>=0&&press<8)||press==80){drag=pressedBinding;dragging=MasterMFD::valid(drag)&&!drag.sw&&drag.kind!=MasterMFD::BInsert;if(dragging){dragStart=y;dragNorm=MasterMFD::norm(drag);dragMoved=false;}}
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
 inspectReference();modeIndex=1;bank=0;alternate=false;mixPage=ReaVoMixKeys::Page::Root;faderPage=0;panPreToggle=false;gpuFailed=false;
 auto ini=windowSettingsPath();const RECT fallback=ReaVoPadWindow::defaultBounds(g_host->hwnd_main,W,H);
 RECT bounds{(LONG)GetPrivateProfileIntA("XynergiPad","Left",fallback.left,ini.c_str()),(LONG)GetPrivateProfileIntA("XynergiPad","Top",fallback.top,ini.c_str()),(LONG)GetPrivateProfileIntA("XynergiPad","Right",fallback.right,ini.c_str()),(LONG)GetPrivateProfileIntA("XynergiPad","Bottom",fallback.bottom,ini.c_str())};
 if(resetPosition||!ReaVoPadWindow::usableBounds(bounds))bounds=fallback;
 auto result=ReaVoPadWindow::create(g_dll,L"ReaVoWidePadFrameV15",L"ReaVoWidePadCanvasV15",frameProc,canvasProc,bounds,W,H);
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
static void close(){retryPending=false;cancel();if(window&&IsWindow(window)){save();DestroyWindow(window);}window=canvas=nullptr;g_gpu[2].reset();g_gpuActive[2]=false;controls={};buses={};mixBindings.clear();mixArt.clear();ReaVoPadArt::clear();UnregisterClassW(L"ReaVoWidePadCanvasV15",g_dll);UnregisterClassW(L"ReaVoWidePadFrameV15",g_dll);}
}
