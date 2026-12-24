#pragma once
#include "reavo_deck_protocol.h"
namespace ReaVoDeckMonitor {
enum class Page { Monitor, Sources, Mode };
enum class Op { None, Speaker, SourceMenu, Destination, Format, Fixed, Level, Dim, Mute, Mode, Source, Prev, Next, Back, Monitor };
struct Key { std::string label,color; bool active=false; Op op=Op::None; int arg=0; };
using Layout=std::array<Key,15>;
struct State {
 bool ready=false,studio=false,studioAvailable=false,levelArmed=false,fixed=false,referenceAvailable=false,dim=false,dimAvailable=false,mute=false;
 std::string level,source;
 std::array<std::string,4> speakers{};
 std::array<bool,4> speakerAvailable{},speakerOn{},formatAvailable{},formatOn{};
 std::array<std::string,24> sources{};
 std::array<bool,24> sourceAvailable{},sourceOn{};
};
struct Navigation {
 Page page=Page::Monitor;int bank=0;bool studio=false;
 void apply(Op op){
  switch(op){case Op::SourceMenu:page=Page::Sources;bank=0;break;
   case Op::Prev:bank=std::max(0,bank-1);break;case Op::Next:bank=std::min(2,bank+1);break;
   case Op::Mode:page=Page::Mode;break;case Op::Back:case Op::Monitor:page=Page::Monitor;break;
   case Op::Destination:studio=!studio;break;default:break;}
 }
};
inline Layout layout(const Navigation& nav,const State& s){
 Layout keys{};
 auto set=[&](int i,std::string label,Op op,int arg=0,bool enabled=true,bool active=false,const char* color="#344d63", const char* on="#367f65"){
  if(label.size()>76){size_t end=73;while(end>0&&((unsigned char)label[end]&0xc0)==0x80)--end;label=label.substr(0,end)+"...";}
  keys[i]={std::move(label),!enabled?"#25272c":active?on:color,enabled&&active,enabled?op:Op::None,arg};
 };
 if(nav.page==Page::Mode){set(13,"MONITOR",Op::Monitor,0,true,false,"#785b26");set(14,"RETURN",Op::Back);return keys;}
 if(nav.page==Page::Sources){
  constexpr int start[]={0,9,21},count[]={9,12,3};
  for(int i=0;i<count[nav.bank];++i){int src=start[nav.bank]+i;
   set(i,s.sources[src].empty()?"":s.sources[src],Op::Source,src,s.ready&&s.sourceAvailable[src],s.sourceOn[src],"#315b70");
  }
  const char* pages[]={"MIX / SUB","AUX","EXTERNAL"};
  set(12,"< "+std::string(pages[nav.bank]),Op::Prev,0,nav.bank>0);
  set(13,std::string(pages[nav.bank])+" >",Op::Next,0,nav.bank<2);
  set(14,"BACK",Op::Back);return keys;
 }
 bool main=s.ready&&!s.studio;
 for(int i=0;i<4;++i)set(i,s.speakers[i].empty()?"SPKR "+std::to_string(i+1):s.speakers[i],Op::Speaker,i,main&&s.speakerAvailable[i],s.speakerOn[i],"#45516c");
 set(4,"SOURCE\n"+(s.ready?s.source:"NO ROOM"),Op::SourceMenu,0,s.ready,false,"#315b70");
 set(5,s.studio?"STUDIO 01":"CONTROL ROOM",Op::Destination,0,s.studio||(s.ready&&s.studioAvailable),s.studio,"#315b70");
 const char* formats[]={"7.1.4","7.1","STEREO","MONO"};
 for(int i=0;i<4;++i)set(6+i,formats[i],Op::Format,i,main&&s.formatAvailable[i],s.formatOn[i],"#315b70");
 set(10,s.referenceAvailable?"FIXED":"SET REF\nIN PANEL",Op::Fixed,0,main&&s.referenceAvailable,s.fixed,"#63532e","#b18837");
 set(11,"LEVEL\n"+(s.ready?s.level:"--"),Op::Level,0,s.ready&&(!main||!s.fixed),s.levelArmed,"#315b70");
 set(12,"DIM",Op::Dim,0,main&&s.dimAvailable,s.dim,"#64512d","#b18837");
 set(13,"MUTE",Op::Mute,0,s.ready,s.mute,"#56393e","#b43d43");
 set(14,"MODE",Op::Mode);
 return keys;
}
inline std::string serialize(const Navigation& nav,const Layout& l){
 using ReaVoDeckProtocol::json;
 std::string out="{\"event\":\"layout\",\"name\":"+json(nav.page==Page::Monitor?"Monitor":nav.page==Page::Sources?"Monitor Sources":"Mode")+",\"keys\":[";
 for(int i=0;i<15;++i){if(i)out+=',';const auto& k=l[i];out+="{\"index\":"+std::to_string(i)+",\"label\":"+json(k.label)+",\"color\":"+json(k.color.empty()?"#23262a":k.color)+",\"active\":"+(k.active?"true":"false")+"}";}
 return out+"]}";
}
}
