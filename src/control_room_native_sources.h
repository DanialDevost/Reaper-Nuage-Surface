#pragma once
#include "evo_exclusive.h"
// Native Control Room phase 2. No audio processing or routing creation.
// A destination receives the two folder sums and four cue buses.
// Child track mutes select the contents of each sum independently.
namespace CRSources {
static const char* destRoles[]={"MAIN","PHONES","STUDIO_1","STUDIO_2","STUDIO_3","STUDIO_4"};
static const char* categoryRoles[]={"MIX_SOURCES","EXT_SOURCES","CUE_1","CUE_2","CUE_3","CUE_4"};
static const char* categoryNames[]={"MIX","EXT","CUE 1","CUE 2","CUE 3","CUE 4"};
static constexpr const char* sumKey="P_EXT:ReaNuage_CR_MixSum";
static constexpr const char* lastKey="P_EXT:ReaNuage_CR_LastMix";
static bool ready(){return CRNative::valid()&&apiGetVal&&apiSetVal&&apiSendCount&&apiSendValue&&apiSetSendValue&&apiGetSetSendInfo;}
static constexpr int evoCount=24;
static MediaTrack* evoSource(int i){return i>=0&&i<evoCount?CRNative::roleTrack("EVO_SOURCE_"+std::to_string(i)):nullptr;}
static MediaTrack* evoDestination(int d){return d==0?CRNative::roleTrack("MAIN"):d==2?CRNative::roleTrack("STUDIO_1"):nullptr;}
static int evoReceive(int d,int i){
 auto* t=evoDestination(d);auto* src=evoSource(i);
 if(!t||!src||!apiSendCount||!apiGetSetSendInfo)return -1;
 int found=-1;
 for(int j=0,n=apiSendCount(t,-1);j<n;++j)
  if(apiGetSetSendInfo(t,-1,j,"P_SRCTRACK",nullptr)==src){if(found>=0)return -2;found=j;}
 return found;
}
static bool evoOn(int d,int i){int j=evoReceive(d,i);return j>=0&&apiSendValue&&apiSendValue(evoDestination(d),-1,j,"B_MUTE")<.5;}
static bool evoChoose(int d,int i){
 if(!ready()||!CRNative::evo())return false;
 auto* t=evoDestination(d);int target=evoReceive(d,i);
 if(!t||target<0)return false;
 int indices[evoCount];for(int k=0;k<evoCount;++k)indices[k]=evoReceive(d,k);
 JogRefreshScope guard;
 return EvoExclusive::select(indices,evoCount,i,[&](int j,bool muted){
  if((apiSendValue(t,-1,j,"B_MUTE")>.5)==muted)return true;
  return apiSetSendValue(t,-1,j,"B_MUTE",muted?1.:0.)&&((apiSendValue(t,-1,j,"B_MUTE")>.5)==muted);
 });
}
static std::string evoName(int i){auto* t=evoSource(i);return t?CRNative::name(t):"";}
static std::string evoSelectedName(int d){
 int found=-1;for(int i=0;i<evoCount;++i)if(evoOn(d,i)){if(found>=0)return "Multiple sources";found=i;}
 return found<0?"No source":evoName(found);
}
static MediaTrack* mixTrack(int i){return i>=0&&i<8?CRNative::roleTrack("MIX_SOURCE_"+std::to_string(i+1)):nullptr;}
static MediaTrack* extTrack(int i){return i>=0&&i<6?CRNative::roleTrack(CRNative::extRoles[i]):nullptr;}
static MediaTrack* destination(int d){return d>=0&&d<6?CRNative::roleTrack(destRoles[d]):nullptr;}
static bool active(MediaTrack* t){return t&&apiGetVal&&apiGetVal(t,"B_MUTE")<.5;}
static bool sum(){auto* t=CRNative::roleTrack("MIX_SOURCES");char b[32]{};return t&&apiTrackString&&apiTrackString(t,sumKey,b,false)&&b[0]=='1';}
static int lastMix(){auto* t=CRNative::roleTrack("MIX_SOURCES");char b[32]{};if(!t||!apiTrackString||!apiTrackString(t,lastKey,b,false)||!b[0])return -1;int i=std::atoi(b);return i>=0&&i<8?i:-1;}
static bool store(const char* key,int n){auto* t=CRNative::roleTrack("MIX_SOURCES");std::string v=std::to_string(n);return t&&apiTrackString&&apiTrackString(t,key,v.data(),true);}
static int activeCount(bool ext){int n=0;for(int i=0;i<(ext?6:8);++i)if(active(ext?extTrack(i):mixTrack(i)))++n;return n;}
static bool setTrackMute(MediaTrack* t,bool muted){
 return t&&apiSetVal&&apiGetVal&&(active(t)==!muted|| (apiSetVal(t,"B_MUTE",muted?1.:0.)&&active(t)==!muted));
}
static bool sourcePath(MediaTrack* t,bool ext){
 auto* parent=CRNative::roleTrack(ext?"EXT_SOURCES":"MIX_SOURCES");
 return t&&parent&&apiGetParentTrack&&apiGetParentTrack(t)==parent&&apiGetVal(t,"B_MAINSEND")>.5;
}
static bool exclusive(bool ext,int selected){
 const int n=ext?6:8;auto* target=ext?extTrack(selected):mixTrack(selected);
 if(!sourcePath(target,ext))return false;
 // Break before make; never open the target if closing another source failed.
 for(int i=0;i<n;++i)if(i!=selected){auto* t=ext?extTrack(i):mixTrack(i);if(t&&!setTrackMute(t,true))return false;}
 return setTrackMute(target,false);
}
static bool chooseMix(int i,bool forceExclusive){
 if(CRNative::evo())return evoChoose(0,i);
 if(!ready()||!sourcePath(mixTrack(i),false))return false;
 JogRefreshScope guard;
 const bool ok=sum()&&!forceExclusive?setTrackMute(mixTrack(i),active(mixTrack(i))):exclusive(false,i);
 if(ok&&active(mixTrack(i)))store(lastKey,i);
 return ok;
}
static bool chooseExternal(int i){
 if(CRNative::evo())return evoChoose(0,i==0?21:21+i);
 if(!ready())return false;JogRefreshScope guard;return exclusive(true,i);
}
static bool toggleSum(){
 if(!ready())return false;
 if(!sum())return store(sumKey,1);
 int keep=lastMix();if(!active(mixTrack(keep))){keep=-1;for(int i=0;i<8;++i)if(active(mixTrack(i))){keep=i;break;}}
 JogRefreshScope guard;
 if(keep>=0&&!exclusive(false,keep))return false;
 return store(sumKey,0);
}
struct ReceiveSet{int index[6]{-1,-1,-1,-1,-1,-1};bool valid=false;};
static ReceiveSet receives(int d){
 ReceiveSet r;auto* t=destination(d);
 if(!t||!apiSendCount||!apiGetSetSendInfo)return r;
 MediaTrack* sources[6]{};for(int i=0;i<6;++i){sources[i]=CRNative::roleTrack(categoryRoles[i]);if(!sources[i])return r;}
 for(int j=0,n=apiSendCount(t,-1);j<n;++j){
  auto* src=static_cast<MediaTrack*>(apiGetSetSendInfo(t,-1,j,"P_SRCTRACK",nullptr));
  for(int i=0;i<6;++i)if(src==sources[i]){
   if(r.index[i]>=0)return r; // ambiguous duplicate receive: do not edit
   r.index[i]=j;break;
  }
 }
 for(int i:r.index)if(i<0)return r;r.valid=true;return r;
}
static int selected(int d){
 auto r=receives(d);auto* t=destination(d);if(!r.valid||!t||!apiSendValue)return -3;
 int found=-1;for(int i=0;i<6;++i)if(apiSendValue(t,-1,r.index[i],"B_MUTE")<.5){if(found>=0)return -2;found=i;}
 return found;
}
static std::string selectedName(int d){if(CRNative::evo())return evoSelectedName(d);int i=selected(d);return i>=0?categoryNames[i]:i==-1?"No source":i==-2?"Multiple sources":"Check receives";}
static bool setReceiveMute(MediaTrack* t,int j,bool muted){
 if((apiSendValue(t,-1,j,"B_MUTE")>.5)==muted)return true;
 return apiSetSendValue(t,-1,j,"B_MUTE",muted?1.:0.)&&((apiSendValue(t,-1,j,"B_MUTE")>.5)==muted);
}
static bool chooseDestination(int d,int cat){
 if(!ready()||cat<0||cat>=6)return false;
 auto r=receives(d);auto* t=destination(d);if(!r.valid||!t)return false;
 // Never silently sum several inputs in exclusive mode. Resolve their
 // global selector first. Do not alter any other destination or talkback.
 if((cat==0&&!sum()&&activeCount(false)>1)||(cat==1&&activeCount(true)>1))return false;
 JogRefreshScope guard;
 for(int i=0;i<6;++i)if(i!=cat&&!setReceiveMute(t,r.index[i],true))return false;
 return setReceiveMute(t,r.index[cat],false);
}
static std::string mixName(int i){
 auto* t=mixTrack(i);
 if(t&&apiSendCount&&apiGetSetSendInfo&&apiSendCount(t,-1)>0){
   auto* src=static_cast<MediaTrack*>(apiGetSetSendInfo(t,-1,0,"P_SRCTRACK",nullptr));
   if(src&&apiValidatePtr2&&apiValidatePtr2(wheelProject(),src,"MediaTrack*")){auto n=CRNative::name(src);if(!n.empty())return n;}
 }
 return t?CRNative::name(t):"Mix "+std::to_string(i+1);
}
static std::string extName(int i){auto* t=extTrack(i);return t?CRNative::name(t):"";}
}
