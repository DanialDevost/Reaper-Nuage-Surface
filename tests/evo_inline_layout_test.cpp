#include "../src/evo_inline_layout.h"
#include <cassert>
#include <cstring>
int main(){
 for(int h:{240,260,480,768,1080,1440})for(int offset:{-260,-100,0,70,90}){
  auto l=EvoInline::layout(h,offset);
  assert(l.meterTop<l.meterBottom&&l.meterBottom<l.graphTop&&l.graphTop<l.nameTop&&l.nameTop<l.controlsTop&&l.controlsTop<l.bottom);
  assert(l.bottom-l.controlsTop==97&&l.bottom==h);
  auto roundtrip=EvoInline::layout(h,EvoInline::offsetForGraph(h,l.graphTop));
  assert(std::abs(roundtrip.graphTop-l.graphTop)<=1);
 }
 for(int w:{48,100,130,171,240}){auto p=EvoInline::panelBounds(12,w);assert(p.x==13&&p.width==w-2&&p.x+p.width==12+w-1);}
 for(int w:{48,100,171,240})for(int c=1;c<=16;++c){
  auto b=EvoInline::bars(0,w,c);assert(b.x>=0&&b.width>0&&b.x+b.width<=w);
 }
 using F=EvoInline::EncoderFamily;
 assert(!std::strcmp(EvoInline::encoderStyle(F::Pan).family,"Red"));
 assert(!std::strcmp(EvoInline::encoderStyle(F::Path).family,"Blue"));
 assert(!std::strcmp(EvoInline::encoderStyle(F::EQ).family,"Yellow"));
 assert(!std::strcmp(EvoInline::encoderStyle(F::Filter).family,"Yellow2"));
 assert(!std::strcmp(EvoInline::encoderStyle(F::Dynamics).family,"Cyan"));
 assert(!std::strcmp(EvoInline::encoderStyle(F::Aux).family,"Green"));
}
