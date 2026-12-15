#pragma once
#include "control_room_native_sources.h"
#include "control_room_native_levels.h"
#include "control_room_native_monitors.h"
namespace CRRemote {
 struct Link{MediaTrack* track=nullptr;int fx=-1;GUID guid{};std::map<std::string,int> params;};
 static Link cached;
 static int (*recCount)(MediaTrack*)=nullptr;
 static const char* levels[]={"CR Main Level","CR Phones Level","CR Cue 1 Level","CR Cue 2 Level","CR Cue 3 Level","CR Cue 4 Level"};
 static const char* mutes[]={"CR Main Mute","CR Phones Mute","CR Cue 1 Mute","CR Cue 2 Mute","CR Cue 3 Mute","CR Cue 4 Mute"};
 static const char* sources[]={"CR Phones Source","CR Cue 1 Source","CR Cue 2 Source","CR Cue 3 Source","CR Cue 4 Source"};
 static const char* tb[]={"CR Phones Talkback","CR Cue 1 Talkback","CR Cue 2 Talkback","CR Cue 3 Talkback","CR Cue 4 Talkback"};
 static const char* roles[]={"L","R","C","LFE","Ls","Rs","Lrs","Rrs","Tfl","Tfr","Tml","Tmr","Trl","Trr","Lw","Rw"};
 static const char* formats[]={"Mono","Stereo","5.1","7.1","5.1.2","5.1.4","7.1.2","7.1.4","9.1.6"};
 static unsigned maskFor(int f){
  const unsigned lr=3,bed=63,seven=255,tf=3u<<8,tm=3u<<10,tr=3u<<12;
  const unsigned masks[]={4,lr,bed,seven,bed|tm,bed|tf|tr,seven|tm,seven|tf|tr,65535};
  return masks[std::clamp(f,0,8)];
 }
 static unsigned group(int g){const unsigned m[]={3,7|(3u<<14),240,8,63u<<8};return g>=0&&g<5?m[g]:0;}
 static bool locate(){
  if(!recCount&&g_host)recCount=(decltype(recCount))g_host->GetFunc("TrackFX_GetRecCount");
  if(!recCount||!apiGetMasterTrack||!apiFXGetName||!apiFXGUID||!apiFXNumParams||!apiFXName||!nativeFXNormalized||!apiFXSetNormalized){cached={};return false;}
  auto* tr=apiGetMasterTrack(nullptr);if(!tr){cached={};return false;}
  int found=-1;
  for(int i=0,n=recCount(tr);i<n;++i){
   const int fx=0x1000000+i;char name[256]{};
   if(apiFXGetName(tr,fx,name,sizeof(name))&&strstr(name,"Control Room Diagnostic")){
    if(found>=0){cached={};return false;}found=fx;
   }
  }
  if(found<0){cached={};return false;}
  const GUID* id=apiFXGUID(tr,found);if(!id){cached={};return false;}
  if(cached.track!=tr||cached.fx!=found||std::memcmp(id,&cached.guid,sizeof(GUID))){
   cached={};cached.track=tr;cached.fx=found;cached.guid=*id;
   for(int i=0,n=apiFXNumParams(tr,found);i<n;++i){char name[128]{};if(apiFXName(tr,found,i,name,sizeof(name)))cached.params[name]=i;}
  }
  return cached.params.count("CR Remote Link")&&cached.params.count("CR Main Level");
 }
 static int param(const std::string& name){auto it=cached.params.find(name);return it==cached.params.end()?-1:it->second;}
 static double value(const std::string& name,double fallback=0.){int p=param(name);return p>=0?std::clamp(nativeFXNormalized(cached.track,cached.fx,p),0.,1.):fallback;}
 static bool ready(){return !CRNative::present()&&locate()&&(!apiFXGetEnabled||apiFXGetEnabled(cached.track,cached.fx))&&value("CR Remote Link")>.5;}
 static bool set(const std::string& name,double v){int p=param(name);return p>=0&&apiFXSetNormalized(cached.track,cached.fx,p,std::clamp(v,0.,1.));}
 static int integer(const std::string& n,int max){return (int)std::lround(value(n)*max);}
 static bool on(const std::string& n){return value(n)>.5;}
 static void toggle(const std::string& n){set(n,on(n)?0.:1.);}
 static std::string formatted(const std::string& n,const std::string& fallback="--"){
  int p=param(n);char b[128]{};
  return p>=0&&nativeFXFormatted&&nativeFXFormatted(cached.track,cached.fx,p,b,sizeof(b))&&*b?std::string(b):fallback;
 }
 static std::string mixName(int i){return formatted("CR Mix "+std::to_string(i+1)+" Name","Mix "+std::to_string(i+1));}
 static bool fourCues(){return param("CR Main Cue")>=0;}
 static int cueCount(){return fourCues()?4:2;}
 static int mainCue(){return fourCues()?integer("CR Main Cue",4):0;}
 static std::string sourceParam(int d){std::string n=sources[d];return param(n+" Extended")>=0?n+" Extended":n;}
 static int sourceMax(int d){return param(std::string(sources[d])+" Extended")>=0?13:11;}
 static int sourceValue(int d){return integer(sourceParam(d),sourceMax(d));}
 static void stepSource(int d,int step){
  const int max=sourceMax(d);int v=sourceValue(d);
  for(int j=0;j<=max;++j){v=(v+step+max+1)%(max+1);if(v<12||on("CR Extra Cue Inputs")){set(sourceParam(d),double(v)/max);break;}}
 }
 static std::string sourceName(int v){if(v==0)return "Follow Main";if(v<=7)return mixName(v-1);const char* n[]={"External 7.1","External Stereo","Cue 1","Cue 2","Cue 3","Cue 4"};return n[std::clamp(v-8,0,5)];}
 static std::string mainName(){int c=mainCue();return c?"Cue "+std::to_string(c):on("CR External Active")?(on("CR External Source")?"External Stereo":"External 7.1"):mixName(integer("CR Mix Source",6));}
 static int soloFormat(){return integer("CR Solo Format",8);}
 static unsigned soloMask(){return unsigned(integer("CR Solo Mask",65535))&maskFor(soloFormat());}
 static void setMask(unsigned m){set("CR Solo Mask",double(m&maskFor(soloFormat()))/65535.);}
 static void midi(const MIDI_event_t* e){
  if(!e||e->size<3||e->midi_message[0]!=0xB1)return;
  const int cc=e->midi_message[1],v=e->midi_message[2];
  if(cc<20||cc>27)return;
  if(CRNative::present()){
   if(!CRLevels::ready())return;
   if(cc<=21){int ticks=v&63;int delta=(v&64)?-ticks:ticks;if(delta)CRLevels::stepVolume(cc-20,delta);}
   else if(cc<=23)CRLevels::setMute(cc-22,v>=64);
   else if(cc<=25){int delta=v==64?0:v<64?v:v-128;if(delta)CRLevels::stepVolume(cc-24,delta);}
   else if(v>=64)CRLevels::toggleMute(cc-26);
   return;
  }
  if(!ready())return;
  if(cc<=21){
   // MCU V-Pot-style relative encoder: bit 6 indicates decrement,
   // low six bits are the number of increments. 0 and 64 are neutral.
   const int ticks=v&63;
   const int delta=(v&64)?-ticks:ticks;
   if(delta)set(levels[cc-20],value(levels[cc-20])+std::clamp(delta,-8,8)/80.);
  }else if(cc<=23)set(mutes[cc-22],v>=64?1.:0.);
  else if(cc<=25){
   // Retain the alternate relative two's-complement CCs for existing
   // mappings. No volume CC uses absolute values.
   const int delta=v==64?0:v<64?v:v-128;
   if(delta)set(levels[cc-24],value(levels[cc-24])+std::clamp(delta,-8,8)/80.);
  }else if(v>=64)toggle(mutes[cc-26]);
 }
}
