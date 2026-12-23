#include "../src/reavo_xynergi_layout.h"
#include <cstdlib>
#include <cmath>
using namespace ReaVoWideLayout;
static void check(bool b){if(!b)std::abort();}
int main(){
 check(graph.x==marquee.x&&graph.x+graph.w==path.x&&path.x+path.w==meter.x&&meter.x+meter.w==info.x&&info.x+info.w==marquee.x+marquee.w);
 check(graph.w+path.w+meter.w+info.w==779&&marquee.h==171);
 for(int i=0;i<8;++i){check(!overlap(encoder(i),marquee)&&!overlap(key(i),marquee));check(!overlap(bus(i),mainBus));}
 for(int i=0;i<7;++i){check(!overlap(mode(i),marquee));for(int j=i+1;j<7;++j)check(!overlap(mode(i),mode(j)));}
 
 for(int i=0;i<8;++i){check(inside(encoder(i))&&inside(key(i))&&inside(bus(i)));check(!overlap(encoder(i),key(i)));check(busSlot(i)==12+i);
 for(int j=i+1;j<8;++j){check(!overlap(encoder(i),encoder(j)));check(!overlap(bus(i),bus(j)));}}
 for(int i=0;i<7;++i){check(inside(mode(i)));check(!overlap(mode(i),previous));}
 for(auto wh:{Box{0,0,971,237},Box{0,0,1920,1080},Box{0,0,1366,768},Box{0,0,600,160}}){
 auto b=fit(wh.w,wh.h);check(b.x>=0&&b.y>=0&&b.x+b.w<=wh.w&&b.y+b.h<=wh.h);
 check(std::abs(double(b.w)/W-double(b.h)/H)<=1./H+1./W);
 check(logicalX(b.w,b.w)==W&&logicalY(b.h,b.h)==H);}
}
