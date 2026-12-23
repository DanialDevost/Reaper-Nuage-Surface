#include "../src/evo_cr_layout.h"
#include <iostream>
using namespace EvoCRLayout;
static std::vector<Track> templateTracks(){
 std::vector<Track> v={{"Control Room",1},{"Sources",1},{"Mix Sources",1},{"Main Mix",0}};
 for(int i=1;i<=8;++i)v.push_back({"Sub "+std::to_string(i),i==8?-1:0});
 v.push_back({"Auxes",1});
 for(int i=1;i<=12;++i)v.push_back({"Aux "+std::to_string(i),i==12?-1:0});
 v.insert(v.end(),{{"Ext Sources",1},{"Ext PC",0},{"Aux",-2},{"Talkback",0},{"Destinations",1},{"Control Room",-2},{"Outputs",1},{"Speaker Sets",1},{"Main",0},{"Alt 1",0},{"Alt 2",0},{"Alt 3",-1},{"Studio 01",-1}});
 return v;
}
int main(){
 auto v=templateTracks();auto a=discover(v);
 if(!a.recognized||!a.valid||a.get("MAIN")!=30||a.get("EVO_SOURCE_0")!=3||a.get("MONITOR_A")!=33||a.get("STUDIO_1")!=37||a.get("EVO_SOURCE_20")!=24)return 1;
 if(std::count(a.excluded.begin(),a.excluded.end(),true)!=38)return 2;
 // Arbitrary enclosing project folder and another unrelated Outputs folder.
 v.insert(v.begin(),{{"Session",1},{"Music",0}});v.back().delta=-2;
 v.insert(v.end(),{{"Outputs",1},{"Print",-1},{"Ordinary",0}});
 auto b=discover(v);
 if(!b.valid||b.get("MAIN")!=32||b.get("MONITOR_A")!=35||b.excluded[0]||b.excluded[1]||b.excluded[v.size()-2])return 3;
 // Missing speaker section must not send us back to legacy discovery.
 auto c=templateTracks();c.resize(31);auto d=discover(c);
 if(!d.recognized||!d.valid||d.get("MONITOR_A")!=-1||!d.excluded[30])return 4;
 // Nested Outputs under the Control Room rather than its sibling.
 c=templateTracks();c[30].delta=-1;c.back().delta=-2;
 auto e=discover(c);if(!e.valid||e.get("MONITOR_A")!=33||!e.excluded[37])return 5;
 // Duplicate Control Room structures are ambiguous and must not bind controls.
 auto f=templateTracks();auto again=templateTracks();f.insert(f.end(),again.begin(),again.end());
 auto g=discover(f);if(!g.recognized||g.valid||g.get("MAIN")!=-1)return 6;
 std::cout<<"PASS: EVO template, nested folder, unrelated Outputs, incomplete output, nested Outputs, duplicate root\n";
}
