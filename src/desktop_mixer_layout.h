#pragma once
#include <algorithm>
#include <vector>
namespace DesktopMixerLayout {
constexpr int toolbar=36,overviewHeight=24,bridgeHeight=106,eqHeight=70;
constexpr int minWidth=90,maxWidth=196,minFader=218,splitter=6,gap=5;
constexpr int rackHeader=24,rackRow=26;
enum Zone : unsigned {Overview=1,Bridge=2,EQ=4,Racks=8,Selector=16,Control=32};
constexpr unsigned allZones=Overview|Bridge|EQ|Racks|Selector|Control;
struct Layout {
 int width=0,height=0,channelWidth=126,rackHeight=0,scroll=0,tracks=0;
 int centerX=0,centerWidth=0,selectorWidth=0,controlWidth=0;
 int overviewY=toolbar,overviewH=0,bridgeY=toolbar,bridgeH=0,eqY=toolbar,eqH=0,rackY=toolbar;
 int right() const{return centerX+centerWidth;}
 int controlX() const{return width-controlWidth;}
 int rackBottom() const{return rackY+rackHeight;}
 int faderTop() const{return rackBottom()+(rackHeight?splitter:gap);}
 int contentWidth() const{return tracks*channelWidth;}
 int maxScroll() const{return std::max(0,contentWidth()-centerWidth);}
 int first() const{return std::min(tracks,scroll/channelWidth);}
 int end() const{return std::min(tracks,(scroll+centerWidth+channelWidth-1)/channelWidth);}
 int x(int i) const{return centerX+i*channelWidth-scroll;}
 int trackAt(int x) const{if(x<centerX||x>=right())return -1;int i=(scroll+x-centerX)/channelWidth;return i<tracks?i:-1;}
 int faderRailTop() const{return faderTop()+74;}
 int faderRailBottom() const{return std::max(faderRailTop()+1,height-93);}
};
struct Strip {
 int width,rail,scaleX,scaleW,wellX,wellW,barsX,barsW,meterScaleX,meterScaleW,capW;
};
inline Strip strip(int w,int channels) {
 w=std::clamp(w,minWidth,maxWidth);
 const int rail=std::clamp(w/6,15,25),capW=std::clamp(w/5,18,25);
 const int scaleX=rail+12,wellX=std::max(scaleX+19,w*43/100),wellW=w-wellX-5;
 const int meterScaleW=(channels<=2&&wellW>=47)?17:0;
 const int barsX=wellX+3,barsW=std::max(1,wellW-6-meterScaleW);
 return {w,rail,scaleX,wellX-scaleX,wellX,wellW,barsX,barsW,wellX+wellW-meterScaleW-1,meterScaleW,capW};
}
inline Layout make(int w,int h,int cw,int rack,int offset,int count,unsigned zones=allZones) {
 Layout l;l.width=std::max(0,w);l.height=std::max(0,h);
 l.channelWidth=std::clamp(cw,minWidth,maxWidth);l.tracks=std::clamp(count,0,1000000);
 // Panels are fixed while the console scrolls beneath its section frames.
 // At small sizes keep at least two narrow strips accessible.
 int sideBudget=std::max(0,l.width-2*minWidth-2*gap);
 l.controlWidth=(zones&Control)&&sideBudget>=245?std::min(292,sideBudget):0;
 sideBudget-=l.controlWidth;
 l.selectorWidth=(zones&Selector)&&sideBudget>=140?std::min(190,sideBudget):0;
 l.centerX=l.selectorWidth?l.selectorWidth+gap:0;
 l.centerWidth=std::max(0,l.width-l.centerX-l.controlWidth-(l.controlWidth?gap:0));
 l.overviewH=(zones&Overview)?overviewHeight:0;
 int y=toolbar;
 l.overviewY=y;y+=l.overviewH+(l.overviewH?gap:0);
 int available=std::max(0,l.height-y-minFader-splitter-2*gap);
 int reserve=(zones&Racks)?std::min(available,3*rackHeader):0;
 int graphs=std::max(0,available-reserve);
 if((zones&Bridge)&&(zones&EQ)){
   l.bridgeH=std::min(bridgeHeight,graphs*3/5);
   l.eqH=std::min(eqHeight,graphs-l.bridgeH);
 }else if(zones&Bridge)l.bridgeH=std::min(bridgeHeight,graphs);
 else if(zones&EQ)l.eqH=std::min(eqHeight,graphs);
 if(l.bridgeH<34)l.bridgeH=0;
 if(l.eqH<26)l.eqH=0;
 l.bridgeY=y;y+=l.bridgeH+(l.bridgeH?gap:0);
 l.eqY=y;y+=l.eqH+(l.eqH?gap:0);
 l.rackY=y;
 l.rackHeight=(zones&Racks)?std::clamp(rack,0,std::max(0,l.height-y-splitter-minFader)):0;
 l.scroll=std::clamp(offset,0,l.maxScroll());return l;
}
inline int rackViewport(int preferred,int content){return std::min(std::max(0,preferred),std::max(rackHeader,content+4));}
struct RackSection {int rack,y,headerH,rows;int bottom()const{return y+headerH+rows*rackRow;}};
inline std::vector<RackSection> rackSections(const int* rowCounts,int count,unsigned visible,unsigned expanded){
 std::vector<RackSection> out;int y=0;
 for(int r=0;r<count&&r<32;++r)if(visible&(1u<<r)){
  int n=(expanded&(1u<<r))?std::max(0,rowCounts[r]):0;
  out.push_back({r,y,rackHeader,n});y=out.back().bottom();
 }
 return out;
}
inline double fromRail(int y,int topY,int bottomY) {return std::clamp(double(bottomY-y)/std::max(1,bottomY-topY),0.,1.);}
inline int toRail(double v,int topY,int bottomY) {return bottomY-int(std::clamp(v,0.,1.)*std::max(1,bottomY-topY)+.5);}
}

