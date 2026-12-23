#pragma once
#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#include <vector>

// REAPER's I_FOLDERDEPTH is a per-track delta, not an absolute depth.
// Reconstruct the hierarchy in project order. Match roles locally, not globally.
namespace EvoCRLayout {
struct Track { std::string name; int delta=0; };
inline std::string normalized(const std::string& s){
 std::string out;
 for(unsigned char c:s)if(std::isalnum(c))out+=(char)std::tolower(c);
 return out;
}
struct Layout {
 bool recognized=false,valid=false;
 std::map<std::string,int> roles;
 std::vector<bool> excluded;
 std::string diagnostic;
 int get(const std::string& role)const{auto i=roles.find(role);return i==roles.end()?-1:i->second;}
};
inline Layout discover(const std::vector<Track>& tracks){
 const int n=(int)tracks.size();Layout result;result.excluded.resize(n,false);
 std::vector<int> parent(n,-1),stack;std::vector<std::string> names;
 for(int i=0;i<n;++i){
  names.push_back(normalized(tracks[i].name));
  if(!stack.empty())parent[i]=stack.back();
  if(tracks[i].delta>0)for(int j=0;j<tracks[i].delta&&j<n;++j)stack.push_back(i);
  else for(int j=tracks[i].delta;j<0&&!stack.empty();++j)stack.pop_back();
 }
 auto is=[&](int i,const char* s){return i>=0&&i<n&&names[i]==normalized(s);};
 auto child=[&](int p,const std::string& label){
  if(p<0)return -1;
  int found=-1;auto key=normalized(label);
  for(int i=0;i<n;++i)if(parent[i]==p&&names[i]==key){if(found>=0)return -1;found=i;}
  return found;
 };
 auto within=[&](int i,int p){if(p<0)return false;for(int j=i;j>=0;j=parent[j])if(j==p)return true;return false;};
 auto protect=[&](int p){for(int i=0;i<n;++i)if(within(i,p))result.excluded[i]=true;};
 std::vector<int> roots;
 for(int i=0;i<n;++i)if(is(i,"Control Room")&&tracks[i].delta>0){
  // The new template is distinguished by Auxes or a nested Control Room destination.
  int s=child(i,"Sources"),d=child(i,"Destinations");
  if(child(s,"Auxes")>=0||child(d,"Control Room")>=0){
   roots.push_back(i);protect(i);
  }
 }
 result.recognized=!roots.empty();
 auto candidateOutput=[&](int i,int r){
  return is(i,"Outputs")&&child(i,"Speaker Sets")>=0&&(parent[i]==parent[r]||within(i,r));
 };
 for(int r:roots)for(int i=0;i<n;++i)if(candidateOutput(i,r))protect(i);
 if(roots.size()!=1){result.diagnostic=roots.empty()?"No EVO Control Room folder found. Expected Control Room > Sources / Destinations.":"Multiple EVO Control Room folders found; controls disabled.";return result;}
 const int r=roots[0],s=child(r,"Sources"),d=child(r,"Destinations");
 auto put=[&](const std::string& role,int i){if(i>=0)result.roles[role]=i;};
 put("ROOT",r);put("SOURCES",s);put("DESTINATIONS",d);
 int main=child(d,"Control Room");if(main<0)main=child(d,"Main");
 put("MAIN",main);put("TALKBACK",child(r,"Talkback"));
 std::vector<int> outputs;
 for(int i=0;i<n;++i)if(candidateOutput(i,r))outputs.push_back(i);
 const int out=outputs.size()==1?outputs[0]:-1,sets=child(out,"Speaker Sets");
 put("OUTPUTS",out);put("MONITORS",sets);put("STUDIO_1",child(out,"Studio 01"));
 const int mix=child(s,"Mix Sources"),aux=child(s,"Auxes"),ext=child(s,"Ext Sources");
 put("MIX_SOURCES",mix);put("AUXES",aux);put("EXT_SOURCES",ext);
 put("EVO_SOURCE_0",child(mix,"Main Mix"));
 for(int i=1;i<=8;++i)put("EVO_SOURCE_"+std::to_string(i),child(mix,"Sub "+std::to_string(i)));
 for(int i=1;i<=12;++i)put("EVO_SOURCE_"+std::to_string(8+i),child(aux,"Aux "+std::to_string(i)));
 put("EVO_SOURCE_21",ext);put("EVO_SOURCE_22",child(ext,"Ext PC"));put("EVO_SOURCE_23",child(ext,"Aux"));
 const char* roles[]={"MONITOR_A","MONITOR_B","MONITOR_C","MONITOR_D"};
 const char* labels[]={"Main","Alt 1","Alt 2","Alt 3"};
 for(int i=0;i<4;++i)put(roles[i],child(sets,labels[i]));
 result.valid=main>=0&&s>=0;
 result.diagnostic=result.valid?"EVO Control Room recognized.":"EVO Control Room incomplete: missing Sources or Destinations > Control Room.";
 if(out<0)result.diagnostic+="\nSpeaker Sets: missing or ambiguous Outputs folder.";
 if(mix<0||aux<0||ext<0)result.diagnostic+="\nOne or more source folders missing.";
 result.diagnostic+="\nResolved "+std::to_string(result.roles.size())+" roles; "+std::to_string(std::count(result.excluded.begin(),result.excluded.end(),true))+" protected tracks.";
 return result;
}
}
