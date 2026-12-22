#include "../src/evo_inline_layout.h"
#include <cassert>
int main(){
 for(int h:{240,480,768,1080})for(int offset:{-260,-100,0,70,90}){
  auto l=EvoInline::layout(h,offset);
  assert(l.meterTop<l.meterBottom&&l.meterBottom<l.graphTop&&l.graphTop<l.nameTop&&l.nameTop<l.controlsTop&&l.controlsTop<l.bottom);
 }
 for(int w:{48,100,171,240})for(int c=1;c<=16;++c){
  auto b=EvoInline::bars(0,w,c);assert(b.x>=0&&b.width>0&&b.x+b.width<=w);
 }
}
