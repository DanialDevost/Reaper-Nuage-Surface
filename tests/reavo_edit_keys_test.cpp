#include "../src/reavo_edit_keys.h"
#include <cstdlib>
#include <fstream>
#include <set>
#include <string>
using namespace ReaVoEditKeys;
static void check(bool b){if(!b)std::abort();}
int main(int argc,char** argv){
 check(argc==3);
 check(count==39);
 std::set<std::pair<int,int>> bindings;std::set<std::string> ids;
 std::ifstream base(argv[1]),complete(argv[2]);check(base.good()&&complete.good());
 std::string line,actual;
 while(std::getline(base,line)){check((bool)std::getline(complete,actual)&&line==actual);}
 for(const auto& k:keys){
  check(bindings.emplace(k.mods,k.vk).second);check(ids.emplace(k.id).second);
  check(!(k.vk>=48&&k.vk<=57));check(!(k.vk>=112&&k.vk<=123));check(k.vk!=189&&k.vk!=187&&k.vk!=192&&k.vk!=27);
  check((bool)std::getline(complete,actual));
  check(actual=="KEY "+std::to_string(k.mods)+" "+std::to_string(k.vk)+" _REAVO_EDIT_"+k.id+" 0");
 }
 check(!std::getline(complete,actual));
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
