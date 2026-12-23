#pragma once
#include <algorithm>
namespace ReaVoWideLayout {
constexpr int W=971,H=237;
struct Box{int x,y,w,h;};
constexpr Box marquee{96,33,779,171};
constexpr Box graph{96,33,137,171},path{233,33,291,171},meter{524,33,140,171},info{664,33,211,171};
constexpr Box track{path.x+146,path.y+7,132,26};
constexpr Box fader{path.x+5,path.y+6,44,158};
constexpr Box routing{path.x+193,path.y+43,48,120};
constexpr Box mainBus{routing.x+2,routing.y+98,44,20};
constexpr Box bus(int i){return {routing.x+2+(i%2)*22,routing.y+2+(i/2)*24,22,23};}
constexpr Box state(int i){return {path.x+146,path.y+44+i*19,39,19};}
constexpr Box mode(int i){return i<6?Box{96+i*130,0,130,33}:Box{96,204,130,33};}
constexpr Box previous{226,204,130,33},next{356,204,130,33},alt{486,204,130,33},page{616,204,130,33},reload{746,204,129,33};
constexpr Box encoder(int i){return {i<4?3:878,3+(i%4)*59,90,40};}
constexpr Box key(int i){auto b=encoder(i);return {b.x,b.y+40,b.w,15};}
constexpr bool contains(Box r,int x,int y){return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h;}
constexpr bool inside(Box r){return r.x>=0&&r.y>=0&&r.w>0&&r.h>0&&r.x+r.w<=W&&r.y+r.h<=H;}
constexpr bool overlap(Box a,Box b){return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;}
constexpr int busSlot(int i){return 12+i;}
inline Box fit(int w,int h){
 if(w<1||h<1)return {0,0,0,0};
 const double s=std::min(double(w)/W,double(h)/H);
 const int fw=std::max(1,int(W*s)),fh=std::max(1,int(H*s));
 return {(w-fw)/2,(h-fh)/2,fw,fh};
}
inline int logicalX(int x,int width){return width>0?int(double(x)*W/width):-1;}
inline int logicalY(int y,int height){return height>0?int(double(y)*H/height):-1;}
}
