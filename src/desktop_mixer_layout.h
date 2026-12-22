#pragma once
#include <algorithm>
namespace DesktopMixerLayout {
constexpr int toolbar=34, rackBar=30, overview=18, top=toolbar+rackBar+overview;
constexpr int minWidth=90,maxWidth=196,minFader=210,splitter=6;
struct Layout {
 int width,height,channelWidth,rackHeight,scroll,tracks;
 int rackBottom() const {return top+rackHeight;}
 int faderTop() const {return rackBottom()+splitter;}
 int contentWidth() const {return tracks*channelWidth;}
 int maxScroll() const {return std::max(0,contentWidth()-width);}
 int first() const {return std::min(tracks,scroll/channelWidth);}
 int end() const {return std::min(tracks,(scroll+width+channelWidth-1)/channelWidth);}
 int x(int i) const {return i*channelWidth-scroll;}
 int trackAt(int x) const {if(x<0||x>=width)return -1;int i=(scroll+x)/channelWidth;return i<tracks?i:-1;}
 int faderRailTop() const {return faderTop()+74;}
 int faderRailBottom() const {return std::max(faderRailTop()+1,height-88);}
};
// Shared skin geometry for the static layer, dynamic meter bars and input hits.
struct Strip {
 int width,rail,scaleX,scaleW,wellX,wellW,barsX,barsW,meterScaleX,meterScaleW,capW;
};
inline Strip strip(int w,int channels) {
 w=std::clamp(w,minWidth,maxWidth);
 const int rail=std::clamp(w/6,15,25),capW=std::clamp(w/5,18,25);
 const int scaleX=rail+12,wellX=std::max(scaleX+19,w*43/100),wellW=w-wellX-5;
 // Prioritize individual lanes at narrow widths and for surround formats.
 const int meterScaleW=(channels<=2&&wellW>=47)?17:0;
 const int barsX=wellX+3,barsW=std::max(1,wellW-6-meterScaleW);
 return {w,rail,scaleX,wellX-scaleX,wellX,wellW,barsX,barsW,wellX+wellW-meterScaleW-1,meterScaleW,capW};
}
inline Layout make(int w,int h,int cw,int rack,int offset,int count) {
 Layout l{std::max(0,w),std::max(0,h),std::clamp(cw,minWidth,maxWidth),0,0,std::clamp(count,0,1000000)};
 l.rackHeight=std::clamp(rack,0,std::max(0,l.height-top-splitter-minFader));
 l.scroll=std::clamp(offset,0,l.maxScroll());return l;
}
inline double fromRail(int y,int topY,int bottomY) {return std::clamp(double(bottomY-y)/std::max(1,bottomY-topY),0.,1.);}
inline int toRail(double v,int topY,int bottomY) {return bottomY-int(std::clamp(v,0.,1.)*std::max(1,bottomY-topY)+.5);}
}
