#include "../src/compact_monitor_paint.h"
#include <iostream>
using namespace CompactMonitorPaint;
int main(){
 int project1=0,project2=0;
 State s;s.project=&project1;s.ready=true;s.guid="monitor-guid";s.level="-20.0 dB";s.knob=469;
 Cache c;
 if(!c.needsRender(s,202,128))return 1;
 c.markRendered(s,202,128);
 for(int i=0;i<1000;++i)if(c.needsRender(s,202,128))return 2;
 auto changed=s;changed.dim=true;if(!c.needsRender(changed,202,128))return 3;
 changed=s;changed.mute=true;if(!c.needsRender(changed,202,128))return 4;
 changed=s;changed.knob++;if(!c.needsRender(changed,202,128))return 5;
 changed=s;changed.level="-19.9 dB";if(!c.needsRender(changed,202,128))return 6;
 changed=s;changed.project=&project2;if(!c.needsRender(changed,202,128))return 7;
 changed=s;changed.guid="replacement";if(!c.needsRender(changed,202,128))return 8;
 changed=s;changed.ready=false;if(!c.needsRender(changed,202,128))return 9;
 if(!c.needsRender(s,203,128)||!c.needsRender(s,202,129))return 10;
 c.reset();if(!c.needsRender(s,202,128))return 11;
 std::cout<<"PASS: stable frame, Dim/Mute/level updates, project and track changes, resize and reset\n";
}
