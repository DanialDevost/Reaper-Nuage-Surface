#pragma once
#include <algorithm>
#include <cmath>
namespace EvoInline {
// The EVO strip graphics contain four 130x97 encoder cells and 37px knobs.
// Anchor the native-height cell to the bottom. The tile stretches in X
// only; the knob and divider-independent height remain native.
inline constexpr int encoderW=130,encoderH=97,knobSize=37;
struct Layout { int meterTop, meterBottom, graphTop, nameTop, controlsTop, bottom; };
inline int scaled(int v,int h){return int(std::lround(v*h/768.));}
inline int defaultGraphTop(int h){return h-encoderH-scaled(58+128,h);}
inline Layout layout(int height,int offset) {
  const int h=std::max(160,height),control=h-encoderH;
  const int name=control-std::max(18,scaled(58,h)),meterTop=std::max(4,scaled(20,h));
  const int gap=std::max(8,scaled(24,h)),minGraph=meterTop+gap+12;
  const int maxGraph=std::max(minGraph,name-std::max(18,scaled(58,h)));
  const int graph=std::clamp(defaultGraphTop(h)+scaled(std::clamp(offset,-100,70),h),minGraph,maxGraph);
  return {meterTop,graph-gap,graph,name,control,h};
}
inline int offsetForGraph(int height,int graphTop){
  if(height<1)return 0;
  return std::clamp(int(std::lround((graphTop-defaultGraphTop(height))*768./height)),-100,70);
}
struct PanelBounds {int x,width;};
inline PanelBounds panelBounds(int x,int width){return {x+1,std::max(0,width-2)};}
struct Bars {int x,width;};
inline Bars bars(int x,int width,int channels){
  channels=std::clamp(channels,1,16);
  const int maxW=std::max(1,width-36);
  const int barW=std::min(maxW,channels*12+std::max(0,channels-1)*2);
  return {x+(width-barW)/2+std::min(10,std::max(0,(width-barW)/2)),barW};
}
// Corresponding parameter families from the original ILP2Layouts.xml.
// REAPER-only modules and insert navigation use cyan by association.
enum class EncoderFamily{Pan,Path,EQ,Filter,Dynamics,Aux,Other};
struct EncoderStyle{const char* family;int r,g,b;};
inline constexpr EncoderStyle encoderStyle(EncoderFamily f){
  switch(f){
    case EncoderFamily::Pan:return {"Red",208,163,163};
    case EncoderFamily::Path:return {"Blue",69,199,244};
    case EncoderFamily::EQ:return {"Yellow",233,244,62};
    case EncoderFamily::Filter:return {"Yellow2",238,203,132};
    case EncoderFamily::Dynamics:return {"Cyan",0,255,255};
    case EncoderFamily::Aux:return {"Green",120,213,115};
    default:return {"Cyan",0,255,255};
  }
}
}
