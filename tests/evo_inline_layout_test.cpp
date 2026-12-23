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
 for(int w:{48,100,136,171,240})for(int c=1;c<=16;++c){
  auto b=EvoInline::bars(5,w,c);
  assert(b.width>=c&&b.x>=5&&b.x+b.width<=5+w);
  // Meter group, not the combined meter and scale, is centred to the nearest pixel.
  assert(std::abs(2*(b.x-5)+b.width-w)<=1);
  const int gap=EvoInline::meterGap(b.width,c);
  assert(b.width-gap*(c-1)>=c);
 }
 for(int h:{50,145,440,800}){
  assert(EvoInline::meterLevel(-60,h)==0&&EvoInline::meterLevel(3,h)==h);
  int previous=0;
  for(int db=-60;db<=3;++db){
   const int level=EvoInline::meterLevel(db,h);
   assert(level>=previous&&level<=h);previous=level;
  }
  for(int y=0;y<h;++y){
   auto on=EvoInline::meterPixel(y,h,true),off=EvoInline::meterPixel(y,h,false);
   assert((on>>24)==255&&(off>>24)==255);
   if((h-1-y)%EvoInline::meterPitch(h)==EvoInline::meterPitch(h)-1)assert(on==off);
  }
 }
 assert(EvoInline::meterDepth(0.)<EvoInline::meterDepth(-5.));
 assert(EvoInline::meterDepth(-60.)==1.);
 for(int db=-60;db<=3;++db)assert(std::abs(EvoInline::meterDepth(db)-(1.-(db+60.)/63.))<1e-12);
 auto balance=EvoInline::nativePanPoints(3,0.,1.);assert(balance.count==1&&balance.x1==.5);
 auto stereo=EvoInline::nativePanPoints(5,0.,1.);assert(stereo.count==2&&stereo.x1==0.&&stereo.x2==1.);
 auto mono=EvoInline::nativePanPoints(5,.5,0.);assert(mono.count==2&&mono.x1==.75&&mono.x2==.75);
 auto dual=EvoInline::nativePanPoints(6,-.5,.5);assert(dual.count==2&&dual.x1==.25&&dual.x2==.75);
 using F=EvoInline::EncoderFamily;
 assert(!std::strcmp(EvoInline::encoderStyle(F::Pan).family,"Red"));
 assert(!std::strcmp(EvoInline::encoderStyle(F::Path).family,"Blue"));
 assert(!std::strcmp(EvoInline::encoderStyle(F::EQ).family,"Yellow"));
 assert(!std::strcmp(EvoInline::encoderStyle(F::Filter).family,"Yellow2"));
 assert(!std::strcmp(EvoInline::encoderStyle(F::Dynamics).family,"Cyan"));
 assert(!std::strcmp(EvoInline::encoderStyle(F::Aux).family,"Green"));
}
