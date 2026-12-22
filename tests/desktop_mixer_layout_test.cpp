#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/desktop_mixer_layout.h"
#include <cassert>
int main(){
 using namespace DesktopMixerLayout;
 auto l=make(1920,1000,120,260,0,130);
 assert(l.selectorWidth==190&&l.controlWidth==292);
 assert(l.first()==0&&l.end()==(l.centerWidth+119)/120&&l.rackHeight==260);
 assert(l.overviewH>0&&l.bridgeH>0&&l.eqH>0);
 auto r=make(1920,1000,120,260,125,130);
 assert(r.first()==1&&r.x(1)==r.centerX-5&&r.trackAt(r.centerX)==1);
 assert(r.trackAt(r.centerX-1)==-1&&r.trackAt(r.right())==-1);
 auto end=make(1920,1000,120,260,9999999,130);
 assert(end.end()==130&&end.maxScroll()==15600-end.centerWidth&&end.trackAt(end.right()-1)==129);
 auto empty=make(1000,740,120,300,1000,0);
 assert(empty.scroll==0&&empty.first()==0&&empty.end()==0&&empty.trackAt(empty.centerX)==-1);
 auto bare=make(1000,740,120,300,0,130,0);
 assert(bare.centerX==0&&bare.centerWidth==1000&&bare.rackHeight==0&&bare.bridgeH==0&&bare.eqH==0&&bare.overviewH==0);
 // Test every zone combination across typical and compact windows.
 for(unsigned z=0;z<=allZones;++z)for(int w:{720,900,1150,1920,2560})for(int h:{400,600,768,1032,1440}){
   auto a=make(w,h,126,280,999999,130,z);
   assert(a.centerWidth>=0&&a.centerX>=a.selectorWidth&&a.right()<=a.controlX());
   assert(a.scroll<=a.maxScroll()&&a.first()<=a.end()&&a.end()<=a.tracks);
   assert(a.overviewY+a.overviewH<=a.bridgeY);
   assert(a.bridgeY+a.bridgeH<=a.eqY);
   assert(a.eqY+a.eqH<=a.rackY);
   assert(a.rackBottom()<=a.faderTop());
   assert(a.height-a.faderTop()>=minFader);
   assert(a.faderRailBottom()>a.faderRailTop());
   if(!(z&Selector))assert(a.selectorWidth==0);
   if(!(z&Control))assert(a.controlWidth==0);
   if(!(z&Overview))assert(a.overviewH==0);
   if(!(z&Bridge))assert(a.bridgeH==0);
   if(!(z&EQ))assert(a.eqH==0);
   if(!(z&Racks))assert(a.rackHeight==0);
 }
 int counts[]={2,6,8,16,18,16,12,7,4};
 auto closed=rackSections(counts,9,511,0);
 assert(closed.size()==9&&closed.back().bottom()==9*rackHeader);
 auto expanded=rackSections(counts,9,511,(1u<<0)|(1u<<2));
 assert(expanded[0].rows==2&&expanded[1].y==rackHeader+2*rackRow&&expanded[2].rows==8);
 assert(expanded.back().bottom()==9*rackHeader+10*rackRow);
 auto hidden=rackSections(counts,9,1u<<3,511);
 assert(hidden.size()==1&&hidden[0].rack==3&&hidden[0].y==0&&hidden[0].rows==16);
 assert(rackSections(counts,9,0,511).empty());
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
 assert(rackViewport(480,9*rackHeader)==9*rackHeader+4);
 assert(rackViewport(260,1000)==260);
 assert(l.faderRailTop()-15>=l.faderTop()+57);
 assert(l.faderRailBottom()+15<l.height-73);
 assert(fromRail(10,10,110)==1&&fromRail(110,10,110)==0);
 assert(toRail(.5,10,110)==60&&fromRail(60,10,110)==.5);
}

