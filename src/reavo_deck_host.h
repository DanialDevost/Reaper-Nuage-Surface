#pragma once
#include "reavo_deck_monitor.h"
// All host calls run on the REAPER main thread.
namespace ReaVoDeckHost {
using namespace ReaVoDeckMonitor;
static ReaVoDeckNet::Server server;
static Navigation nav;
static uint64_t currentSession=0;
static ReaProject* project=nullptr;
static bool registered=false,blue=false,soloMode=true,zoomOverride=false,everConnected=false;
static WheelMode zoomPrevious=WheelMode::Jog;
static unsigned zoomRevision=0;
static ULONGLONG lastRefresh=0,ignoreUntil=0;
static bool showingMonitor(){return nav.page==Page::Monitor;}
static bool monitorReady(){return CRNative::evo()&&CRSources::ready()&&CRLevels::ready()&&CRLevels::track(0);}
static int dest(){return nav.studio?2:0;}
static bool levelArmed(){return showingMonitor()&&!zoomOverride&&monitorReady()&&CRLevels::track(dest())&&(dest()!=0||!CRLevels::referenceOn());}
static void refreshPad(){if(ReaVoPad::canvas)InvalidateRect(ReaVoPad::canvas,nullptr,FALSE);}
static bool speakerMap(const CRSpeakers::Map& m){return m.valid()&&m.standard&&m.count==12;}
static unsigned speakerMask(const CRSpeakers::Map& m){
 unsigned s=CRSpeakers::mask(m);
 if(soloMode)return s;
 if(CRSpeakers::hasMute(m))return CRSpeakers::muteMask(m);
 return mutedFromSolo(s);
}
static bool clearSpeakers(const CRSpeakers::Map& m){
 if(!speakerMap(m))return false;
 // Clear native mutes while solos still constrain output, then clear solos.
 return (!CRSpeakers::hasMute(m)||CRSpeakers::writeMute(m,0))&&CRSpeakers::write(m,0);
}
static bool changeSpeaker(Op op,int i){
 auto m=CRSpeakers::resolve();if(!speakerMap(m))return false;
 if(op==Op::Clear)return clearSpeakers(m);
 if(op==Op::SpeakerMode){
  // Require CLEAR before changing interpretation of a nonzero mask.
  if(CRSpeakers::mask(m)||CRSpeakers::muteMask(m))return false;
  soloMode=!soloMode;return true;
 }
 if(i<0||i>=12)return false;
 unsigned bit=1u<<i,old=speakerMask(m),target=old^bit;
 if(soloMode){
  if(CRSpeakers::hasMute(m)&&CRSpeakers::muteMask(m))return false;
  return CRSpeakers::write(m,target);
 }
 if(CRSpeakers::hasMute(m)){
  if(CRSpeakers::mask(m))return false;
  return CRSpeakers::writeMute(m,target);
 }
 // ReaSurroundPan revisions exposing only output solo: mute by soloing
 // the complementary outputs. Zero solo means all audible, never all muted.
 // Use the separate MON MUTE for all-speaker silence.
 if(!complementMuteAllowed(target))return false;
 return CRSpeakers::write(m,soloForMute(target));
}
static State readState(){
 State s;s.studio=nav.studio;s.ready=monitorReady();if(!s.ready)return s;
 s.studioAvailable=CRLevels::track(2)!=nullptr;if(!CRLevels::track(dest())){s.ready=false;return s;}
 s.levelArmed=levelArmed();s.fixed=CRLevels::referenceOn();double ref=0.;s.referenceAvailable=s.fixed||CRLevels::referenceLevel(ref);
 s.dim=CRLevels::dimOn();s.dimAvailable=CRLevels::fxReady(CRLevels::dimFX());
 s.mute=CRLevels::muted(dest());s.level=CRLevels::levelText(dest());s.source=CRSources::evoSelectedName(dest());
 bool allFormats=true,allSpeakers=true;for(int i=0;i<4;++i){allFormats&=CRLevels::foldAvailable(i);allSpeakers&=CRMonitors::track(i)!=nullptr;}
 for(int i=0;i<4;++i){s.speakers[i]=CRMonitors::track(i)?CRMonitors::name(i):"SPKR "+std::to_string(i+1);
  s.speakerAvailable[i]=allSpeakers&&CRMonitors::available(i)&&apiSendValue(CRMonitors::track(i),-1,CRMonitors::mainReceive(i),"B_MUTE")<.5;
  s.speakerOn[i]=CRMonitors::on(i);s.formatAvailable[i]=allFormats;s.formatOn[i]=CRLevels::foldOn(i);}
 bool safe=true;for(int i=0;i<24;++i){int recv=CRSources::evoReceive(dest(),i);if(recv==-2)safe=false;
  s.sources[i]=CRSources::evoName(i);s.sourceAvailable[i]=recv>=0;s.sourceOn[i]=CRSources::evoOn(dest(),i);}
 if(!safe)s.sourceAvailable.fill(false);
 auto m=CRSpeakers::resolve();s.speakerControl=speakerMap(m);s.solo=soloMode;s.mask=speakerMask(m);
 return s;
}
static State cachedState;
static ULONGLONG cachedAt=0;
static const State& displayState(){
 auto now=GetTickCount64();if(!cachedAt||now-cachedAt>=80){cachedState=readState();cachedAt=now;}return cachedState;
}
static void execute(const Key& k){
 if(k.op==Op::None)return;
 bool ok=false,write=false;switch(k.op){
 case Op::Speaker:write=true;ok=CRMonitors::choose(k.arg);break;
 case Op::Source:write=true;ok=CRSources::evoChoose(dest(),k.arg);break;
 case Op::Format:write=true;ok=CRLevels::chooseFold(k.arg);break;
 case Op::Fixed:write=true;ok=CRLevels::toggleReference();break;
 case Op::Dim:write=true;ok=CRLevels::toggleDim();break;
 case Op::Mute:write=true;ok=CRLevels::toggleMute(dest());break;
 case Op::SpeakerChannel:case Op::SpeakerMode:case Op::Clear:write=true;ok=changeSpeaker(k.op,k.arg);break;
 default:
  if(k.op==Op::Mode||k.op==Op::Monitor||k.op==Op::Edit){ReaVoPad::cancel();if(ReaVoPad::canvas&&GetCapture()==ReaVoPad::canvas)ReleaseCapture();}
  nav.apply(k.op);ignoreUntil=GetTickCount64()+150;break;
 }
 if(write)CRPanel::changed(ok);cachedAt=0;refreshPad();lastRefresh=0;
}
static Key controlKey(const State& s,int i){
 bool main=s.ready&&!s.studio;
 if(i<4)return key(s.speakers[i],Op::Speaker,i,main&&s.speakerAvailable[i],s.speakerOn[i]);
 const char* formats[]={"7.1.4","7.1","STEREO","MONO"};
 if(i<8)return key(formats[i-4],Op::Format,i-4,main&&s.formatAvailable[i-4],s.formatOn[i-4]);
 if(i==8)return key(s.studio?"STUDIO 01":"CONTROL ROOM",Op::Destination,0,s.studio||(s.ready&&s.studioAvailable),s.studio);
 if(i==9)return key("FIXED",Op::Fixed,0,main&&s.referenceAvailable,s.fixed);
 if(i==10)return key("DIM",Op::Dim,0,main&&s.dimAvailable,s.dim);
 if(i==11)return key("MUTE",Op::Mute,0,s.ready,s.mute);
 return {};
}
static void padPress(int i){if(showingMonitor())execute(i<12?sourceKey(nav,readState(),i):controlKey(readState(),i-12));}
static void leaveZoom();
static void padMode(bool monitor){leaveZoom();execute(key("MODE",monitor?Op::Monitor:Op::Edit));}
static ReaVoWideLayout::Box monitorBox(int i){
 return {105+(i%6)*127,41+(i/6)*33,123,29};
}
static int monitorHit(int x,int y){
 for(int i=0;i<12;++i)if(ReaVoWideLayout::contains(monitorBox(i),x,y))return 400+i;
 return -1;
}
static void drawMonitor(HDC dc){
 using namespace ReaVoPad;using namespace ReaVoWideLayout;
 const auto& s=displayState();fillBox(dc,{0,0,W,H},RGB(166,165,164));
 // The existing Pad softkey art is loaded locally; monitor content is new.
 for(int i=0;i<12;++i){
  Box b=i<7?mode(i):i==7?previous:i==8?next:i==9?alt:i==10?page:reload;
  auto k=sourceKey(nav,s,i);
  keyFace(dc,b,k.label.empty()?"":(std::string("F")+std::to_string(i+1)+"  "+k.label),k.active,k.op!=Op::None);
 }
 fillBox(dc,marquee,RGB(36,43,52));
 for(int i=0;i<12;++i){
  auto k=controlKey(s,i);keyFace(dc,monitorBox(i),k.label,k.active,k.op!=Op::None);
 }
 txt(dc,{105,110,270,24},s.ready?s.source:"Control Room unavailable",18,RGB(235,240,245),false,true);
 txt(dc,{105,137,245,25},s.ready?s.level:"--",22,RGB(235,240,245),false,true);
 txt(dc,{105,165,270,25},s.speakerControl?(s.mask?"CLEAR before changing mode":s.solo?"SPEAKER SOLO":"SPEAKER MUTE"):"Enable 12-channel ReaSurroundPan",12,RGB(180,195,208),false);
 const char* labels[]={"L","R","C","LFE","Ls","Rs","Lrs","Rrs","Ltf","Rtf","Ltr","Rtr"};
 auto* t=CRLevels::track(dest());
 int count=t?std::min(12,channelCount(t)):0;
 for(int i=0;i<12;++i){
  int x=390+i*39;double a=t&&i<count&&apiGetTrackUIPeak?apiGetTrackUIPeak(t,i):0.;
  peakBar(dc,x,115,22,63,a);txt(dc,{x-7,180,36,17},labels[i],10,RGB(220,226,231));
 }
 txt(dc,{3,42,90,80},s.studio?"STUDIO":"MONITOR",13,RGB(28,29,38),true,true);
 txt(dc,{878,42,90,80},bankNames[nav.bank],12,RGB(28,29,38),true,true);
}
static void timer(){
 auto batch=server.take();auto* p=wheelProject();
 if(p!=project){project=p;soloMode=true;nav.studio=false;nav.bank=0;zoomOverride=false;cachedAt=0;lastRefresh=0;batch.keys.clear();}
 if(batch.session!=currentSession){currentSession=batch.session;lastRefresh=0;ignoreUntil=GetTickCount64()+150;batch.keys.clear();
  if(currentSession&&!everConnected){everConnected=true;nav.page=Page::Monitor;}cachedAt=0;refreshPad();}
 if(!currentSession)return;
 const auto now=GetTickCount64();
 if(batch.keys.empty()&&lastRefresh&&now-lastRefresh<80)return;
 for(int index:batch.keys){
  if(!server.alive(currentSession)||p!=wheelProject()||GetTickCount64()<ignoreUntil)break;
  if(index>=0&&index<15)execute(layout(nav,readState())[index]);
 }
 lastRefresh=now;server.publish(currentSession,serialize(nav,layout(nav,readState())));
}
static void leaveZoom(){if(zoomOverride&&g_wheelRevision==zoomRevision){setWheelMode(zoomPrevious);}zoomOverride=false;}
static bool fixedKey(int note,bool down){
 if(fixedIndex(0x90,note)<0)return false;
 if(note==0x36){blue=down;return true;}
 if(!down)return true;
 switch(note){
 case 0x37: leaveZoom();execute(key("MODE",Op::Mode));break;
 case 0x38: if(blue&&showingMonitor())execute(controlKey(readState(),10));else if(nav.page==Page::Mode)execute(key("RETURN",Op::Mode));else if(!showingMonitor())finishWheelUndo();break;
 case 0x39:
  if(zoomOverride){leaveZoom();}
  else if(g_wheelMode==WheelMode::Zoom){setWheelMode(WheelMode::Jog);}
  else {zoomPrevious=g_wheelMode;setWheelMode(WheelMode::Zoom);zoomRevision=g_wheelRevision;zoomOverride=true;}
  break;
 case 0x3a:
  if(blue&&showingMonitor()){execute(controlKey(readState(),11));break;}
  leaveZoom();execute(key("MONITOR",showingMonitor()?Op::Edit:Op::Monitor));break;
 case 0x3b:{
  if(!g_host||!apiJogLocate)return true;
  auto input=(bool(*)(const char*,int,const char*,char*,int))g_host->GetFunc("GetUserInputs");
  auto parse=(double(*)(const char*,int))g_host->GetFunc("parse_timestr_pos");
  char b[128]="00:00:00:00";
  auto* p=wheelProject();
  if(input&&parse&&input("ReaVo Go To",1,"Timecode (HH:MM:SS:FF)",b,sizeof(b))&&p==wheelProject()){
   const double pos=parse(b,5);if(std::isfinite(pos)&&pos>=0)apiJogLocate(p,pos,true,false);
  }
  break;}
 }
 cachedAt=0;refreshPad();lastRefresh=0;return true;
}
static int fixedLED(int note){switch(note){case 0x36:return blue?127:0;case 0x37:return nav.page==Page::Mode?127:0;case 0x39:return g_wheelMode==WheelMode::Zoom?127:0;case 0x3a:return showingMonitor()?127:0;default:return 0;}}
static bool jog(int ticks){
 if(!showingMonitor())return false;
 if(zoomOverride){if(g_wheelRevision==zoomRevision)return false;zoomOverride=false;}
 // Monitor owns jog even when Fixed is active: never accidentally edit.
 if(levelArmed()&&ticks){CRPanel::changed(CRLevels::stepVolume(dest(),std::clamp(ticks,-8,8)));cachedAt=0;}
 return true;
}
static void init(){
 nav.page=Page::Edit; // keep ordinary Pad and jog until the deck connects or MONITOR is pressed
 if(!server.start()){if(stripConsole)stripConsole("ReaVo: Stream Deck port 17890 unavailable. Stop the mock server and restart REAPER.\n");}
 registered=g_host&&g_host->Register("timer",(void*)timer)!=0;
 if(!registered)server.stop();
}
static void shutdown(){
 if(registered&&g_host)g_host->Register("-timer",(void*)timer);
 registered=false;blue=false;everConnected=false;server.stop();currentSession=0;
}
}
