#pragma once
#include <algorithm>
#include <cmath>
namespace EvoInline {
struct Layout { int meterTop, meterBottom, graphTop, nameTop, controlsTop, bottom; };
inline Layout layout(int height,int offset) {
  const auto y=[=](int v){return int(std::lround(v*height/768.));};
  const int split=std::clamp(410+offset,310,480);
  return {y(20),y(split-24),y(split),y(split+128),y(split+186),height};
}
struct Bars {int x,width;};
inline Bars bars(int x,int width,int channels){
  channels=std::clamp(channels,1,16);
  const int maxW=std::max(1,width-36);
  const int barW=std::min(maxW,channels*12+std::max(0,channels-1)*2);
  return {x+(width-barW)/2+std::min(10,std::max(0,(width-barW)/2)),barW};
}
}
