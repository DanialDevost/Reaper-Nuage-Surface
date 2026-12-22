#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/desktop_mixer_layout.h"
#include <cassert>
int main(){
 using namespace DesktopMixerLayout;
 auto l=make(1000,740,120,300,0,130);
 assert(l.first()==0 && l.end()==9 && l.rackHeight==300);
 auto r=make(1000,740,120,300,125,130);
 assert(r.first()==1 && r.end()==10 && r.x(1)==-5 && r.trackAt(0)==1);
 auto end=make(1000,740,120,300,9999999,130);
 assert(end.end()==130&&end.maxScroll()==14600&&end.trackAt(999)==129);
 auto empty=make(1000,740,120,300,1000,0);
 assert(empty.scroll==0&&empty.first()==0&&empty.end()==0&&empty.trackAt(0)==-1);
 auto small=make(500,300,10,9999,0,130);
 assert(small.channelWidth==minWidth&&small.rackHeight==2&&small.faderRailBottom()>small.faderRailTop());
 // Every supported strip width keeps the fader and multichannel lanes distinct.
 for(int w=minWidth;w<=maxWidth;++w)for(int count=1;count<=16;++count){
   auto g=strip(w,count);
   assert(g.rail-g.capW/2>=3);
   assert(g.rail+g.capW/2<g.wellX);
   assert(g.scaleX>=g.rail+12&&g.scaleW>=19);
   assert(g.wellX+g.wellW==w-5);
   assert(g.barsX>=g.wellX&&g.barsX+g.barsW<=g.wellX+g.wellW-3);
   assert(g.barsW>=count);
   if(g.meterScaleW)assert(count<=2&&g.barsX+g.barsW<=g.meterScaleX);
 }
 assert(l.faderRailTop()-12>=l.faderTop()+57);
 assert(l.faderRailBottom()+12<l.height-73);
 assert(fromRail(10,10,110)==1&&fromRail(110,10,110)==0);
 assert(toRail(.5,10,110)==60&&fromRail(60,10,110)==.5);
}
