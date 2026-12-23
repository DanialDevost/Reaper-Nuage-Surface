#pragma once
#include <algorithm>
namespace ReaVoWideLayout {
constexpr int W=971,H=237;
struct Box{int x,y,w,h;};
constexpr Box mode(int i){return {8+i*94,5,90,28};}
constexpr Box previous{670,5,42,28},next{716,5,42,28},alt{762,5,62,28},page{828,5,135,28};
constexpr Box track{8,38,208,105},graph{224,38,378,105},meter{610,38,104,105},routing{722,38,241,105};
constexpr Box bus(int i){return {726+(i%4)*58,73+(i/4)*32,54,28};}
constexpr Box mainBus{849,41,110,28};
constexpr Box encoder(int i){return {8+i*120,148,115,62};}
constexpr Box key(int i){return {8+i*120,213,115,20};}
constexpr bool contains(Box r,int x,int y){return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;}
constexpr bool inside(Box r){return r.x>=0&&r.y>=0&&r.w>0&&r.h>0&&r.x+r.w<=W&&r.y+r.h<=H;}
constexpr bool overlap(Box a,Box b){return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;}
constexpr int busSlot(int i){return 12+i;}
inline Box fit(int w,int h){
 if(w<1||h<1)return {0,0,0,0};
 // Use integer dimensions with an aspect error of at most one pixel.
 const double s=std::min(double(w)/W,double(h)/H);
 const int fw=std::max(1,int(W*s)),fh=std::max(1,int(H*s));
 return {(w-fw)/2,(h-fh)/2,fw,fh};
}
inline int logicalX(int x,int width){return width>0?int(double(x)*W/width):-1;}
inline int logicalY(int y,int height){return height>0?int(double(y)*H/height):-1;}
}
