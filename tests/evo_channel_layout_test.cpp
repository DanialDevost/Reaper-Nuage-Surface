#include "../src/evo_channel_layout.h"
#include <cassert>
#include <iostream>
int main(){
 using namespace EvoChannel;
 for(int w:{640,800,1024,1366,1920})for(int h:{400,768,1080}){
  const auto l=layout(w,h,h-97);
  for(int i=0;i<Count;++i){auto r=l.sections[i];assert(r.w>0&&r.h>0&&r.x>=0&&r.x+r.w<=w&&r.y+r.h<=l.modeTop);
    if(i)assert(l.sections[i-1].x+l.sections[i-1].w<=r.x);
    auto f=fit(r,251,203);assert(f.x>=r.x&&f.y>=r.y&&f.x+f.w<=r.x+r.w&&f.y+f.h<=r.y+r.h);
    assert(std::abs(f.w*203-f.h*251)<=251);
    auto q=sub(f,251,203,27,19,192,161);assert(q.w>0&&q.h>0&&q.x>=f.x&&q.y>=f.y&&q.x+q.w<=f.x+f.w&&q.y+q.h<=f.y+f.h);
  }
  assert(l.sections[EQ].x<l.sections[Inserts].x&&l.sections[Inserts].x<l.sections[Aux].x);
 }
 std::cout<<"PASS: channel overview column ordering, bounds and aspect fit\n";
}
