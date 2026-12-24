#pragma once
// Native Control Room phase 4. Monitor selection changes only monitor-track
// mutes and (if necessary) the selected Main receive's mute. Speaker solo
// controls the existing ReaSurroundPan output solo parameters directly.
namespace CRMonitors {
static const char* monitorRoles[]={"MONITOR_A","MONITOR_B","MONITOR_C","MONITOR_D"};
static MediaTrack* track(int i){return i>=0&&i<4?CRNative::roleTrack(monitorRoles[i]):nullptr;}
static int mainReceive(int i){
 auto* t=track(i);auto* main=CRLevels::track(0);
 if(!t||!main||!apiSendCount||!apiGetSetSendInfo)return -1;
 int found=-1;
 for(int j=0,n=apiSendCount(t,-1);j<n;++j)if(static_cast<MediaTrack*>(apiGetSetSendInfo(t,-1,j,"P_SRCTRACK",nullptr))==main){
  if(found>=0)return -1;found=j;
 }
 return found;
}
static bool available(int i){return CRLevels::ready()&&apiSendValue&&apiSetSendValue&&mainReceive(i)>=0;}
static bool on(int i){
 auto* t=track(i);int j=mainReceive(i);
 return t&&j>=0&&apiSendValue&&CRSources::active(t)&&apiSendValue(t,-1,j,"B_MUTE")<.5;
}
static int selected(){
 int found=-1;
 for(int i=0;i<4;++i)if(on(i)){if(found>=0)return -2;found=i;}
 return found;
}
static std::string name(int i){auto* t=track(i);return t?CRNative::name(t):"Unavailable";}
static std::string selectedName(){
 const int i=selected();return i>=0?name(i):i==-2?"Multiple active":"No monitor";
}
static bool choose(int i){
 if(!available(i))return false;
 auto* target=track(i);const int recv=mainReceive(i);
 if(CRNative::evo()&&apiSendValue(target,-1,recv,"B_MUTE")>.5)return false;
 // Fail closed: check all four roles before altering any audio state.
 for(int j=0;j<4;++j)if(!track(j))return false;
 JogRefreshScope guard;
 for(int j=0;j<4;++j)if(j!=i&&!CRSources::setTrackMute(track(j),true))return false;
 // If a saved template has a muted receive, restore only the selected
 // monitor feed, with the destination muted until the feed is ready.
 if(apiSendValue(target,-1,recv,"B_MUTE")>.5){
  if(!CRSources::setTrackMute(target,true)||!CRSources::setReceiveMute(target,recv,false))return false;
 }
 return CRSources::setTrackMute(target,false);
}
static bool step(int ticks){
 if(!ticks)return false;
 int i=selected(),dir=ticks>0?1:-1;
 if(i<0)i=dir>0?-1:4;
 for(int j=i+dir;j>=0&&j<4;j+=dir)if(available(j))return choose(j);
 return false;
}
}
namespace CRSpeakers {
struct Map{
 MediaTrack* track=nullptr;int fx=-1,count=0;
 std::array<int,16> param{},muteParam{};
 bool standard=false;
 Map(){param.fill(-1);muteParam.fill(-1);}
 bool valid()const{return track&&fx>=0&&count>0;}
};
static Map resolve(){
 Map m;
 if(!CRLevels::ready()||!apiFXCount||!apiFXNumParams||!apiFXName||!apiFXGetEnabled||!nativeFXNormalized||!apiFXSetNormalized)return m;
 auto* t=CRLevels::track(0);if(!t)return m;
 int fx=-1;
 for(int i=0,n=apiFXCount(t);i<n;++i){
   char b[512]{};bool match=false;
   if(apiFXNamedConfig&&apiFXNamedConfig(t,i,"original_name",b,sizeof(b)))match=lowerParam(b).find("reasurroundpan")!=std::string::npos;
   if(!match&&apiFXGetName&&apiFXGetName(t,i,b,sizeof(b)))match=lowerParam(b).find("reasurroundpan")!=std::string::npos;
   if(match){if(fx>=0)return Map{};fx=i;}
 }
 if(fx<0||!apiFXGetEnabled(t,fx))return m;
 auto offline=g_host?(bool(*)(MediaTrack*,int))g_host->GetFunc("TrackFX_GetOffline"):nullptr;
 if(!offline||offline(t,fx))return m;
 int count=0;
 for(int p=0,n=apiFXNumParams(t,fx);p<n;++p){
   char b[256]{};if(!apiFXName(t,fx,p,b,sizeof(b)))continue;
   std::string low=lowerParam(b);
   if(low.compare(0,4,"out ")!=0)continue;
   const char* start=low.c_str()+4;char* end=nullptr;
   long output=std::strtol(start,&end,10);
   if(end==start)continue;
   const bool solo=std::strcmp(end," solo")==0,mute=std::strcmp(end," mute")==0;
   if(!solo&&!mute)continue;
   if(output<1||output>16)return Map{};
   auto& params=solo?m.param:m.muteParam;
   if(params[output-1]>=0)return Map{};
   params[output-1]=p;if(solo)count=std::max(count,(int)output);
 }
 if(!count)return Map{};
 for(int i=0;i<count;++i)if(m.param[i]<0)return Map{};
 const auto code=panOutputCode(t,fx);
 // Use parameter count as the authoritative number of accessible outputs.
 // Standard speaker labels are used only for the known layout codes.
 m.standard=(code==std::to_string(count))&&(count==2||count==6||count==8||count==10||count==12||count==16);
 m.track=t;m.fx=fx;m.count=count;return m;
}
static unsigned mask(const Map& m){
 unsigned result=0;
 if(m.valid())for(int i=0;i<m.count;++i)if(nativeFXNormalized(m.track,m.fx,m.param[i])>.5)result|=1u<<i;
 return result;
}
static unsigned mask(){return mask(resolve());}
static bool write(const Map& m,unsigned target){
 if(!m.valid())return false;
 target&=(1u<<m.count)-1u;
 JogRefreshScope guard;
 // Enable the requested new solos first, then clear the old ones. This
 // avoids a transient all-speaker signal when switching exclusive solos.
 for(int pass=0;pass<2;++pass)for(int i=0;i<m.count;++i){
  const bool want=(target&(1u<<i))!=0;
  if(want!=(pass==0))continue;
  if((nativeFXNormalized(m.track,m.fx,m.param[i])>.5)!=want){
   if(!apiFXSetNormalized(m.track,m.fx,m.param[i],want?1.:0.))return false;
   if((nativeFXNormalized(m.track,m.fx,m.param[i])>.5)!=want)return false;
  }
 }
 return mask(m)==target;
}
static bool hasMute(const Map& m){
 if(!m.valid())return false;
 for(int i=0;i<m.count;++i)if(m.muteParam[i]<0)return false;
 return true;
}
static unsigned muteMask(const Map& m){
 unsigned r=0;if(hasMute(m))for(int i=0;i<m.count;++i)if(nativeFXNormalized(m.track,m.fx,m.muteParam[i])>.5)r|=1u<<i;
 return r;
}
static bool writeMute(const Map& m,unsigned target){
 if(!hasMute(m))return false;
 JogRefreshScope guard;
 for(int pass=0;pass<2;++pass)for(int i=0;i<m.count;++i){
  bool want=(target&(1u<<i))!=0;if(want!=(pass==0))continue;
  if((nativeFXNormalized(m.track,m.fx,m.muteParam[i])>.5)!=want&&
     !apiFXSetNormalized(m.track,m.fx,m.muteParam[i],want?1.:0.))return false;
 }
 return muteMask(m)==target;
}
static bool clear(){auto m=resolve();return write(m,0);}
static bool toggle(int output,bool exclusive){
 auto m=resolve();if(!m.valid()||output<0||output>=m.count)return false;
 const unsigned old=mask(m),bit=1u<<output;
 return write(m,exclusive?(old==bit?0u:bit):old^bit);
}
static std::string label(const Map& m,int i){
 if(!m.standard||i<0||i>=m.count)return "Out "+std::to_string(i+1);
 const char* base[]={"L","R","C","LFE","Ls","Rs","Lrs","Rrs"};
 if(i<8)return base[i];
 if(m.count==10){const char* height[]={"Tml","Tmr"};return height[i-8];}
 if(m.count==12){const char* height[]={"Tfl","Tfr","Trl","Trr"};return height[i-8];}
 // Do not guess the wide/height ordering in the 16-channel layout.
 return "Out "+std::to_string(i+1);
}
static unsigned group(const Map& m,int g){
 if(!m.standard||m.count==16)return 0;
 const unsigned available=(1u<<m.count)-1u;
 const unsigned groups[]={3u,7u,240u,8u,~255u};
 return g>=0&&g<5?groups[g]&available:0;
}
static bool toggleGroup(int g){
 auto m=resolve();unsigned wanted=group(m,g);if(!wanted)return false;
 return write(m,mask(m)==wanted?0:wanted);
}
}
