#pragma once
#include "reavo_deck_protocol.h"
namespace ReaVoDeckMonitor {
enum class Page { Monitor, Mode, Edit };
enum class Op { None, Speaker, Source, Destination, Format, Fixed, Level, Dim, Mute, Mode, Prev, Next, Monitor, Edit, SpeakerChannel, SpeakerMode, Clear };
struct Key { std::string label,color; bool active=false; Op op=Op::None; int arg=0; };
using Layout=std::array<Key,15>;
struct State {
 bool ready=false,studio=false,studioAvailable=false,levelArmed=false,fixed=false,referenceAvailable=false,dim=false,dimAvailable=false,mute=false;
 bool speakerControl=false,solo=false;
 unsigned mask=0;
 std::string level,source;
 std::array<std::string,4> speakers{};
 std::array<bool,4> speakerAvailable{},speakerOn{},formatAvailable{},formatOn{};
 std::array<std::string,24> sources{};
 std::array<bool,24> sourceAvailable{},sourceOn{};
};
struct Navigation {
 Page page=Page::Monitor,prior=Page::Edit;int bank=0;bool studio=false;
 void apply(Op op){
  switch(op){case Op::Prev:bank=std::max(0,bank-1);break;case Op::Next:bank=std::min(3,bank+1);break;
   case Op::Mode:if(page==Page::Mode)page=prior;else{prior=page;page=Page::Mode;}break;
   case Op::Monitor:page=Page::Monitor;break;case Op::Edit:page=Page::Edit;break;
   case Op::Destination:studio=!studio;bank=0;break;default:break;}
 }
};
constexpr unsigned channelMask=4095u;
constexpr unsigned mutedFromSolo(unsigned solo){return solo?channelMask^(solo&channelMask):0u;}
constexpr unsigned soloForMute(unsigned mute){return mute?channelMask^(mute&channelMask):0u;}
constexpr bool complementMuteAllowed(unsigned mute){return mute!=channelMask;}
constexpr int fixedIndex(int status,int note){return (status==0x90||status==0x80)&&note>=0x36&&note<=0x3b?note-0x36:-1;}
constexpr int sourceSlot(int bank,int slot){
 constexpr int starts[]={0,9,15,21},counts[]={9,6,6,3};
 return bank>=0&&bank<4&&slot>=0&&slot<counts[bank]?starts[bank]+slot:-1;
}
constexpr const char* bankNames[]={"MIX / SUB","AUX 1-6","AUX 7-12","EXTERNAL"};
inline Key key(std::string label,Op op,int arg=0,bool enabled=true,bool active=false,const char* color="#344d63",const char* on="#367f65"){
 if(label.size()>76){size_t end=73;while(end>0&&((unsigned char)label[end]&0xc0)==0x80)--end;label=label.substr(0,end)+"...";}
 return {std::move(label),!enabled?"#25272c":active?on:color,enabled&&active,enabled?op:Op::None,arg};
}
inline Key sourceKey(const Navigation& nav,const State& s,int slot){
 if(slot==10)return key("< "+std::string(bankNames[nav.bank]),Op::Prev,0,nav.bank>0);
 if(slot==11)return key(std::string(bankNames[nav.bank])+" >",Op::Next,0,nav.bank<3);
 int i=sourceSlot(nav.bank,slot);
 return i<0?Key{}:key(s.sources[i],Op::Source,i,s.ready&&s.sourceAvailable[i],s.sourceOn[i]);
}
inline Layout layout(const Navigation& nav,const State& s){
 Layout keys{};
 if(nav.page==Page::Mode){keys[0]=key("EDIT MM",Op::Edit);keys[4]=key("QUICK EDIT",Op::None,0,false);keys[6]=key("MIX MM",Op::None,0,false);keys[8]=key("MACRO",Op::None,0,false);keys[10]=key("AUTOMATION",Op::None,0,false);keys[13]=key("MONITOR",Op::Monitor);return keys;}
 if(nav.page==Page::Edit)return keys;
 constexpr int indices[]={0,2,1,4,3,5,6,8,9,11,12,14};
 constexpr const char* labels[]={"L","R","C","LFE","Ls","Rs","Lrs","Rrs","Ltf","Rtf","Ltr","Rtr"};
 bool ready=s.ready&&!s.studio&&s.speakerControl;
 for(int i=0;i<12;++i)keys[indices[i]]=key(labels[i],Op::SpeakerChannel,i,ready,(s.mask&(1u<<i))!=0,"#34434f",s.solo?"#b18837":"#b43d43");
 keys[7]=key("CLEAR",Op::Clear,0,ready,s.mask!=0);
 keys[10]=key(s.solo?"SOLO":"MUTE",Op::SpeakerMode,0,ready,s.solo,"#56393e","#b18837");
 if(s.mask)keys[10].op=Op::None;
 keys[13]=key("MON MUTE",Op::Mute,0,s.ready,s.mute,"#56393e","#b43d43");
 return keys;
}
inline std::string serialize(const Navigation& nav,const Layout& l){
 using ReaVoDeckProtocol::json;
 std::string out="{\"event\":\"layout\",\"name\":"+json(nav.page==Page::Monitor?"Monitor":nav.page==Page::Edit?"Edit MM":"Mode")+",\"keys\":[";
 for(int i=0;i<15;++i){if(i)out+=',';const auto& k=l[i];out+="{\"index\":"+std::to_string(i)+",\"label\":"+json(k.label)+",\"color\":"+json(k.color.empty()?"#23262a":k.color)+",\"active\":"+(k.active?"true":"false")+"}";}
 return out+"]}";
}
}
