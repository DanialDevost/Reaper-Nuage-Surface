#include <algorithm>
#include <array>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using DWORD=unsigned long;DWORD nowTick=1000;DWORD GetTickCount(){return nowTick;}
struct MediaTrack{double vol=1;bool mute=false;std::string guid;std::map<std::string,double> meta;std::array<std::array<double,2>,6> sends{},recvs{};};
struct ReaProject{bool valid=true,clickPresent=true,evoTemplate=false;int layout=12;bool altFold=false;MediaTrack root,talk,click;std::array<MediaTrack,6> dest,ext;std::array<MediaTrack,8> mix;std::array<MediaTrack,4> mon;bool sum=false,dim=false;int last=-1;unsigned folds=0,solos=0;};
ReaProject* current=nullptr,*loadingProject=nullptr;
ReaProject* wheelProject(){return current;} std::string focusGuid(MediaTrack* t){return t?t->guid:"";}
std::string panOutputCode(MediaTrack*,int){return std::to_string(current->layout);}
std::string disk;int saves=0;bool failVolume=false;
const char* getStateMock(const char*,const char*){return disk.c_str();}
void setStateMock(const char*,const char*,const char* s,bool persist){assert(persist);disk=s;++saves;}
ReaProject* loadMock(){return loadingProject;}
struct ProjectStateContext{};struct project_config_extension_t{bool(*ProcessExtensionLine)(const char*,ProjectStateContext*,bool,project_config_extension_t*);void(*SaveExtensionConfig)(ProjectStateContext*,bool,project_config_extension_t*);void(*BeginLoadProjectState)(bool,project_config_extension_t*);void* userData;};
struct Host{void* GetFunc(const char* name){if(!strcmp(name,"GetExtState"))return reinterpret_cast<void*>(&getStateMock);if(!strcmp(name,"SetExtState"))return reinterpret_cast<void*>(&setStateMock);return reinterpret_cast<void*>(&loadMock);}int Register(const char*,void*){return 1;}} host;
Host* g_host=&host;
auto apiGetVal=+[](MediaTrack* t,const char* field)->double{return !strcmp(field,"D_VOL")?t->vol:t->mute;};
auto apiSetVal=+[](MediaTrack* t,const char* field,double v)->bool{if(!strcmp(field,"D_VOL")){if(failVolume)return false;t->vol=v;}else t->mute=v>.5;return true;};
auto apiSendValue=+[](MediaTrack* t,int category,int i,const char* field)->double{return (category==-1?t->recvs:t->sends)[i][!strcmp(field,"D_VOL")?1:0];};
auto apiSetSendValue=+[](MediaTrack* t,int category,int i,const char* field,double v)->bool{(category==-1?t->recvs:t->sends)[i][!strcmp(field,"D_VOL")?1:0]=v;return true;};
namespace CRNative{
bool valid(){return current&&current->valid;}
bool evo(){return current&&current->evoTemplate;}
MediaTrack* roleTrack(const char* role){if(!valid())return nullptr;return !strcmp(role,"ROOT")?&current->root:&current->talk;}
void discover(bool){}
}
namespace CRSources{
const char* sumKey="sum";const char* lastKey="last";
bool ready(){return CRNative::valid();}
struct ReceiveSet{int index[6]{0,1,2,3,4,5};bool valid=true;};
ReceiveSet receives(int){return {};}
MediaTrack* mixTrack(int i){return &current->mix[i];} MediaTrack* extTrack(int i){return &current->ext[i];}
bool active(MediaTrack* t){return t&&!t->mute;}
bool setTrackMute(MediaTrack* t,bool b){if(!t)return false;t->mute=b;return true;}
bool setReceiveMute(MediaTrack* t,int i,bool b){return apiSetSendValue(t,-1,i,"B_MUTE",b);}
bool sum(){return current->sum;}int lastMix(){return current->last;}
bool store(const char* k,int v){if(!strcmp(k,sumKey))current->sum=v;else current->last=v;return true;}
}
namespace CRLevels{
constexpr double maxDB=12.;
double amp(double d){return std::pow(10.,d/20.);}bool ready(){return CRNative::valid();}
std::string number(double d){char b[80];snprintf(b,sizeof(b),"%.17g",d);return b;}
bool readNumber(const char* s,double& n){char* e; n=strtod(s,&e);return e!=s&&!*e&&std::isfinite(n);}
MediaTrack* track(int d){return &current->dest[d];}
double volume(int d){return track(d)->vol;}
int dimFX(){return 4;}
bool fxReady(int i){return i>=0&&i<=4;}
bool dimOn(){return current->dim;}
bool foldAvailable(int i){return i>=0&&i<4;}std::string title(int i){return std::string(current->altFold?"Alternative":"Fold")+std::to_string(i);}
bool foldOn(int i){return current->folds&(1u<<i);}
bool setFX(int i,bool b){if(i==4)current->dim=b;else if(b)current->folds|=1u<<i;else current->folds&=~(1u<<i);return true;}
const char* savedKey="saved",*engagedKey="target";
bool getMeta(MediaTrack* t,const char* k,double& v){if(!t->meta.count(k))return false;v=t->meta.at(k);return true;}
bool setMeta(MediaTrack* t,const char* k,const std::string& v){t->meta[k]=std::stod(v);return true;}
void clearReference(){track(0)->meta.clear();}
}
namespace CRMonitors{MediaTrack* track(int i){return &current->mon[i];}int mainReceive(int){return 0;}bool available(int){return true;}}
namespace CRSpeakers{struct Map{MediaTrack* track;int fx=0,count=12;bool standard=true;bool valid()const{return !!track;}};
Map resolve(){return {&current->dest[0],0,current->layout,true};}unsigned mask(const Map&){return current->solos;}bool write(const Map&,unsigned v){current->solos=v;return true;}}
namespace MasterMFD{void releaseCRTalk(){}namespace CRTalk{struct Routes{MediaTrack* track;int index[5]{0,1,2,3,4};bool valid=true;};Routes routes(){return {&current->talk};}bool release(){return true;}}}
namespace CRClick{MediaTrack* track(bool=false){return current&&current->clickPresent?&current->click:nullptr;}bool available(){return track()!=nullptr;}bool on(){return available()&&!track()->mute;}struct Send{MediaTrack* source;int index;bool valid()const{return !!source;}};Send route(int d){return {track(),d};}}
struct JogRefreshScope{};int notices=0;void routeNotice(const char*){++notices;}void redrawNuageRacks(){}

