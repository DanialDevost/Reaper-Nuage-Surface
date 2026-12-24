#pragma once
#include "reavo_deck_monitor.h"
// Included after CRPanel, native Control Room and the shared wheel helpers.
// All functions below run on REAPER's main thread.
namespace ReaVoDeckHost {
using namespace ReaVoDeckMonitor;
static ReaVoDeckNet::Server server;
static Navigation nav;
static uint64_t currentSession=0;
static ReaProject* project=nullptr;
static bool armed=false,registered=false;
static unsigned wheelRevision=0;
static ULONGLONG lastRefresh=0,ignoreUntil=0;
static bool monitorReady(){return CRNative::evo()&&CRSources::ready()&&CRLevels::ready()&&CRLevels::track(0);}
static int dest(){return nav.studio?2:0;}
static bool levelArmed(){
 if(armed&&(!server.alive(currentSession)||project!=wheelProject()||wheelRevision!=g_wheelRevision||nav.page==Page::Mode||!monitorReady()||!CRLevels::track(dest())||(dest()==0&&CRLevels::referenceOn())))armed=false;
 return armed;
}
static State readState(){
 State s;s.studio=nav.studio;s.ready=monitorReady();if(!s.ready){armed=false;return s;}
 s.studioAvailable=CRLevels::track(2)!=nullptr;if(!CRLevels::track(dest())){s.ready=false;armed=false;return s;}
 s.levelArmed=levelArmed();s.fixed=CRLevels::referenceOn();double ref=0.;s.referenceAvailable=s.fixed||CRLevels::referenceLevel(ref);
 s.dim=CRLevels::dimOn();s.dimAvailable=CRLevels::fxReady(CRLevels::dimFX());
 s.mute=CRLevels::muted(dest());s.level=CRLevels::levelText(dest());s.source=CRSources::evoSelectedName(dest());
 bool allFormats=true,allSpeakers=true;for(int i=0;i<4;++i){allFormats&=CRLevels::foldAvailable(i);allSpeakers&=CRMonitors::track(i)!=nullptr;}
 for(int i=0;i<4;++i){s.speakers[i]=CRMonitors::track(i)?CRMonitors::name(i):"SPKR "+std::to_string(i+1);
  s.speakerAvailable[i]=allSpeakers&&CRMonitors::available(i)&&apiSendValue(CRMonitors::track(i),-1,CRMonitors::mainReceive(i),"B_MUTE")<.5;
  s.speakerOn[i]=CRMonitors::on(i);s.formatAvailable[i]=allFormats;s.formatOn[i]=CRLevels::foldOn(i);}
 if(nav.page==Page::Sources){bool safe=true;for(int i=0;i<24;++i){int recv=CRSources::evoReceive(dest(),i);if(recv==-2)safe=false;
  s.sources[i]=CRSources::evoName(i);s.sourceAvailable[i]=recv>=0;s.sourceOn[i]=CRSources::evoOn(dest(),i);}
  if(!safe)s.sourceAvailable.fill(false);
 }
 return s;
}
static void execute(const Key& k){
 if(k.op==Op::None)return;
 bool ok=false,write=false;switch(k.op){
 case Op::Speaker:write=true;ok=CRMonitors::choose(k.arg);break;
 case Op::Source:write=true;ok=CRSources::evoChoose(dest(),k.arg);break;
 case Op::Format:write=true;ok=CRLevels::chooseFold(k.arg);break;
 case Op::Fixed:armed=false;write=true;ok=CRLevels::toggleReference();break;
 case Op::Dim:write=true;ok=CRLevels::toggleDim();break;
 case Op::Mute:write=true;ok=CRLevels::toggleMute(dest());break;
 case Op::Level:armed=!levelArmed();wheelRevision=g_wheelRevision;break;
 default:
  if(k.op==Op::Mode||k.op==Op::Destination)armed=false;
  nav.apply(k.op);ignoreUntil=GetTickCount64()+150;break;
 }
 if(write)CRPanel::changed(ok);
}
static void timer(){
 auto batch=server.take();auto* p=wheelProject();
 if(batch.session!=currentSession||p!=project){
  currentSession=batch.session;project=p;nav={};armed=false;lastRefresh=0;ignoreUntil=GetTickCount64()+150;batch.keys.clear();
 }
 if(!currentSession)return;
 const auto now=GetTickCount64();
 if(batch.keys.empty()&&lastRefresh&&now-lastRefresh<80)return;
 for(int key:batch.keys){
  if(!server.alive(currentSession)||p!=wheelProject()||GetTickCount64()<ignoreUntil)break;
  if(key>=0&&key<15)execute(layout(nav,readState())[key]);
 }
 lastRefresh=now;server.publish(currentSession,serialize(nav,layout(nav,readState())));
}
static bool jog(int ticks){
 if(!levelArmed())return false;
 if(ticks)CRPanel::changed(CRLevels::stepVolume(dest(),std::clamp(ticks,-8,8)));
 return true;
}
static void init(){
 if(!server.start()){if(stripConsole)stripConsole("ReaVo: Stream Deck port 17890 unavailable. Stop the mock server and restart REAPER.\n");return;}
 registered=g_host&&g_host->Register("timer",(void*)timer)!=0;
 if(!registered)server.stop();
}
static void shutdown(){
 if(registered&&g_host)g_host->Register("-timer",(void*)timer);
 registered=false;armed=false;server.stop();currentSession=0;
}
}
