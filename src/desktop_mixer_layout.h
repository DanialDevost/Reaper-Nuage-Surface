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
 int faderRailTop() const {return faderTop()+62;}
 int faderRailBottom() const {return std::max(faderRailTop()+1,height-76);}
};
inline Layout make(int w,int h,int cw,int rack,int offset,int count) {
 Layout l{std::max(0,w),std::max(0,h),std::clamp(cw,minWidth,maxWidth),0,0,std::clamp(count,0,1000000)};
 l.rackHeight=std::clamp(rack,0,std::max(0,l.height-top-splitter-minFader));
 l.scroll=std::clamp(offset,0,l.maxScroll());return l;
}
inline double fromRail(int y,int topY,int bottomY) {return std::clamp(double(bottomY-y)/std::max(1,bottomY-topY),0.,1.);}
inline int toRail(double v,int topY,int bottomY) {return bottomY-int(std::clamp(v,0.,1.)*std::max(1,bottomY-topY)+.5);}
}