#include "../src/control_room_persistence.h"

static void tick(int dt=600){nowTick+=dt;CRPersistence::service();}
int main(){
 ReaProject a,b,c; a.root.guid="A";b.root.guid="B";c.root.guid="C";
 a.dest[0].vol=.25;a.dest[1].vol=.7;a.dest[1].mute=true;a.mon[1].mute=true;a.mon[2].mute=true;a.mon[3].mute=true;
 a.dim=true;a.folds=2;a.solos=4;a.sum=true;a.last=3;a.mix[4].mute=true;a.ext[2].mute=true;
 a.dest[2].recvs[3][0]=1;a.mon[0].recvs[0][0]=0;
 a.talk.mute=false;a.talk.sends[2]={1,.18};a.click.mute=true;a.click.vol=.4;a.click.sends[4]={1,.12};
 a.dest[0].meta["saved"]=.6;a.dest[0].meta["target"]=.25;
 current=&a;CRPersistence::init();tick();assert(a.talk.mute);assert(CRPersistence::complete(CRPersistence::studio));assert(!disk.empty());
 assert(CRPersistence::decode(disk)==CRPersistence::studio);assert(CRPersistence::decode("bad").empty());
 assert(CRPersistence::decode("1;x=0;x=1").empty());assert(!CRPersistence::complete(CRPersistence::decode("1;d0.vol=0.5")));
 int n=saves;tick();assert(saves==n);
 current=&b;b.talk.mute=false;tick();
 assert(b.talk.mute&&b.dest[0].vol==.25&&b.dest[1].mute&&b.dest[1].vol==.7);
 assert(b.mon[1].mute&&b.mon[2].mute&&b.mon[3].mute&&!b.mon[0].mute);
 assert(b.dim&&b.folds==2&&b.solos==4&&b.sum&&b.last==3&&b.mix[4].mute&&b.ext[2].mute);
 assert(b.dest[2].recvs[3][0]==1&&b.click.mute&&b.click.vol==.4&&b.click.sends[4][1]==.12&&b.talk.sends[2][1]==.18);
 assert(b.dest[0].meta.at("saved")==.6&&b.dest[0].meta.at("target")==.25);
 b.dest[0].vol=.5;b.click.vol=.9;tick();assert(CRPersistence::studio.at("d0.vol")==.5);
 // A reload that reuses the same project pointer must not seed its defaults.
 loadingProject=&b;CRPersistence::beginLoad(false,nullptr);
 b.dest[0].vol=1;b.click.vol=1;b.talk.mute=false;tick();assert(b.dest[0].vol==1);
 loadingProject=nullptr;tick();assert(b.dest[0].vol==.5&&b.click.vol==.9&&b.talk.mute);
 // Undo callbacks are not project loads; user changes are captured.
 loadingProject=&b;CRPersistence::beginLoad(true,nullptr);loadingProject=nullptr;b.dest[0].vol=.3;tick();assert(CRPersistence::studio.at("d0.vol")==.3);
 // EVO project uses project-native state and must not restore legacy settings.
 ReaProject evo; evo.evoTemplate=true;evo.root.guid="EVO";evo.dest[0].vol=.12;evo.talk.mute=false;current=&evo;tick();assert(evo.dest[0].vol==.12&&!evo.talk.mute&&CRPersistence::studio.at("d0.vol")==.3);
 // Invalid project must not overwrite the studio state.
 c.valid=false;current=&c;tick();assert(CRPersistence::studio.at("d0.vol")==.3);
 current=&a;tick();assert(a.dest[0].vol==.3);
 // Layout-specific selections do not overwrite the other layout.\n c.valid=true;c.layout=6;c.altFold=true;c.folds=4;c.solos=2;current=&c;tick();assert(c.folds==4&&c.solos==2);\n current=&a;a.folds=0;a.solos=0;tick();assert(a.folds==2&&a.solos==4);\n c.dest[0].vol=1;
 // Fault during restore must leave outputs muted and keep the previous snapshot.
 c.valid=true;current=&c;failVolume=true;tick();assert(CRPersistence::blocked&&notices==1);
 for(auto& t:c.dest)assert(t.mute);
 for(auto& t:c.mon)assert(t.mute);
 assert(CRPersistence::studio.at("d0.vol")==.3);
 failVolume=false;tick();assert(c.dest[0].vol==1&&CRPersistence::studio.at("d0.vol")==.3);
 // Restart simulation: re-read the on-disk snapshot and restore to the new active project.
 CRPersistence::shutdown();CRPersistence::studio.clear();CRPersistence::project=nullptr;CRPersistence::rootGuid.clear();
 CRPersistence::synced=CRPersistence::blocked=false;current=&c;c.clickPresent=false;CRPersistence::init();tick();
 assert(c.dest[0].vol==.3&&c.talk.mute&&CRPersistence::studio.at("click.vol")==.9);
 CRPersistence::shutdown();
 puts("PASS: cold seed, disk round trip, project switch, same-pointer load, undo exclusion, missing click, invalid project, failed restore fail-closed, restart");
}

