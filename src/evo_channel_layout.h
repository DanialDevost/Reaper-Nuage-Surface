#pragma once
#include <algorithm>
#include <array>
#include <cmath>
namespace EvoChannel {
struct Rect{int x,y,w,h;};
enum Section {Meter,Dynamics,Path,EQ,Inserts,Aux,Pan,Count};
struct Layout {std::array<Rect,Count> sections{};int titleH=0,controlsTop=0,modeTop=0;};
// Width proportions reserve the extra insert list without distorting either plot.
// One shared horizontal signal-path overview; individual instruments are fitted
// inside the column, not stretched to the whole monitor.
inline Layout layout(int width,int height,int controlsTop){
 Layout out;out.controlsTop=std::clamp(controlsTop,0,height);
 out.titleH=std::min(48,out.controlsTop/5);
 out.modeTop=std::max(out.titleH,out.controlsTop-28);
 const int gap=std::clamp(width/170,2,8),pad=gap;
 constexpr std::array<int,Count> weights{104,292,100,251,180,238,185};
 constexpr int total=1350;
 const int available=std::max(0,width-2*pad-gap*(Count-1));
 int sum=0;
 const int y=out.titleH+gap,h=std::max(0,out.modeTop-y-gap);
 for(int i=0;i<Count;++i){
  const int left=available*sum/total;sum+=weights[i];
  const int right=available*sum/total;
  out.sections[i]={pad+i*gap+left,y,right-left,h};
 }
 return out;
}
inline Rect fit(Rect r,int nw,int nh){
 if(r.w<=0||r.h<=0||nw<=0||nh<=0)return {r.x,r.y,0,0};
 const double k=std::min(double(r.w)/nw,double(r.h)/nh);
 const int w=std::min(r.w,std::max(1,int(std::lround(nw*k)))),h=std::min(r.h,std::max(1,int(std::lround(nh*k))));
 return {r.x+(r.w-w)/2,r.y+(r.h-h)/2,w,h};
}
inline Rect sub(Rect p,int nw,int nh,int x,int y,int w,int h){
 const int l=p.x+x*p.w/nw,t=p.y+y*p.h/nh;
 return {l,t,p.x+(x+w)*p.w/nw-l,p.y+(y+h)*p.h/nh-t};
}
}
