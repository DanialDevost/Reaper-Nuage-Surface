#pragma once
// Studio-wide native Control Room state. Include after MasterMFD (Talkback).
// All persisted values describe existing native roles, never track GUIDs or
// send indices. No project chunk, track, FX, routing or envelope is created.
namespace CRPersistence {
using State=std::map<std::string,double>;
static constexpr const char* section="ReaNuageNativeControlRoom";
static constexpr const char* key="StudioStateV1";
static State studio;
static std::string lastDisk;
static ReaProject* project=nullptr;
static std::string rootGuid;
static std::map<ReaProject*,unsigned long long> loadSerial;
static unsigned long long serial=0,fallbackSerial=0,seenSerial=0,seenFallback=0;
static bool synced=false,blocked=false,gateClosed=false,timerRegistered=false,hookRegistered=false;
static DWORD lastTick=0,lastSample=0,lastWrite=0;
static const char* (*getState)(const char*,const char*)=nullptr;
static void (*setState)(const char*,const char*,const char*,bool)=nullptr;
static ReaProject* (*inLoadSave)()=nullptr;
static std::string id(const char* prefix,int i,const char* suffix){return std::string(prefix)+std::to_string(i)+"."+suffix;}
static bool gain(double v){return std::isfinite(v)&&v>=0.&&v<=CRLevels::amp(CRLevels::maxDB)+1e-9;}
static bool same(double a,double b){return std::isfinite(a)&&std::isfinite(b)&&std::abs(a-b)<=std::max(1e-9,std::abs(b)*1e-7);}
static bool has(const State& s,const std::string& k){return s.find(k)!=s.end();}
static double value(const State& s,const std::string& k,double fallback){auto i=s.find(k);return i==s.end()?fallback:i->second;}
static bool bit(const State& s,const std::string& k,bool fallback){return value(s,k,fallback?1.:0.)>.5;}
static bool validKey(const std::string& s){
 if(s.empty()||s.size()>48)return false;
 for(unsigned char c:s)if(!std::isalnum(c)&&c!='.')return false;
 return true;
}
static std::string encode(const State& s){
 std::string out="1";
 for(const auto& x:s)if(validKey(x.first)&&std::isfinite(x.second))out+=";"+x.first+"="+CRLevels::number(x.second);
 return out; // ExtState persistent values must not contain line breaks.
}
static State decode(const std::string& text){
 State s;if(text.size()<2||text.size()>32768||text.compare(0,2,"1;"))return s;
 size_t start=2;
 while(start<text.size()){
  size_t end=text.find(';',start);if(end==std::string::npos)end=text.size();
  size_t eq=text.find('=',start);if(eq==std::string::npos||eq>=end)return {};
  auto k=text.substr(start,eq-start),v=text.substr(eq+1,end-eq-1);
  double n=0.;if(!validKey(k)||!CRLevels::readNumber(v.c_str(),n)||s.count(k)||s.size()>=256)return {};
  s.emplace(k,n);start=end+1;
 }
 return s;
}
static bool boolField(const State& s,const std::string& k){auto i=s.find(k);return i!=s.end()&&(i->second==0.||i->second==1.);}
static bool complete(const State& s){
 for(int d=0;d<6;++d)if(!gain(value(s,id("d",d,"vol"),-1.))||!boolField(s,id("d",d,"mute")))return false;
 for(int i=0;i<4;++i)if(!boolField(s,id("mon",i,"mute"))||!boolField(s,id("mon",i,"recv")))return false;
 return true;
}
static bool coreReady(){
 if(!CRSources::ready()||!CRLevels::ready()||!CRNative::roleTrack("TALKBACK"))return false;
 for(int d=0;d<6;++d)if(!CRLevels::track(d)||!CRSources::receives(d).valid)return false;
 for(int i=0;i<4;++i)if(!CRMonitors::available(i))return false;
 return true;
}
static unsigned signature(const std::string& s){unsigned h=2166136261u;for(unsigned char c:s){h^=c;h*=16777619u;}return h;}
static unsigned foldSignature(){
 std::string s;
 for(int i=0;i<4;++i){s+=CRLevels::foldAvailable(i)?CRLevels::title(i):"";s.push_back('\0');}
 return signature(s);
}
static unsigned speakerSignature(const CRSpeakers::Map& m){return signature(panOutputCode(m.track,m.fx)+"|"+std::to_string(m.count)+"|"+std::to_string(m.standard));}
static std::string layoutKey(const char* family,unsigned hash){return std::string(family)+"."+std::to_string(hash)+".bits";}
static void captureGain(State& s,const std::string& k,double v){if(gain(v))s[k]=v;}
static void captureSend(State& s,const std::string& prefix,MediaTrack* t,int category,int index){
 s[prefix+".mute"]=apiSendValue(t,category,index,"B_MUTE")>.5;
 captureGain(s,prefix+".vol",apiSendValue(t,category,index,"D_VOL"));
}
static State collect(){
 State s;if(!coreReady())return s;
 for(int d=0;d<6;++d){
  auto* t=CRLevels::track(d);
  captureGain(s,id("d",d,"vol"),apiGetVal(t,"D_VOL"));s[id("d",d,"mute")]=!CRSources::active(t);
  const auto r=CRSources::receives(d);
  for(int i=0;i<6;++i)s[id("d",d,("r"+std::to_string(i)).c_str())]=apiSendValue(t,-1,r.index[i],"B_MUTE")>.5;
 }
 for(int i=0;i<8;++i)if(auto* t=CRSources::mixTrack(i))s[id("mix",i,"mute")]=!CRSources::active(t);
 for(int i=0;i<6;++i)if(auto* t=CRSources::extTrack(i))s[id("ext",i,"mute")]=!CRSources::active(t);
 s["mix.sum"]=CRSources::sum();s["mix.last"]=CRSources::lastMix();
 for(int i=0;i<4;++i){
  auto* t=CRMonitors::track(i);s[id("mon",i,"mute")]=!CRSources::active(t);
  s[id("mon",i,"recv")]=apiSendValue(t,-1,CRMonitors::mainReceive(i),"B_MUTE")>.5;
 }
 if(CRLevels::fxReady(CRLevels::dimFX()))s["dim"]=CRLevels::dimOn();
 unsigned folds=0,available=0;
 for(int i=0;i<4;++i)if(CRLevels::foldAvailable(i)){available|=1u<<i;if(CRLevels::foldOn(i))folds|=1u<<i;}
 if(available)s[layoutKey("fold",foldSignature())]=folds;
 const auto sp=CRSpeakers::resolve();
 if(sp.valid())s[layoutKey("speaker",speakerSignature(sp))]=CRSpeakers::mask(sp);
 double restore=0.,target=0.;auto* main=CRLevels::track(0);
 const bool ref=CRLevels::getMeta(main,CRLevels::savedKey,restore)&&CRLevels::getMeta(main,CRLevels::engagedKey,target)&&
  gain(restore)&&gain(target)&&target>0.&&same(CRLevels::volume(0),target);
 s["ref.on"]=ref;if(ref){s["ref.restore"]=restore;s["ref.target"]=target;}
 const auto tb=MasterMFD::CRTalk::routes();
 if(tb.valid)for(int i=0;i<5;++i)captureSend(s,"tb"+std::to_string(i),tb.track,0,tb.index[i]);
 // The microphone track's mute is deliberately NEVER saved.
 if(CRClick::available()){
  auto* t=CRClick::track();s["click.mute"]=!CRClick::on();captureGain(s,"click.vol",apiGetVal(t,"D_VOL"));
  for(int d=0;d<6;++d){const auto r=CRClick::route(d);if(r.valid())captureSend(s,"click"+std::to_string(d),r.source,0,r.index);}
 }
 return s;
}
static bool setTrackGain(MediaTrack* t,double v){
 return t&&gain(v)&&(same(apiGetVal(t,"D_VOL"),v)||(apiSetVal(t,"D_VOL",v)&&same(apiGetVal(t,"D_VOL"),v)));
}
static bool writeSend(MediaTrack* t,int category,int index,const char* parm,double v){
 return t&&index>=0&&(same(apiSendValue(t,category,index,parm),v)||
   (apiSetSendValue(t,category,index,parm,v)&&same(apiSendValue(t,category,index,parm),v)));
}
static bool restoreSend(const State& s,const std::string& prefix,MediaTrack* t,int cat,int idx){
 const auto v=prefix+".vol",m=prefix+".mute";
 if(has(s,v)&&gain(s.at(v))&&!writeSend(t,cat,idx,"D_VOL",s.at(v)))return false;
 return !has(s,m)||writeSend(t,cat,idx,"B_MUTE",bit(s,m,false)?1.:0.);
}
static bool silenceOutputs(){
 bool ok=true;
 for(int d=0;d<6;++d)ok=CRSources::setTrackMute(CRLevels::track(d),true)&&ok;
 for(int i=0;i<4;++i)ok=CRSources::setTrackMute(CRMonitors::track(i),true)&&ok;
 return ok;
}
static bool restore(const State& saved,const State& before){
 if(!complete(saved)||!complete(before)||!coreReady())return false;
 bool changes=false;
 for(const auto& x:before){auto f=saved.find(x.first);if(f!=saved.end()&&!same(f->second,x.second)){changes=true;break;}}
 if(!changes)return true;
 JogRefreshScope refresh;
 // Close outputs before any routing, gain or FX changes. If a required
 // native setter fails, do not reopen the outputs at unknown levels.
 auto fail=[](){silenceOutputs();return false;};
 if(!silenceOutputs())return fail();
 for(int d=0;d<6;++d)if(!setTrackGain(CRLevels::track(d),saved.at(id("d",d,"vol"))))return fail();
 // Break-before-make for the Mix/External source selectors.
 for(int pass=0;pass<2;++pass){
  for(int type=0;type<2;++type)for(int i=0;i<(type?6:8);++i){
   auto* t=type?CRSources::extTrack(i):CRSources::mixTrack(i);auto k=id(type?"ext":"mix",i,"mute");
   if(!t||!has(saved,k)||bit(saved,k,false)!=(pass==0))continue;
   if(!CRSources::setTrackMute(t,bit(saved,k,false)))return fail();
  }
  for(int d=0;d<6;++d){
   auto* t=CRLevels::track(d);auto r=CRSources::receives(d);if(!r.valid)return fail();
   for(int i=0;i<6;++i){
    auto k=id("d",d,("r"+std::to_string(i)).c_str());if(!has(saved,k)||bit(saved,k,false)!=(pass==0))continue;
    if(!CRSources::setReceiveMute(t,r.index[i],bit(saved,k,false)))return fail();
   }
  }
 }
 if(has(saved,"mix.sum")&&CRSources::sum()!=bit(saved,"mix.sum",false)&&!CRSources::store(CRSources::sumKey,bit(saved,"mix.sum",false)?1:0))return fail();
 if(has(saved,"mix.last")){int v=(int)std::clamp(value(saved,"mix.last",-1.),-1.,7.);if(CRSources::lastMix()!=v&&!CRSources::store(CRSources::lastKey,v))return fail();}
 for(int i=0;i<4;++i)if(!CRSources::setReceiveMute(CRMonitors::track(i),CRMonitors::mainReceive(i),bit(saved,id("mon",i,"recv"),true)))return fail();
 const int dim=CRLevels::dimFX();
 if(has(saved,"dim")&&CRLevels::fxReady(dim)&&!CRLevels::setFX(dim,bit(saved,"dim",false)))return fail();
 // A different layout or different folddown chain is not interchangeable.
 const auto foldKey=layoutKey("fold",foldSignature());
 if(has(saved,foldKey)){
  unsigned bits=(unsigned)std::clamp(value(saved,foldKey,0.),0.,15.);
  for(int i=0;i<4;++i)if(CRLevels::foldAvailable(i)&&!CRLevels::setFX(i,(bits&(1u<<i))!=0))return fail();
 }
 const auto sp=CRSpeakers::resolve();
 const auto speakerKey=sp.valid()?layoutKey("speaker",speakerSignature(sp)):std::string{};
 if(sp.valid()&&has(saved,speakerKey)){
  unsigned mask=(unsigned)std::clamp(value(saved,speakerKey,0.),0.,65535.);
  if(CRSpeakers::mask(sp)!=mask&&!CRSpeakers::write(sp,mask))return fail();
 }
 // Reference engage/restore values belong to the studio state, not the
 // receiving project's prior reference operation.
 auto* main=CRLevels::track(0);
 const double refTarget=value(saved,"ref.target",-1.),refRestore=value(saved,"ref.restore",-1.);
 if(bit(saved,"ref.on",false)&&gain(refRestore)&&gain(refTarget)&&refTarget>0.&&same(CRLevels::volume(0),refTarget)){
  if(!CRLevels::setMeta(main,CRLevels::savedKey,CRLevels::number(refRestore))||
     !CRLevels::setMeta(main,CRLevels::engagedKey,CRLevels::number(refTarget)))return fail();
 }else CRLevels::clearReference();
 const auto tb=MasterMFD::CRTalk::routes();
 if(tb.valid)for(int i=0;i<5;++i)if(!restoreSend(saved,"tb"+std::to_string(i),tb.track,0,tb.index[i]))return fail();
 if(CRClick::available()){
  auto* t=CRClick::track();
  if(has(saved,"click.vol")&&gain(saved.at("click.vol"))&&!setTrackGain(t,saved.at("click.vol")))return fail();
  for(int d=0;d<6;++d){
   const auto r=CRClick::route(d);
   if(r.valid()&&!restoreSend(saved,"click"+std::to_string(d),r.source,0,r.index))return fail();
  }
  if(has(saved,"click.mute")&&!CRSources::setTrackMute(t,bit(saved,"click.mute",true)))return fail();
 }
 // Reopen only after all applicable settings have been successfully restored.
 for(int i=0;i<4;++i)if(!CRSources::setTrackMute(CRMonitors::track(i),bit(saved,id("mon",i,"mute"),true)))return fail();
 for(int d=0;d<6;++d)if(!CRSources::setTrackMute(CRLevels::track(d),bit(saved,id("d",d,"mute"),true)))return fail();
 return true;
}
static void merge(const State& s){for(const auto& x:s)studio[x.first]=x.second;}
static void flush(){
 if(!setState||!complete(studio))return;
 auto encoded=encode(studio);if(encoded==lastDisk)return;
 setState(section,key,encoded.c_str(),true);lastDisk=encoded;lastWrite=GetTickCount();
}
static unsigned long long epoch(ReaProject* p){auto i=loadSerial.find(p);return i==loadSerial.end()?0:i->second;}
static bool sameSession(ReaProject* p){return p&&project==p&&seenSerial==epoch(p)&&seenFallback==fallbackSerial;}
static bool loading(){return inLoadSave&&inLoadSave()!=nullptr;}
static void service(){
 static bool busy=false;
 const DWORD now=GetTickCount();
 if(busy||now-lastTick<100||loading())return;
 lastTick=now;
 struct Guard{bool& b;explicit Guard(bool& v):b(v){b=true;}~Guard(){b=false;}} guard(busy);
 auto* p=wheelProject();
 if(!p){flush();project=nullptr;rootGuid.clear();synced=blocked=gateClosed=false;return;}
 if(!sameSession(p)){
  // Commit the previously sampled live state BEFORE reading the new project.
  flush();project=p;seenSerial=epoch(p);seenFallback=fallbackSerial;rootGuid.clear();synced=blocked=gateClosed=false;
  CRNative::discover(true);CRClick::track(true);
 }
 if(!CRNative::valid()||CRNative::evo())return;
 const auto guid=focusGuid(CRNative::roleTrack("ROOT"));if(guid.empty())return;
 if(rootGuid!=guid){rootGuid=guid;synced=blocked=gateClosed=false;CRClick::track(true);}
 if(blocked)return;
 if(!synced){
  // Never reopen a microphone that was saved while its momentary key was held.
  if(!gateClosed){
   MasterMFD::releaseCRTalk();MasterMFD::CRTalk::release();
   if(!CRSources::setTrackMute(CRNative::roleTrack("TALKBACK"),true))return;
   gateClosed=true;
  }
  if(!coreReady())return;
  if(!CRSources::setTrackMute(CRNative::roleTrack("TALKBACK"),true))return;
  const auto before=collect();if(!complete(before))return;
  if(complete(studio)&&!restore(studio,before)){
   blocked=true;routeNotice("Control Room state restore failed - check output mutes and routing");return;
  }
  synced=true;
  auto current=collect();if(complete(current)){merge(current);flush();}
  lastSample=now;redrawNuageRacks();
  return;
 }
 if(now-lastSample<250)return;
 lastSample=now;
 const auto current=collect();if(complete(current))merge(current);
 if(now-lastWrite>=500)flush();
}
static bool processLine(const char*,ProjectStateContext*,bool,project_config_extension_t*){return false;}
static void saveConfig(ProjectStateContext*,bool,project_config_extension_t*){}
static void beginLoad(bool isUndo,project_config_extension_t*){
 if(isUndo)return;
 // This callback occurs before loading/new-project creation completes.
 // Do not read or write any project tracks here, and ignore undo loads.
 auto* p=inLoadSave?inLoadSave():nullptr;
 if(p)loadSerial[p]=++serial;else ++fallbackSerial;
}
static project_config_extension_t registration={processLine,saveConfig,beginLoad,nullptr};
static void init(){
 if(!g_host)return;
 getState=(decltype(getState))g_host->GetFunc("GetExtState");
 setState=(decltype(setState))g_host->GetFunc("SetExtState");
 inLoadSave=(decltype(inLoadSave))g_host->GetFunc("GetCurrentProjectInLoadSave");
 if(!getState||!setState)return;
 const char* raw=getState(section,key);lastDisk=raw?raw:"";studio=decode(lastDisk);
 if(!complete(studio))studio.clear();
 hookRegistered=g_host->Register("projectconfig",&registration)!=0;
 if(!hookRegistered){routeNotice("Control Room project-load hook unavailable; tab changes still detected");}
 timerRegistered=g_host->Register("timer",(void*)service)!=0;
 if(!timerRegistered&&hookRegistered){g_host->Register("-projectconfig",&registration);hookRegistered=false;}
}
static void shutdown(){
 if(!g_host)return;
 if(timerRegistered)g_host->Register("-timer",(void*)service);
 if(hookRegistered)g_host->Register("-projectconfig",&registration);
 if(synced&&!blocked&&!loading()&&sameSession(wheelProject())&&CRNative::valid()&&
    focusGuid(CRNative::roleTrack("ROOT"))==rootGuid){
  const auto live=collect();if(complete(live))merge(live);
 }
 flush();timerRegistered=hookRegistered=false;
}
}
