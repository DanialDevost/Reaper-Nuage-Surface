// Standalone ReaVo wide Pad. Included after MasterMFD to reuse its
// validated host bindings, but never its window, model, cells or page state.
#include "reavo_xynergi_layout.h"
#include "reavo_pad_window.h"
#include "reavo_pad_art.h"
#include "reavo_pad_actions.h"
namespace ReaVoDeckHost {
 static bool showingMonitor();
 static void drawMonitor(HDC);
 static int monitorHit(int,int);
 static void padPress(int);
 static void padMode(bool);
}
namespace ReaVoPad {
using namespace ReaVoWideLayout;
using MasterMFD::Binding;
namespace Keys=ReaVoPadActions;
static HWND window=nullptr,canvas=nullptr;
static int modeIndex=1,bank=0,trackBank=0,megaMode=5;
static ReaProject* bankProject=nullptr;
static SelectionIdentity padAnchor,padLastPress;
static ULONGLONG padLastAt=0;
static bool pressShift=false;
static unsigned repeatedVK=0;static ULONGLONG repeatedAt=0;
static constexpr int totalH=325;
static int (*padCount)(ReaProject*)=nullptr;
static MediaTrack* (*padTrack)(ReaProject*,int)=nullptr;
static MediaTrack* (*padMaster)(ReaProject*)=nullptr;
static void (*padSelect)(MediaTrack*,bool)=nullptr;
static void (*padOnly)(MediaTrack*)=nullptr;
static int (*padColor)(MediaTrack*)=nullptr;
static Box selector(int i){return {4+i*74,245,70,72};}
static bool padEligible(MediaTrack* t){return routeValid(t)&&!isControlRoomTrack(t);}
static std::vector<MediaTrack*> eligibleTracks(){
 std::vector<MediaTrack*> out;
 if(padCount&&padTrack)for(int i=0,n=padCount(nullptr);i<n;++i){auto* t=padTrack(nullptr,i);if(padEligible(t))out.push_back(t);}
 return out;
}
static void resetDouble(){padLastPress.set(nullptr);padLastAt=0;}
static void clampBank(int count){
 auto* project=wheelProject();if(project!=bankProject){bankProject=project;trackBank=0;padAnchor.set(nullptr);resetDouble();}
 trackBank=Keys::clampBank(trackBank,count);
}
static MediaTrack* bankTrack(const std::vector<MediaTrack*>& tracks,int i){
 int n=Keys::trackIndex(trackBank,i);return i>=0&&i<Keys::slots&&n>=0&&n<(int)tracks.size()?tracks[n]:nullptr;
}
static void selectionFeedback(MediaTrack* t){
 if(trackIsSelected(t))g_primarySelection.set(t);
 else if(!trackIsSelected(g_primarySelection.get()))g_primarySelection.set(focusedTrack());
 if(g_channelSettings)reconcileChannelSettings();
 redrawNuageRacks();
}
static void selectTrackSlot(int slot,bool shift){
 if(!padSelect||!apiGetVal)return;
 auto tracks=eligibleTracks();clampBank((int)tracks.size());auto* t=bankTrack(tracks,slot);if(!t){resetDouble();return;}
 const auto now=GetTickCount64();
 auto kind=Keys::selection(shift,padLastPress.get()==t,now-padLastAt);
 const bool busy=g_surfaceSelectionBusy;g_surfaceSelectionBusy=true;g_pendingSelectionBank.set(nullptr);
 auto set=[&](MediaTrack* tr,bool on){if(routeValid(tr)&&(apiGetVal(tr,"I_SELECTED")>.5)!=on)padSelect(tr,on);};
 auto clear=[&](){if(padMaster)set(padMaster(nullptr),false);for(int i=0,n=padCount(nullptr);i<n;++i)set(padTrack(nullptr,i),false);};
 if(kind==Keys::Range){
  auto first=std::find(tracks.begin(),tracks.end(),padAnchor.get());
  if(first==tracks.end())first=std::find(tracks.begin(),tracks.end(),g_selectionAnchor.get());
  if(first==tracks.end())first=std::find(tracks.begin(),tracks.end(),g_primarySelection.get());
  auto last=std::find(tracks.begin(),tracks.end(),t);
  if(first==tracks.end())first=last;
  padAnchor.set(*first);g_selectionAnchor.set(*first);
  clear();for(auto it=std::min(first,last);it<=std::max(first,last);++it)set(*it,true);
  resetDouble();
 }else if(kind==Keys::Exclusive){
  if(padOnly)padOnly(t);else{clear();set(t,true);}
  padAnchor.set(t);g_selectionAnchor.set(t);resetDouble();
 }else{
  set(t,!trackIsSelected(t));if(trackIsSelected(t)){padAnchor.set(t);g_selectionAnchor.set(t);}
  padLastPress.set(t);padLastAt=now;
 }
 g_surfaceSelectionBusy=busy;selectionFeedback(t);
 // Use the same stopped-jog Auto Select behavior as the Artist Transport.
 if(g_wheelAutoSelect&&g_wheelMode==WheelMode::Jog)selectWheelObjects();
}
static void noteKeyboardMessage(const MSG* msg){
 if(msg->message==WM_KEYDOWN||msg->message==WM_SYSKEYDOWN){
  repeatedVK=(msg->lParam&(1LL<<30))?unsigned(msg->wParam):0;repeatedAt=GetTickCount64();
 }else if(msg->message==WM_KEYUP||msg->message==WM_SYSKEYUP){repeatedVK=0;}
}
static bool repeatTrackKey(int slot){
 unsigned vk=slot==9?'0':unsigned('1'+slot);
 return repeatedVK==vk&&GetTickCount64()-repeatedAt<120&&(GetAsyncKeyState(vk)&0x8000);
}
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
static COLORREF background=RGB(166,165,164),surface=RGB(205,208,216),edge=RGB(105,106,118),ink=RGB(28,29,38),muted=RGB(106,108,116),accent=RGB(239,225,93),green=RGB(65,91,72);
static bool art(HDC dc,const char* name,Box b){return ReaVoPadArt::draw(dc,name,b.x,b.y,b.w,b.h);}
static void inspectReference(){ReaVoPadArt::clear();ReaVoPadArt::initialize();
 const auto status=ReaVoPadArt::available()?"Original Pad artwork loaded":"Pad artwork missing or incomplete";
 WritePrivateProfileStringA("XynergiPad","AssetStatus",status,windowSettingsPath().c_str());}
static MediaTrack* trackSelected(){return channelSettingsSelection();}
static int bankCount(){return modeIndex==2?5:modeIndex==3||modeIndex==5?2:modeIndex==4?3:1;}
static std::string number(double d){char b[40]{};std::snprintf(b,sizeof(b),"%+.1f",d);return b;}
static void put(int i,Param p,Binding value={},Binding sw={},const std::string& sn=""){
 controls[i]={std::move(p),value,sw,sn};
}
static void model(){
 controls={};buses={};if(ReaVoDeckHost::showingMonitor())return;MediaTrack* tr=trackSelected();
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
 if(ReaVoDeckHost::showingMonitor()){ReaVoDeckHost::drawMonitor(dc);return;}
 fillBox(dc,{0,0,W,H},background);
 art(dc,"Dream II/Marquee.bmp",marquee);
 for(int i=0;i<7;++i)keyFace(dc,mode(i),"F"+std::to_string(i+1)+"  "+modeNames[i],modeIndex==i);
 keyFace(dc,previous,"F8  <  "+std::to_string(bank+1)+"/"+std::to_string(bankCount()),false,bank>0);
 keyFace(dc,next,"F9  >  "+std::to_string(bank+1)+"/"+std::to_string(bankCount()),false,bank+1<bankCount());
 keyFace(dc,alt,"F10  ALT",alternate,modeIndex==1||modeIndex==2||modeIndex==3);
 keyFace(dc,page,std::string("F11 Home: ")+Keys::megaNames[megaMode],false);
 keyFace(dc,reload,"F12  Reload Art",false);
 MediaTrack* tr=trackSelected();const bool ready=routeValid(tr)&&apiGetVal;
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
 auto* master=padMaster?padMaster(nullptr):nullptr;
 if(master){const int count=std::clamp(channelCount(master),1,16),bw=std::max(2,113/count);
  for(int i=0;i<count;++i){int x=meter.x+23+i*bw;double a=apiGetTrackUIPeak?apiGetTrackUIPeak(master,i):0;
   peakBar(dc,x,meter.y+31,std::max(1,bw-3),118,a);
   txt(dc,{x-1,meter.y+149,bw,16},count==2?(i?"R":"L"):std::to_string(i+1),10,ink);
  }
 }
 txt(dc,{meter.x,meter.y+2,meter.w,20},"MASTER",12,ink);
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
 if(*edgeEditStatus())txt(dc,help,edgeEditStatus(),18,ink,true,true);
 else if(!ReaVoPadArt::available())txt(dc,help,"Install Pad assets",12,ink);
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
static void drawAll(HDC dc){draw(dc);fillBox(dc,{0,H,W,totalH-H},RGB(32,39,46));auto tracks=eligibleTracks();clampBank((int)tracks.size());
 for(int i=0;i<Keys::slots;++i){auto b=selector(i);auto* t=bankTrack(tracks,i);bool sel=trackIsSelected(t);int c=t&&padColor?padColor(t):0;COLORREF col=c?COLORREF(c&0xffffff):RGB(74,83,94);fillBox(dc,b,sel?RGB(255,255,255):edge);fillBox(dc,{b.x+3,b.y+3,b.w-6,b.h-6},t?col:RGB(45,49,54));
 COLORREF fg=t&&(GetRValue(col)*299+GetGValue(col)*587+GetBValue(col)*114>150000)?RGB(15,15,15):RGB(255,255,255);
 txt(dc,{b.x+4,b.y+3,b.w-8,13},i==9?"0":std::to_string(i+1),10,fg,false,true);
 if(t){txt(dc,{b.x,b.y+15,b.w,26},std::to_string((int)apiGetVal(t,"IP_TRACKNUMBER")),20,fg,true,true);txt(dc,{b.x+2,b.y+41,b.w-4,24},trackName(t,Keys::trackIndex(trackBank,i)),10,fg);}}
 keyFace(dc,selector(10),"ALL  `",false,!tracks.empty());
 keyFace(dc,selector(11),"UP  -",false,trackBank>0);
 keyFace(dc,selector(12),"DOWN  +",false,trackBank<Keys::lastBank((int)tracks.size()));
}
static void paint(HWND hwnd){
 PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);RECT r{};GetClientRect(hwnd,&r);int w=r.right,h=r.bottom;
 if(w>0&&h>0){model();bool presented=false;
  if(gpuRequested()&&!gpuFailed&&!g_gpu[2].prepare(hwnd,w,h)){gpuFailed=true;g_gpuActive[2]=false;}
  if(gpuRequested()&&!gpuFailed){
   g_gpuActive[2]=true;g_gpu[2].clearCurves();g_gpu[2].setSceneScale(float(w)/W,float(h)/totalH);
   {GPUPaintScope scope(2,true);drawAll(nullptr);}
   presented=g_gpu[2].setRamp(meterRamp(),g_rackTintRevision,meterDimRamp())&&g_gpu[2].present([](NuageGPU::Renderer&){});
   if(!presented){g_gpu[2].reset();g_gpuActive[2]=false;gpuFailed=true;}
  }
  if(!presented){g_gpuActive[2]=false;HDC mem=CreateCompatibleDC(dc);HBITMAP bitmap=CreateCompatibleBitmap(dc,w,h);
   if(mem&&bitmap){auto old=SelectObject(mem,bitmap);SetMapMode(mem,MM_ANISOTROPIC);SetWindowExtEx(mem,W,totalH,nullptr);SetViewportExtEx(mem,w,h,nullptr);drawAll(mem);SetMapMode(mem,MM_TEXT);BitBlt(dc,0,0,w,h,mem,0,0,SRCCOPY);SelectObject(mem,old); }
   if(bitmap)DeleteObject(bitmap);if(mem)DeleteDC(mem);
  }
 }
 EndPaint(hwnd,&ps);
}
static int hit(int x,int y){
 for(int i=0;i<13;++i)if(contains(selector(i),x,y))return Keys::trackFirst+i;
 for(int i=0;i<7;++i)if(contains(mode(i),x,y))return Keys::softCommand(i);
 if(contains(previous,x,y))return Keys::softCommand(7);if(contains(next,x,y))return Keys::softCommand(8);
 if(contains(alt,x,y))return Keys::softCommand(9);if(contains(page,x,y))return Keys::softCommand(10);if(contains(reload,x,y))return Keys::softCommand(11);
 if(ReaVoDeckHost::showingMonitor())return ReaVoDeckHost::monitorHit(x,y);
 for(int i=0;i<8;++i){if(contains(encoder(i),x,y))return i;if(contains(key(i),x,y))return 20+i;if(contains(bus(i),x,y))return 40+i;}
 if(contains(mainBus,x,y))return 50;
 if(contains(state(0),x,y))return 61;if(contains(state(1),x,y))return 60;if(contains(state(4),x,y))return 62;if(contains(fader,x,y))return 80;
 return -1;
}
static void point(HWND h,LPARAM lp,int& x,int& y){RECT r{};GetClientRect(h,&r);x=logicalX((short)LOWORD(lp),r.right);y=r.bottom?int(double((short)HIWORD(lp))*totalH/r.bottom):-1;}
static void cancel(){press=-1;dragging=dragMoved=false;drag={};pressedBinding={};pressTrack.clear();}
static bool dispatch(int id,bool shift=false){
 if(id>=400&&id<412&&ReaVoDeckHost::showingMonitor()){ReaVoDeckHost::padPress(id-400+12);return true;}
 if(id>=Keys::trackFirst&&id<Keys::all){if(g_edgeProject)finishWheelUndo();selectTrackSlot(id-Keys::trackFirst,shift);return true;}
 if(id==Keys::all){
  if(g_edgeProject)finishWheelUndo();
  auto tracks=eligibleTracks();clampBank((int)tracks.size());resetDouble();
  const bool busy=g_surfaceSelectionBusy;g_surfaceSelectionBusy=true;g_pendingSelectionBank.set(nullptr);
  if(padSelect)for(auto* t:tracks)if(!trackIsSelected(t))padSelect(t,true);
  g_surfaceSelectionBusy=busy;selectionFeedback(g_primarySelection.get());
  if(g_wheelAutoSelect&&g_wheelMode==WheelMode::Jog)selectWheelObjects();return true;
 }
 if(id==Keys::bankUp||id==Keys::bankDown){auto tracks=eligibleTracks();clampBank((int)tracks.size());trackBank=Keys::clampBank(trackBank+(id==Keys::bankUp?-1:1),(int)tracks.size());resetDouble();return true;}
 if(id>=Keys::megaFirst&&id<Keys::megaFirst+Keys::megaModes){megaMode=id-Keys::megaFirst;ReaVoDeckHost::padMode(megaMode==2);return true;}
 if(id==Keys::home){ReaVoDeckHost::padMode(false);finishWheelUndo();g_editEdgeChoice=ReaVoEdgeEdit::Choice::Clip;setWheelSelectionTool(false);setWheelMode(WheelMode::Jog);megaMode=5;bank=0;alternate=false;return true;}
 if(id>=Keys::softFirst&&id<Keys::softFirst+Keys::softKeys){
  int i=id-Keys::softFirst;
  if(ReaVoDeckHost::showingMonitor()){ReaVoDeckHost::padPress(i);return true;}
  if(i<7){modeIndex=i;bank=0;alternate=false;}
  else if(i==7)bank=std::max(0,bank-1);
  else if(i==8)bank=std::min(bankCount()-1,bank+1);
  else if(i==9){if(modeIndex==1||modeIndex==2||modeIndex==3)alternate=!alternate;}
  else if(i==10)dispatch(Keys::home);
  else if(i==11)inspectReference();
  return true;
 }
 return false;
}
static void click(int id){
 if(dispatch(id,pressShift))return;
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
 case WM_LBUTTONDBLCLK:{int x,y;point(h,lp,x,y);if(hit(x,y)<0){ShowWindow(window,IsZoomed(window)?SW_RESTORE:SW_MAXIMIZE);return 0;}}
 [[fallthrough]];
 case WM_LBUTTONDOWN:{int x,y;point(h,lp,x,y);model();press=hit(x,y);pressShift=(wp&MK_SHIFT)!=0;pressTrack=focusGuid(trackSelected());
  pressedBinding={};if(press>=0&&press<8)pressedBinding=controls[press].value;else if(press>=20&&press<28)pressedBinding=controls[press-20].sw;else if(press>=40&&press<48)pressedBinding=buses[press-40];
  if(press==80&&routeValid(trackSelected()))pressedBinding=MasterMFD::base(trackSelected(),MasterMFD::BVolume);
  if((press>=0&&press<8)||press==80){drag=pressedBinding;dragging=MasterMFD::valid(drag)&&!drag.sw&&drag.kind!=MasterMFD::BInsert;if(dragging){dragStart=y;dragNorm=MasterMFD::norm(drag);dragMoved=false;}}
  if(press>=0)SetCapture(h);else {ReleaseCapture();SendMessageW(window,WM_NCLBUTTONDOWN,HTCAPTION,0);}return 0;}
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
static void resize(){if(!window||!canvas)return;RECT r{};GetClientRect(window,&r);double scale=std::min(double(r.right)/W,double(r.bottom)/totalH);Box b{(r.right-int(W*scale))/2,0,int(W*scale),int(totalH*scale)};MoveWindow(canvas,b.x,b.y,b.w,b.h,TRUE);InvalidateRect(window,nullptr,TRUE);}
static void save(){if(!window)return;WINDOWPLACEMENT p{};p.length=sizeof(p);if(!GetWindowPlacement(window,&p))return;auto ini=windowSettingsPath();auto putInt=[&](const char* k,int v){auto str=std::to_string(v);WritePrivateProfileStringA("XynergiPad",k,str.c_str(),ini.c_str());};putInt("Left",p.rcNormalPosition.left);putInt("Top",p.rcNormalPosition.top);putInt("Right",p.rcNormalPosition.right);putInt("Bottom",p.rcNormalPosition.bottom);putInt("Maximized",IsZoomed(window)?1:0);}
static LRESULT CALLBACK frameProc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
 switch(msg){
 case WM_NCLBUTTONDBLCLK:if(wp==HTCAPTION){ShowWindow(h,IsZoomed(h)?SW_RESTORE:SW_MAXIMIZE);return 0;}break;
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
   const RECT r=ReaVoPadWindow::defaultBounds(g_host->hwnd_main,W,totalH);
   ShowWindow(window,SW_RESTORE);
   SetWindowPos(window,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_SHOWWINDOW);
  }else ShowWindow(window,IsZoomed(window)?SW_SHOWMAXIMIZED:SW_RESTORE);
  resize();InvalidateRect(canvas,nullptr,FALSE);startupStatus("existing Pad shown",0);return IsWindowVisible(window)!=FALSE;
 }
 padCount=(decltype(padCount))g_host->GetFunc("CountTracks");padTrack=(decltype(padTrack))g_host->GetFunc("GetTrack");padMaster=(decltype(padMaster))g_host->GetFunc("GetMasterTrack");padSelect=(decltype(padSelect))g_host->GetFunc("SetTrackSelected");padOnly=(decltype(padOnly))g_host->GetFunc("SetOnlyTrackSelected");padColor=(decltype(padColor))g_host->GetFunc("GetTrackColor");
 getCursor=(decltype(getCursor))g_host->GetFunc("GetCursorPositionEx");getPlay=(decltype(getPlay))g_host->GetFunc("GetPlayPositionEx");formatPos=(decltype(formatPos))g_host->GetFunc("format_timestr_pos");
 inspectReference();gpuFailed=false;
 auto ini=windowSettingsPath();const RECT fallback=ReaVoPadWindow::defaultBounds(g_host->hwnd_main,W,totalH);
 RECT bounds{(LONG)GetPrivateProfileIntA("XynergiPad","Left",fallback.left,ini.c_str()),(LONG)GetPrivateProfileIntA("XynergiPad","Top",fallback.top,ini.c_str()),(LONG)GetPrivateProfileIntA("XynergiPad","Right",fallback.right,ini.c_str()),(LONG)GetPrivateProfileIntA("XynergiPad","Bottom",fallback.bottom,ini.c_str())};
 if(resetPosition||!ReaVoPadWindow::usableBounds(bounds))bounds=fallback;
 auto result=ReaVoPadWindow::create(g_dll,L"ReaVoWidePadFrameV15",L"ReaVoWidePadCanvasV15",frameProc,canvasProc,bounds,W,totalH);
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
struct PadAction{std::string id,label;int op=0,cmd=0;bool shift=false,registered=false;gaccel_register_t accel{};};
static std::array<PadAction,42> actions{};
static bool commandHook(int cmd,int){
 if(showCommand&&cmd==showCommand){
  retryPending=false;
  if(!open(true)){if(stripConsole)stripConsole((std::string("ReaVo Pad could not open: ")+lastStartup+"\n").c_str());}
  else {SetForegroundWindow(window);save();}
  return true;
 }
 for(auto& a:actions)if(a.registered&&cmd==a.cmd){
  if(a.op>=Keys::trackFirst&&a.op<Keys::all&&repeatTrackKey(a.op-Keys::trackFirst))return true;
  dispatch(a.op,a.shift);if(canvas)InvalidateRect(canvas,nullptr,FALSE);return true;
 }
 return false;
}
static void registerAction(){
 if(!g_host||hookRegistered)return;
 padCount=apiCountTracks;padTrack=apiGetTrack;padMaster=apiGetMasterTrack;padSelect=apiSetTrackSelected;padOnly=apiSetOnlySelected;
 g_wheelAutoSelect=true;refreshWheelActions();
 hookRegistered=g_host->Register("hookcommand",(void*)commandHook)!=0;if(!hookRegistered)return;
 showCommand=g_host->Register("command_id",(void*)"REAVO_SHOW_PAD");
 if(showCommand){showAccel.accel.cmd=(WORD)showCommand;showAccel.desc="ReaVo: Show / reset Pad window";actionRegistered=g_host->Register("gaccel",&showAccel)!=0;}
 int n=0;
 auto add=[&](std::string id,std::string label,int op,bool shift=false){
  auto& a=actions[n++];a.id="REAVO_"+id;a.label="ReaVo: "+label;a.op=op;a.shift=shift;
  a.cmd=g_host->Register("command_id",(void*)a.id.c_str());
  if(a.cmd){a.accel.accel.cmd=(WORD)a.cmd;a.accel.desc=a.label.c_str();a.registered=g_host->Register("gaccel",&a.accel)!=0;}
 };
 for(int i=0;i<Keys::slots;++i){auto num=std::to_string(i+1);if(i<9)num="0"+num;
  add("PAD_TRACK_"+num,"Pad track "+num,Keys::trackCommand(i));
  add("PAD_RANGE_"+num,"Pad track range "+num,Keys::trackCommand(i),true);}
 add("PAD_ALL","Pad select all tracks",Keys::all);add("PAD_BANK_UP","Pad bank up",Keys::bankUp);add("PAD_BANK_DOWN","Pad bank down",Keys::bankDown);
 for(int i=0;i<Keys::softKeys;++i){auto num=std::to_string(i+1);if(i<9)num="0"+num;add("PAD_SOFT_"+num,"Pad softkey "+num,Keys::softCommand(i));}
 add("PAD_HOME","Pad home / Editor mode",Keys::home);
 for(int i=0;i<Keys::megaModes;++i)add(std::string("MODE_")+Keys::megaNames[i],std::string("MegaMode - ")+Keys::megaNames[i],Keys::megaFirst+i);
}
static void unregisterAction(){
 if(g_host&&hookRegistered)g_host->Register("-hookcommand",(void*)commandHook);
 if(g_host&&actionRegistered)g_host->Register("-gaccel",&showAccel);
 if(g_host)for(auto& a:actions){if(a.registered)g_host->Register("-gaccel",&a.accel);a=PadAction{};}
 hookRegistered=actionRegistered=false;showCommand=0;resetDouble();padAnchor.set(nullptr);bankProject=nullptr;
}
static void close(){retryPending=false;cancel();if(window&&IsWindow(window)){save();DestroyWindow(window);}window=canvas=nullptr;g_gpu[2].reset();g_gpuActive[2]=false;controls={};buses={};ReaVoPadArt::clear();UnregisterClassW(L"ReaVoWidePadCanvasV15",g_dll);UnregisterClassW(L"ReaVoWidePadFrameV15",g_dll);}
}
