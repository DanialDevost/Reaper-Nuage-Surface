#include "../src/reavo_edit_keys.h"
#include "../src/reavo_edge_edit.h"
#include <cstdlib>
#include <fstream>
#include <set>
#include <string>
using namespace ReaVoEditKeys;
static void check(bool b){if(!b)std::abort();}
int main(int argc,char** argv){
 check(argc==3);
 check(count==54);
 std::set<std::pair<int,int>> bindings;std::set<std::string> ids;
 std::ifstream base(argv[1]),complete(argv[2]);check(base.good()&&complete.good());
 std::string line,actual;
 while(std::getline(base,line)){check((bool)std::getline(complete,actual)&&line==actual);}
 for(const auto& k:keys){
  check(ids.emplace(k.id).second);if(!k.vk)continue;check(bindings.emplace(k.mods,k.vk).second);
  check(!(k.vk>=48&&k.vk<=57));check(!(k.vk>=112&&k.vk<=123));check(k.vk!=189&&k.vk!=187&&k.vk!=192&&k.vk!=27);
  check((bool)std::getline(complete,actual));
  check(actual=="KEY "+std::to_string(k.mods)+" "+std::to_string(k.vk)+" _REAVO_EDIT_"+k.id+" 0");
 }
 check(!std::getline(complete,actual));
 auto binding=[](Op op){for(const auto& k:keys)if(k.op==op)return k.vk;return -1;};
 // Approved physical PERIBOARD layout, independent of the generated file.
 check(binding(Op::Cut)=='Q'&&binding(Op::Copy)=='W'&&binding(Op::Paste)=='H');
 check(binding(Op::Clip)=='A'&&binding(Op::Head)=='S'&&binding(Op::Tail)=='G');
 check(binding(Op::Undo)==8&&binding(Op::Erase)==13&&binding(Op::Delete)==46);
 check(binding(Op::Range)=='C'&&binding(Op::RangeCaps)==20&&binding(Op::Blue)=='X');
 check(binding(Op::Fade)=='V'&&binding(Op::Trim)=='N'&&binding(Op::TrackSelect)=='Z');
 check(binding(Op::PlayMenu)==9&&binding(Op::PlayStop)==32&&binding(Op::JumpLeft)==37&&binding(Op::JumpRight)==39);
 using namespace ReaVoEdgeEdit;
 check(intersects(1,5,1)&&intersects(1,5,5)&&!intersects(1,5,6)&&!intersects(1,1,1));
 check(pick(Choice::Clip,1,5,2)==Edge::Head&&pick(Choice::Clip,1,5,4)==Edge::Tail);
 auto head=trimRequest(Edge::Head,3.456);auto tail=trimRequest(Edge::Tail,3.456);
 check(head.flag==1&&head.what==1&&head.units==1&&head.value==3.456&&!head.reverse&&head.copies==0);
 check(tail.flag==1&&tail.what==3&&tail.units==1&&tail.value==3.456&&!tail.reverse&&tail.copies==0);
 check(edgeAligned(Edge::Head,3.456,5,3.456)&&edgeAligned(Edge::Tail,1,3.456,3.456)&&!edgeAligned(Edge::Head,1,5,3.456));
 check(pick(Choice::Clip,1,5,3)==Edge::Head&&pick(Choice::Head,1,5,4)==Edge::Head&&pick(Choice::Tail,1,5,2)==Edge::Tail);
 auto r=setPoint({2,8},4,true);check(r.start==4&&r.end==8);
 r=setPoint(r,1,false);check(r.start==1&&r.end==1);
 r=setPoint(r,9,true);check(r.start==9&&r.end==9);
 r=setPoint(r,-1,true);check(r.start==9&&r.end==9);
 check(scopeAllowed(Scope::Items,1,false,true,0,false));
 check(!scopeAllowed(Scope::Items,0,false,false,1,false));
 check(!scopeAllowed(Scope::MutableItems,1,false,true,1,false));
 check(!scopeAllowed(Scope::MutableItems,1,true,false,1,false));
 check(!scopeAllowed(Scope::Tracks,0,false,false,1,true));
 check(scopeAllowed(Scope::Tracks,0,false,false,1,false));
}
