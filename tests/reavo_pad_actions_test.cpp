#include "../src/reavo_pad_actions.h"
#include <cstdlib>
using namespace ReaVoPadActions;
static void check(bool v){if(!v)std::abort();}
int main(){
 check(lastBank(0)==0&&lastBank(10)==0&&lastBank(11)==1&&lastBank(20)==1&&lastBank(21)==2);
 check(clampBank(-1,40)==0&&clampBank(4,19)==1&&clampBank(2,0)==0);
 check(trackIndex(1,0)==10&&trackIndex(2,9)==29);
 check(selection(false,false,0)==Toggle&&selection(false,true,350)==Exclusive&&selection(false,true,351)==Toggle);
 check(selection(true,true,1)==Range&&selection(true,false,1000)==Range);
 for(int i=0;i<slots;++i)check(trackCommand(i)<all);
 for(int i=0;i<softKeys;++i)check(softCommand(i)==100+i);
 check(megaFirst+megaModes-1==315);
}
