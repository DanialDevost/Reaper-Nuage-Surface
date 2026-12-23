#pragma once
// Native monitoring control: actual track fader/mute and insert bypass only.
// Reference preference is studio-wide; restore state belongs to the Main track.
// No startup writes to volume, mute, sends, FX or envelopes.
namespace CRLevels {
static constexpr double minDB=-80.,maxDB=12.;
static bool ready(){return CRNative::valid()&&apiGetVal&&apiSetVal;}
static MediaTrack* track(int d){return CRSources::destination(d);}
static double volume(int d){auto* t=track(d);return t&&apiGetVal?apiGetVal(t,"D_VOL"):0.;}
static double db(double v){return v>0.?20.*std::log10(v):minDB;}
static double amp(double d){return std::pow(10.,d/20.);}
static std::string levelText(int d){double v=volume(d);if(v<=0.)return "-inf dB";char b[64]{};snprintf(b,sizeof(b),"%.1f dB",db(v));return b;}
static double norm(int d){return std::clamp((db(volume(d))-minDB)/(maxDB-minDB),0.,1.);}
static bool muted(int d){auto* t=track(d);return t&&apiGetVal&&apiGetVal(t,"B_MUTE")>.5;}
static bool setMute(int d,bool v){return ready()&&CRSources::setTrackMute(track(d),v);}
static bool toggleMute(int d){return setMute(d,!muted(d));}
static bool allMuted(){if(!ready())return false;for(int i=0;i<6;++i)if(track(i)&&!muted(i))return false;return true;}
static bool muteAll(){if(!ready())return false;bool ok=true;JogRefreshScope guard;for(int i=0;i<6;++i)if(track(i))ok=setMute(i,true)&&ok;return ok;}
static const char* refKey="ReferenceLevelDB";
static const char* refSection="ReaNuageNativeControlRoom";
static const char* savedKey="P_EXT:ReaNuage_CR_ReferenceRestore";
static const char* engagedKey="P_EXT:ReaNuage_CR_ReferenceTarget";
static bool readNumber(const char* s,double& out){
 if(!s||!*s)return false;char* end=nullptr;out=std::strtod(s,&end);if(end==s||!std::isfinite(out))return false;
 while(*end==' '||*end=='\t')++end;return *end==0;
}
static std::string number(double v){char b[80]{};snprintf(b,sizeof(b),"%.17g",v);return b;}
static bool getMeta(MediaTrack* t,const char* key,double& v){char b[128]{};return t&&apiTrackString&&apiTrackString(t,key,b,false)&&readNumber(b,v);}
static bool setMeta(MediaTrack* t,const char* key,const std::string& v){if(!t||!apiTrackString)return false;std::string tmp=v;return apiTrackString(t,key,tmp.data(),true);}
static void clearReference(){auto* t=track(0);if(t&&apiTrackString){setMeta(t,engagedKey,"");setMeta(t,savedKey,"");}}
static bool referenceLevel(double& d){
 if(!g_host)return false;auto get=(const char*(*)(const char*,const char*))g_host->GetFunc("GetExtState");
 return get&&readNumber(get(refSection,refKey),d)&&d>=minDB&&d<=maxDB;
}
static bool referenceOn(){
 auto* t=track(0);double target=0.,saved=0.;
 if(!t||!getMeta(t,engagedKey,target)||!getMeta(t,savedKey,saved)||target<=0.||saved<0.)return false;
 const double v=volume(0);
 if(std::abs(v-target)>std::max(1e-9,target*1e-6)){clearReference();return false;}
 return true;
}
static bool setVolumeRaw(int d,double v){
 auto* t=track(d);return ready()&&t&&std::isfinite(v)&&v>=0.&&apiSetVal(t,"D_VOL",v);
}
static bool setVolume(int d,double v){
 if(!ready()||!track(d)||!std::isfinite(v)||v<0.)return false;
 if(d==0)clearReference();return setVolumeRaw(d,v);
}
static bool setNorm(int d,double n){n=std::clamp(n,0.,1.);return setVolume(d,n<=0.?0.:amp(minDB+n*(maxDB-minDB)));}
static bool stepVolume(int d,int ticks){
 if(!ticks||!ready())return false;const double v=volume(d);
 double next=std::clamp(db(v)+std::clamp(ticks,-8,8),minDB,maxDB);
 return setVolume(d,next<=minDB?0.:amp(next));
}
static std::string referenceText(){double d=0.;if(!referenceLevel(d))return "Set level";char b[64]{};snprintf(b,sizeof(b),"%.1f dB",d);return b;}
static bool configureReference(){
 if(!ready()||!g_host)return false;
 auto inputs=(bool(*)(const char*,int,const char*,char*,int))g_host->GetFunc("GetUserInputs");
 auto save=(void(*)(const char*,const char*,const char*,bool))g_host->GetFunc("SetExtState");
 if(!inputs||!save)return false;double d=-20.;referenceLevel(d);char buf[128]{};snprintf(buf,sizeof(buf),"%.1f",d);
 if(!inputs("Control Room Reference Level",1,"Reference level (dB)",buf,sizeof(buf)))return false;
 if(!readNumber(buf,d)||d<minDB||d>maxDB){MessageBoxA(g_host->hwnd_main,"Enter a reference level between -80 and +12 dB.","ReaNuage",MB_OK|MB_ICONWARNING);return false;}
 // Editing the setting never changes the current listening level.
 save(refSection,refKey,number(d).c_str(),true);return true;
}
static bool toggleReference(){
 if(!ready())return false;auto* t=track(0);if(!t)return false;
 if(referenceOn()){
   double old=0.;if(!getMeta(t,savedKey,old)||old<0.)return false;
   if(!setVolumeRaw(0,old))return false;clearReference();return true;
 }
 double d=0.;if(!referenceLevel(d))return configureReference();
 const double current=volume(0),target=amp(d);
 if(!std::isfinite(current)||current<0.)return false;
 if(!setMeta(t,savedKey,number(current))||!setMeta(t,engagedKey,number(target))){clearReference();return false;}
 if(!setVolumeRaw(0,target)){clearReference();return false;}
 return true;
}
static std::string title(int fx){
 auto* t=track(0);if(!t||fx<0||!apiFXCount||fx>=apiFXCount(t))return {};
 char b[512]{};
 if(apiFXNamedConfig&&apiFXNamedConfig(t,fx,"renamed_name",b,sizeof(b))&&*b)return b;
 if(apiFXGetName&&apiFXGetName(t,fx,b,sizeof(b)))return b;return {};
}
static int dimFX(){
 auto* t=track(0);if(!t||!apiFXCount)return -1;int found=-1;
 for(int i=0,n=apiFXCount(t);i<n;++i)if(title(i)=="DIM"){
  if(found>=0)return -1;found=i;
 }
 // Reserve the first four slots for folddowns. A misplaced DIM is invalid.
 return CRNative::evo()?found:found>=4?found:-1;
}
static bool fxReady(int i){auto* t=track(0);return ready()&&t&&apiFXCount&&apiFXGetEnabled&&apiFXSetEnabled&&i>=0&&i<apiFXCount(t)&&!title(i).empty();}
static bool fxOn(int i){return fxReady(i)&&apiFXGetEnabled(track(0),i);}
static bool setFX(int i,bool enable){if(!fxReady(i))return false;auto* t=track(0);if(apiFXGetEnabled(t,i)!=enable)apiFXSetEnabled(t,i,enable);return apiFXGetEnabled(t,i)==enable;}
static bool dimOn(){return fxOn(dimFX());}
static bool toggleDim(){const int i=dimFX();return i>=0&&setFX(i,!fxOn(i));}
static int evoFoldFX(int i){
 const char* names[]={"7.1.4","7.1","Stereo","Mono"};
 if(i<0||i>=4||!apiFXNamedConfig||!apiFXCount)return -1;
 auto* t=track(0);if(!t)return -1;int found=-1;
 for(int j=0,n=apiFXCount(t);j<n;++j){
  char orig[512]{};if(!apiFXNamedConfig(t,j,"original_name",orig,sizeof(orig)))continue;
  auto v=lowerParam(orig);if(v.find("channel_mapper")==std::string::npos&&v.find("channel mapper")==std::string::npos){
   if(!apiFXNamedConfig(t,j,"fx_ident",orig,sizeof(orig)))continue;
   v=lowerParam(orig);if(v.find("channel_mapper")==std::string::npos)continue;
  }
  if(title(j)==names[i]){if(found>=0)return -1;found=j;}
 }return found;
}
static int foldFX(int i){return CRNative::evo()?evoFoldFX(i):i;}
static bool foldAvailable(int i){return i>=0&&i<4&&fxReady(foldFX(i))&&title(foldFX(i))!="DIM";}
static bool foldOn(int i){return foldAvailable(i)&&fxOn(foldFX(i));}
static int foldSelected(){int found=-1;for(int i=0;i<4;++i)if(foldOn(i)){if(found>=0)return -2;found=i;}return found;}
static std::string foldName(){int i=foldSelected();return i>=0?title(foldFX(i)):i==-2?"Multiple active":"Native";}
static bool chooseFold(int i){
 if(!foldAvailable(i))return false;
 const bool evo=CRNative::evo();const bool enable=evo||!foldOn(i);JogRefreshScope guard;
 if(evo)for(int j=0;j<4;++j)if(!foldAvailable(j))return false;
 for(int j=0;j<4;++j)if(j!=i&&foldAvailable(j)&&!setFX(foldFX(j),false))return false;
 return setFX(foldFX(i),enable);
}
static bool stepFold(int delta){
 if(!delta)return false;int current=foldSelected();if(current==-2)current=-1;
 for(int i=current+(delta>0?1:-1);i>=0&&i<4;i+=(delta>0?1:-1))if(foldAvailable(i))return chooseFold(i);
 if(delta<0&&current>=0)return chooseFold(current);
 return false;
}
}
