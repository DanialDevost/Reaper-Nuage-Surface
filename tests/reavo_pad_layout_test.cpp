#include "../src/reavo_pad_layout.h"
#include <cstdlib>
using namespace ReaVoPadLayout;
int main(){
 auto check=[](bool pass){if(!pass)std::abort();};
 check(busSlot(0)==12&&busSlot(7)==19);
 for(int i=0;i<8;++i){
  check(inside(parameter(i))&&inside(switchKey(i))&&inside(bus(i))&&inside(mode(i)));
  check(!overlaps(parameter(i),switchKey(i))&&!overlaps(graph,parameter(i))&&!overlaps(meter,bus(i)));
  check(!overlaps(splitKey(i,0),splitKey(i,1)));
  for(int j=i+1;j<8;++j){check(!overlaps(parameter(i),parameter(j)));check(!overlaps(switchKey(i),parameter(j)));check(!overlaps(bus(i),bus(j)));check(!overlaps(mode(i),mode(j)));}
 }
}
