#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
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
inline int meterGap(int width,int channels){
  return width>=channels*5?3:width>=channels*4?2:width>=channels*2?1:0;
}
inline Bars bars(int x,int width,int channels){
  channels=std::clamp(channels,1,16);
  const int maxW=std::min(std::max(1,width-2),std::max(channels,width-36));
  const int barW=std::min(maxW,channels*11+std::max(0,channels-1)*3);
  const int scaleW=std::min(28,std::max(0,width-barW-2));
  return {x+(width-barW-scaleW)/2+scaleW,barW};
}
// A dedicated inline scale. Reserve a small headroom zone above 0 dB,
// with extra resolution in the upper 20 dB as on the reference display.
inline constexpr int meterTicks[]={0,-5,-10,-15,-20,-30,-40,-50};
inline double meterDepth(double db){
  if(std::isnan(db))return 1.;
  if(db>=0.)return .04*(1.-std::clamp(db/3.,0.,1.));
  if(db>=-20.)return .04+(-db/20.)*.48;
  return .52+std::clamp((-db-20.)/30.,0.,1.)*.48;
}
inline int meterPitch(int h){return std::clamp(int(std::lround(h/110.)),2,5);}
inline int meterLevel(double db,int h){
  if(h<1)return 0;
  const int raw=int(std::lround(h*(1.-meterDepth(db)))),pitch=meterPitch(h);
  if(raw>=h)return h;
  return std::clamp(((raw+pitch/2)/pitch)*pitch,0,h);
}
// BGR-compatible opaque pixel. Segments stay aligned to the bottom when
// the live level changes; the exact same rows feed GDI and Direct2D.
inline std::uint32_t meterPixel(int row,int h,bool lit){
  const int pitch=meterPitch(h);
  if((h-1-row)%pitch==pitch-1)return 0xff10171bu;
  if(!lit)return 0xff101619u;
  const double depth=(row+.5)/std::max(1,h);
  if(depth<meterDepth(0.))return 0xffed6260u;
  if(depth<meterDepth(-5.))return 0xffdfc264u;
  return 0xff76ce83u;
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
