#pragma once
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ReaVoMixKeys {
struct Entry {
 int id=0;
 std::string hint,action,label;
 bool present=false;
};
inline std::vector<std::string> fields(const std::string& line) {
 std::vector<std::string> result;
 size_t start=0;
 for(size_t end=0;end<=line.size();++end)if(end==line.size()||line[end]==','){
  result.emplace_back(line.substr(start,end-start));start=end+1;
 }
 for(auto& value:result){while(!value.empty()&&(value.back()=='\r'||value.back()==' '||value.back()=='\t'))value.pop_back();
  size_t i=0;while(i<value.size()&&(value[i]==' '||value[i]=='\t'))++i;if(i)value.erase(0,i);
 }
 return result;
}
inline std::unordered_map<int,Entry> parseMixerMM(const std::string& text){
 std::unordered_map<int,Entry> result;
 size_t off=0;
 while(off<text.size()){
  size_t next=text.find('\n',off);if(next==std::string::npos)next=text.size();
  const auto line=fields(text.substr(off,next-off));
  if(line.size()>=9&&line[0]=="BIND"){
   char* tail=nullptr;long id=std::strtol(line[1].c_str(),&tail,10);
   if(tail&&*tail=='\0'&&id>0&&id<=9999){
    Entry e;e.id=static_cast<int>(id);e.hint=line[2];e.action=line[3];e.label=line[8].empty()?line[2]:line[8];
    if(e.label.empty())e.label=e.action;
    e.present=true;result[e.id]=std::move(e);
   }
  }
  off=next+1;
 }
 return result;
}
struct ArtDef {std::string offImage,onImage,help,caption;};
inline std::unordered_map<int,ArtDef> parseMixerArtwork(const std::string& text){
 std::unordered_map<int,ArtDef> result;
 int slot=-1;size_t off=0;
 while(off<text.size()){
  size_t next=text.find('\n',off);if(next==std::string::npos)next=text.size();
  auto line=fields(text.substr(off,next-off));
  if(line.size()>1&&line[0]=="COMPOUND"){
   char* end=nullptr;long id=std::strtol(line[1].c_str(),&end,10);
   slot=(end&&!*end&&id>0&&id<=9999)?static_cast<int>(id):-1;
  }else if(slot>=0&&line.size()>=2){
   auto& d=result[slot];
   if(line[0]=="IMAGE"&&line.size()>=3){d.offImage=line[1];d.caption=line[2];}
   else if(line[0]=="IMAGE_CONDITION"&&line.size()>=6){d.onImage=line[line.size()-2];}
   else if(line[0]=="PAR_CONDITION"&&line.size()>=8){d.onImage=line[line.size()-2];}
   else if(line[0]=="HELP")d.help=line[1];
  }
  off=next+1;
 }
 return result;
}
enum class Page { Root, Mix, Automation, Routing, Faders };
inline std::array<int,10> buttons(Page page,int bank=0){
 switch(page){
 case Page::Root:return {305,306,307,308,309,606,607,410,411,506};
 case Page::Mix:return {305,306,307,308,309,314,408,409,414,507};
 case Page::Automation:return {305,306,307,308,309,513,514,311,312,304};
 case Page::Routing:return {305,306,307,308,309,412,508,509,510,605};
 case Page::Faders:{
  std::array<int,10> out={305,306,307,308,309,0,0,0,0,0};
  for(int i=0;i<5;++i){int aux=bank*5+i+1;if(aux<=12)out[i+5]=-aux;}
  return out;
 }
 }
 return {};
}
inline std::string fallback(int id){
 switch(id){case 305:return "PATH";case 306:return "EQ";case 307:return "DYN";case 308:return "AUX";case 309:return "PLUG-INS";
 case 606:return "MIX MENU";case 607:return "FADERS TO";case 410:return "SOLO";case 411:return "MUTE";case 506:return "PARAM ENABLE";
 case 314:return "MIX ON";case 408:return "PRIME";case 409:return "PREVIEW";case 414:return "WRITE / TRIM";case 507:return "ISOL";
 case 513:return "IN";case 514:return "OUT";case 311:return "ACTIVE IN";case 312:return "ACTIVE OUT";case 304:return "AUTO SAFE";
 case 412:return "PATCH";case 508:return "INSERT CONFIG";case 509:return "PATH COPY";case 510:return "PATH ORDER";case 605:return "LIB";
 default:if(id<0)return "AUX "+std::to_string(-id);return "--";}
}
inline bool isMode(int id){return id>=305&&id<=309;}
inline int modeIndex(int id){switch(id){case 305:return 0;case 306:return 1;case 307:return 2;case 308:return 3;case 309:return 5;default:return -1;}}
inline bool isSupported(int id){return isMode(id)||id==606||id==607||id==410||id==411||id==506||id==513||id==514||id==409||id==508||id<0;}
}
