#pragma once
#include <string>

namespace CompactMonitorPaint {
// Quantized display data, not audio/automation state. A project/track identity
// change invalidates even an otherwise identical frame.
struct State {
 const void* project=nullptr;
 std::string guid,level="--";
 int knob=0;
 bool ready=false,dim=false,mute=false;
 bool operator==(const State& other)const{
  return project==other.project&&guid==other.guid&&level==other.level&&knob==other.knob&&
   ready==other.ready&&dim==other.dim&&mute==other.mute;
 }
};
struct Cache {
 State last;
 int width=0,height=0;
 bool rendered=false;
 bool needsRender(const State& state,int w,int h)const{
  return !rendered||width!=w||height!=h||!(state==last);
 }
 void markRendered(const State& state,int w,int h){last=state;width=w;height=h;rendered=true;}
 void reset(){rendered=false;width=height=0;last=State{};}
};
}
