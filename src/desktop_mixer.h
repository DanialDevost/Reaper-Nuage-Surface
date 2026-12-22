#pragma once
#include "desktop_mixer_layout.h"
// Desktop mixer view, intentionally independent of g_bank, g_openRack and
// hardware focus state. All host access is on the REAPER UI thread.
namespace DesktopMixer {
using DesktopMixerLayout::Layout;
static HWND window=nullptr;
static NuageGPU::Renderer renderer;
static ReaProject* project=nullptr;
static constexpr unsigned timerId=1;
static constexpr int rowH=26;
static constexpr int ButtonHeight=22;
static int scroll=0,columnWidth=126,rackHeight=260,rack=RackInserts,rackScroll=0;
static bool dirty=true,graphicsReady=false;
static ULONGLONG lastScan=0,lastScene=0;
static unsigned long long paletteRevision=~0ULL;
static std::string anchor;
static double (*uiVolume)(MediaTrack*,double,bool,bool,int)=nullptr;
static int (*uiRecArm)(MediaTrack*,int,int)=nullptr;
static int (*uiMonitor)(MediaTrack*,int,int)=nullptr;
struct Channel {MediaTrack* tr;std::string guid;int number;};
static std::vector<Channel> channels;
struct Peer {Channel channel;double start;int flags;};
enum Op {NoOp,Select,Volume,Pan,PanRight,Surround,Mode,Mute,Solo,Arm,Monitor,FXChain,
 RackTab,RackToggle,RackEdit,RackPower,WidthMinus,WidthPlus,ToggleQ,ControlRoom,Splitter,Overview};
struct Hit {RECT rect;Op op;int channel,slot;};
static std::vector<Hit> hits;
static Layout layout{};
static std::vector<Peer> dragPeers;
static enum Drag {NotDragging,FaderDrag,SplitDrag,OverviewDrag} drag=NotDragging;
static int dragOffset=0,dragStartY=0,dragStartRack=0;
static double dragBase=1.,dragValue=1.;
static bool dragAbsolute=false,dragLinked=false,dragMoved=false;
static Channel dragChannel{};
static ReaProject* dragProject=nullptr;
static COLORREF base,ink,edge,face,accent;
static constexpr COLORREF dark=RGB(18,22,26),soft=RGB(138,151,161),active=RGB(60,145,144);

static bool valid(const Channel& c,ReaProject* p){
 return p&&p==wheelProject()&&c.tr&&!c.guid.empty()&&apiValidatePtr2&&
   apiValidatePtr2(p,c.tr,"MediaTrack*")&&focusGuid(c.tr)==c.guid&&!isControlRoomTrack(c.tr);
}
static bool visible(){return window&&IsWindowVisible(window)&&!IsIconic(window);}
static void invalidate(){dirty=true;if(window)InvalidateRect(window,nullptr,FALSE);}
static void refreshLayout(){
 RECT r{};GetClientRect(window,&r);
 layout=DesktopMixerLayout::make(r.right,r.bottom,columnWidth,rackHeight,scroll,(int)channels.size());
 scroll=layout.scroll;
 SCROLLINFO si{};si.cbSize=sizeof(si);si.fMask=SIF_RANGE|SIF_PAGE|SIF_POS;
 si.nMin=0;si.nMax=std::max(0,layout.contentWidth()-1);si.nPage=layout.width;si.nPos=scroll;
 SetScrollInfo(window,SB_HORZ,&si,TRUE);
}
static void scrollTo(int n){scroll=n;refreshLayout();invalidate();}
static void scan(bool force=false){
 auto* p=wheelProject();const auto now=GetTickCount64();
 if(!force&&p==project&&now-lastScan<250)return;
 lastScan=now;
 std::vector<Channel> list;
 if(p&&apiGetTrack&&apiCountTracks&&apiValidatePtr2){
   const int n=apiCountTracks(p);list.reserve(n);
   for(int i=0;i<n;++i){
     auto* t=apiGetTrack(p,i);
     if(!t||isControlRoomTrack(t)||!channelNativeVisible(t))continue;
     auto id=focusGuid(t);if(!id.empty())list.push_back({t,std::move(id),i+1});
   }
 }
 bool changed=p!=project||list.size()!=channels.size();
 if(!changed)for(size_t i=0;i<list.size();++i)
   if(list[i].guid!=channels[i].guid||list[i].tr!=channels[i].tr||list[i].number!=channels[i].number){changed=true;break;}
 if(p!=project){anchor.clear();scroll=0;}
 project=p;
 if(changed){channels.swap(list);refreshLayout();dirty=true;}
}
static double norm(double v){
 if(!std::isfinite(v)||v<=0.)return 0.;
 const double db=20.*std::log10(v);
 return std::clamp(apiDB2Slider?apiDB2Slider(db)/1000.:(db+60.)/72.,0.,1.);
}
static double gain(double n){
 if(n<=0.)return 0.;
 const double db=apiSlider2DB?apiSlider2DB(std::clamp(n,0.,1.)*1000.):72.*n-60.;
 return std::isfinite(db)?std::pow(10.,db/20.):0.;
}
static std::string dbLabel(double v){
 if(!std::isfinite(v)||v<=0.)return "-inf";
 char buf[32]{};std::snprintf(buf,sizeof(buf),"%+.1f",20.*std::log10(v));return buf;
}
static void setDragVolume(double next,bool done){
 if(!valid(dragChannel,dragProject)||!uiVolume)return;
 if(!done)dragValue=next;
 uiVolume(dragChannel.tr,next,false,done,dragLinked?3:0);
 for(auto& peer:dragPeers)if(valid(peer.channel,dragProject)){
   double v=dragAbsolute?next:(next<=0.?0.:peer.start*next/std::max(dragBase,0.0000316228));
   uiVolume(peer.channel.tr,std::clamp(v,0.,gain(1.)),false,done,peer.flags);
 }
 redrawNuageRacks();
}
static void endDrag(){
 if(drag==FaderDrag&&dragMoved)setDragVolume(dragValue,true);
 drag=NotDragging;dragChannel={};dragProject=nullptr;dragPeers.clear();dragMoved=false;
 if(window&&GetCapture()==window)ReleaseCapture();
}
static void hit(Op op,int idx,int slot,int x,int y,int w,int h){
 RECT rc{(LONG)std::max(0,x),(LONG)std::max(0,y),(LONG)std::min(layout.width,x+w),(LONG)std::min(layout.height,y+h)};
 if(rc.right>rc.left&&rc.bottom>rc.top)hits.push_back({rc,op,idx,slot});
}
static Hit hitAt(int x,int y){
 POINT pt{(LONG)x,(LONG)y};for(auto it=hits.rbegin();it!=hits.rend();++it)if(PtInRect(&it->rect,pt))return *it;
 return {{},NoOp,-1,-1};
}
static void box(int x,int y,int w,int h,COLORREF c){
 if(w<1||h<1)return;renderer.addFill(x,y,w,h,c);
}
static void label(const std::string& s,int x,int y,int w,int h,int size=11,COLORREF c=RGB(0,0,0),bool bold=false,int align=0){
 if(w<1||h<1)return;renderer.addText(s,x,y,w,h,size,c?c:ink,align,bold);
}
static void button(const std::string& text,Op op,int idx,int slot,int x,int y,int w,int h,bool on=false,COLORREF lit=active){
 if(w<2||h<2)return;
 const COLORREF color=on?lit:face;
 box(x,y,w,h,edge);box(x+1,y+1,w-2,h-2,color);
 box(x+1,y+1,w-2,1,mixColor(color,RGB(255,255,255),.18));
 label(text,x+3,y+1,w-6,h-2,11,on?RGB(242,248,248):ink,true,1);
 if(op!=NoOp)hit(op,idx,slot,x,y,w,h);
}
static std::string fxName(MediaTrack* t,int fx){return fx>=0?insertName(t,fx):"Not installed";}
static void rackRow(int i,int slot,int x,int y,int w,const std::string& title,const std::string& value,bool enabled,bool canPower){
 box(x,y,w,rowH-2,dark);
 box(x+1,y+1,w-2,rowH-4,face);
 if(canPower)button(enabled?"I":"O",RackPower,i,slot,x+2,y+2,18,rowH-6,enabled);
 else box(x+3,y+5,3,rowH-12,enabled?accent:edge);
 int left=canPower?23:11;
 label(title,x+left,y+1,w-left-3,12,10,soft);
 label(value,x+left,y+12,w-left-3,12,11,ink,true);
 hit(RackEdit,i,slot,x+left,y,w-left,rowH-2);
}
static int rows(){
 if(rack==RackRouting)return 9;
 return rack>=0&&rack<RackCount?rackSlots(rack):0;
}
static void drawRack(const Channel& c,int i,int x,int w){
 if(rack<0||layout.rackHeight<=0)return;
 auto* t=c.tr;
 const int first=rackScroll/rowH,last=std::min(rows(),(rackScroll+layout.rackHeight+rowH-1)/rowH);
 for(int slot=first;slot<last;++slot){
   int y=DesktopMixerLayout::top+slot*rowH-rackScroll;
   // Only draw full slots so rows never overlap the toolbar or fader section.
   if(y<DesktopMixerLayout::top||y+rowH>layout.rackBottom())continue;
   std::string a,b;bool enabled=false,power=false;
   if(rack==RackInserts){
     const int fx=insertFX(t,slot);a="Insert "+std::to_string(slot+1);b=fx>=0?fxName(t,fx):"Add FX";
     enabled=fx>=0&&apiFXGetEnabled&&apiFXGetEnabled(t,fx);power=fx>=0;
   }else if(rack==RackRouting||rack==RackSends||rack==RackCues){
     if(rack==RackRouting&&slot==0){a="Input";b=nuageInputRoute(t);}
     else {
       int logical=logicalRouteSlot(rack,slot),send=nuageRouteSend(t,logical);
       a=(rack==RackRouting?"Output ":rack==RackSends?"Send ":"Cue ")+std::to_string(rack==RackRouting?slot:slot+1);
       b=nuageOutputRoute(t,logical);power=auxSendValid(t,send);
       enabled=power&&auxValue(t,send,"B_MUTE",0)<.5;
       if(power&&rack!=RackRouting)a+="  "+auxLevelText(t,send);
     }
   }else if(rack==RackPre){
     int fx=channelPreFX(t);Param p=preRead(t,fx,slot);a=p.title;b=p.value;enabled=preActive(t,fx,slot);
   }else if(rack==RackEQ){
     int fx=channelEQFX(t);a=nuageEQShort[slot];b=nuageEQRead(t,fx,slot,false).value+" / "+nuageEQRead(t,fx,slot,true).value;
     enabled=nuageEQBandOn(t,fx,slot);power=fx>=0;
   }else if(rack==RackStrip){
     if(slot==2){int fx=channelEQFX(t);a="Equalizer";b=fxName(t,fx);enabled=fx>=0;power=false;}
     else{
       // rack slot EQ is separate from the five native dynamics roles.
       int role=slot<2?slot:slot-1,fx=stripModuleFX(t,role);
       a=stripSpecs[role].title;b=fx>=0?fxName(t,fx):"Not installed";
       enabled=fx>=0&&stripOn(t,fx,role);power=fx>=0;
     }
   }else if(rack==RackVCA){
     int group=vcaGroup(t);a=slot==0?"VCA group":vcaLabels[slot-1];b=slot==0?vcaGroupName(group):group? (vcaOn(t,slot-1,group)?"On":"Off"):"--";
     enabled=slot==0?group>0:vcaOn(t,slot-1,group);power=slot>0&&group>0;
   }
   rackRow(i,slot,x+4,y,w-8,a,b,enabled,power);
 }
}
static void refreshScene(){
 renderer.clearCurves();hits.clear();refreshLayout();
 base=themeColor("col_mixerbg",RGB(40,47,54));ink=themeColor("col_mixertext",RGB(222,229,232));
 edge=mixColor(base,dark,.55);face=mixColor(base,RGB(105,118,126),.18);accent=RGB(90,187,181);
 box(0,0,layout.width,layout.height,base);
 box(0,0,layout.width,DesktopMixerLayout::top,dark);
 label("ReaNuage  /  Desktop Mixer",10,3,260,28,15,ink,true);
 int bx=std::max(260,layout.width-308);
 button("Q-Link",ToggleQ,-1,0,bx,6,64,ButtonHeight,g_qLink&&!g_qSus);
 button("Control Room",ControlRoom,-1,0,bx+70,6,102,ButtonHeight,CRPanel::open());
 button("-",WidthMinus,-1,0,bx+178,6,50,ButtonHeight);
 button("+",WidthPlus,-1,0,bx+234,6,50,ButtonHeight);
 int tabW=std::max(48,std::min(100,(layout.width-10)/RackCount));
 for(int j=0;j<RackCount;++j)button(g_rackNames[j],RackTab,-1,j,5+j*tabW,DesktopMixerLayout::toolbar+3,tabW-4,24,rack==j);
 const int oy=DesktopMixerLayout::toolbar+DesktopMixerLayout::rackBar;
 box(0,oy,layout.width,DesktopMixerLayout::overview,edge);
 if(layout.contentWidth()>0){
   const int left=layout.scroll*double(layout.width)/layout.contentWidth();
   const int right=std::min(layout.width,int((layout.scroll+layout.width)*double(layout.width)/layout.contentWidth()));
   box(left,oy+3,std::max(2,right-left),DesktopMixerLayout::overview-6,active);
 }
 hit(Overview,-1,0,0,oy,layout.width,DesktopMixerLayout::overview);
 for(int i=layout.first();i<layout.end();++i){
   Channel& c=channels[i];if(!valid(c,project))continue;auto* t=c.tr;
   const int x=layout.x(i),w=layout.channelWidth,fy=layout.faderTop(),h=layout.height;
   bool selected=apiGetVal(t,"I_SELECTED")>.5;
   COLORREF panel=selected?mixColor(base,accent,.12):base;
   box(x,DesktopMixerLayout::top,w-1,layout.rackHeight,panel);
   box(x,fy,w-1,h-fy,panel);hit(Select,i,0,x,fy,w-1,h-fy);
   box(x+w-1,DesktopMixerLayout::top,1,h-DesktopMixerLayout::top,dark);
   drawRack(c,i,x,w);
   int half=(w-12)/2;
   button("M",Mute,i,0,x+4,fy+3,half,22,apiGetVal(t,"B_MUTE")>.5,RGB(155,85,61));
   button("S",Solo,i,0,x+6+half,fy+3,half,22,apiGetVal(t,"I_SOLO")>.5,RGB(146,123,42));
   int panfx=surroundPanFX(t);
   if(panfx>=0){
     box(x+5,fy+30,w-10,26,dark);
     box(x+w/2,fy+32,1,22,edge);box(x+7,fy+43,w-14,1,edge);
     if(apiFXNormalized&&apiFXNumParams&&apiFXNumParams(t,panfx)>4){
       const int px=x+8+(int)(clamp01(apiFXNormalized(t,panfx,3))*(w-16));
       const int py=fy+33+(int)((1.-clamp01(apiFXNormalized(t,panfx,4)))*19);
       box(px-2,py-2,5,5,accent);
     }
     label("SUR",x+8,fy+30,25,12,9,soft,true);
     hit(Surround,i,0,x+5,fy+30,w-10,26);
   }else{
     auto s=nativePanState(t);
     int pW=s.mode==6?(w-12)/2:w-10;
     button(s.mode==6?"L":"Pan",Pan,i,0,x+5,fy+30,pW,24);
     box(x+7+(int)((s.first+1.)*.5*std::max(0,pW-5)),fy+49,3,3,accent);
     if(s.mode==6){button("R",PanRight,i,0,x+7+pW,fy+30,pW,24);
       box(x+9+pW+(int)((s.second+1.)*.5*std::max(0,pW-5)),fy+49,3,3,accent);}

     else if(s.mode==5||s.mode==0){ // width accessible via native track panner editor
       label("Stereo",x+8,fy+51,w-16,10,9,soft,false,1);
     }
   }
   const int rt=layout.faderRailTop(),rb=layout.faderRailBottom(),rail=x+20;
   box(x+7,rt,w-14,rb-rt+1,dark);box(rail-2,rt,4,rb-rt+1,edge);
   for(int db:{12,6,0,-6,-12,-24,-48}){
     int y=DesktopMixerLayout::toRail(norm(std::pow(10.,db/20.)),rt,rb);
     box(rail+6,y,5,1,soft);label(std::to_string(db),rail+13,y-7,24,14,9,soft);
   }
   if(selected){box(x+5,rt-2,w-10,1,accent);box(x+5,rb+2,w-10,1,accent);}
   hit(Volume,i,0,x+4,rt-5,42,rb-rt+12);
   const int cell=(w-12)/3;
   button("R",Arm,i,0,x+4,h-53,cell,22,apiGetVal(t,"I_RECARM")>.5,RGB(161,61,60));
   button("Mon",Monitor,i,0,x+6+cell,h-53,cell,22,apiGetVal(t,"I_RECMON")>.5);
   button("FX",FXChain,i,0,x+8+2*cell,h-53,cell,22);
   int autoMode=apiGetAutoMode?apiGetAutoMode(t):0;
   static const char* modes[]={"Trim","Read","Touch","Write","Latch","Preview"};
   button(modes[std::clamp(autoMode,0,5)],Mode,i,0,x+4,h-30,48,24,autoMode>0);
   COLORREF color=apiGetTrackColor?(COLORREF)(apiGetTrackColor(t)&0xFFFFFF):0;
   box(x+54,h-30,w-58,24,mixColor(panel,color?color:soft,.28));
   label(std::to_string(c.number)+" "+trackName(t,c.number-1),x+56,h-30,w-62,24,10,ink,true);
   hit(Select,i,0,x+54,h-30,w-58,24);
 }
 if(channels.empty())label("No visible mixer tracks",12,layout.faderTop()+24,layout.width-24,30,14,ink);
 box(0,layout.rackBottom(),layout.width,DesktopMixerLayout::splitter,edge);
 hit(Splitter,-1,0,0,layout.rackBottom(),layout.width,DesktopMixerLayout::splitter);
 dirty=false;lastScene=GetTickCount64();
}
static void liveText(NuageGPU::Renderer& out,const std::string& s,int x,int y,int w,int h,int size,COLORREF c){
 wchar_t b[96]{};int n=MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,b,96);
 if(n>1)out.text(b,(UINT32)n-1,x,y,w,h,size,c);
}
static void drawLive(NuageGPU::Renderer& out){
 const auto now=GetTickCount64();
 if(project!=wheelProject())return;
 const int rt=layout.faderRailTop(),rb=layout.faderRailBottom(),height=rb-rt;
 for(int i=layout.first();i<layout.end();++i){
   const Channel& c=channels[i];if(!apiValidatePtr2||!apiValidatePtr2(project,c.tr,"MediaTrack*"))continue;auto* t=c.tr;
   int x=layout.x(i),w=layout.channelWidth;
   out.clip(std::max(0,x),layout.faderTop(),std::max(1,std::min(layout.width,x+w)-std::max(0,x)),layout.height-layout.faderTop());
   double vol=surfaceVolume(t);int y=DesktopMixerLayout::toRail(norm(vol),rt,rb);
   out.fill(x+8,y-5,25,11,RGB(139,154,162));out.fill(x+9,y-4,23,2,RGB(224,231,233));out.fill(x+10,y,21,1,dark);
   liveText(out,dbLabel(vol),x+8,rb+7,w-16,16,11,ink);
   const int count=channelCount(t);const auto& sample=meterSample(t,count,now);
   int meterX=x+57,meterW=std::max(1,w-65);
   // Narrow multichannel tracks retain one bar per lane; zero-width lanes
   // are represented by a pixel, never by an invented downmix.
   for(int k=0;k<count;++k){
     int a=meterX+k*meterW/count,b=meterX+(k+1)*meterW/count;
     const double v=sample.peak[k];double db=v>0&&std::isfinite(v)?20.*std::log10(v):-150.;
     const int px=(int)std::lround((1.-nuageMeterDepth(db))*height);
     const int bar=std::max(1,b-a-1);
     out.peak(a,rb,bar,height,std::clamp(px,0,height));
   }
   out.unclip();
 }
}
static bool paint(){
 if(!window||layout.width<1||layout.height<1)return false;
 if(!renderer.prepare(window,layout.width,layout.height)){dirty=true;return false;}
 if(!renderer.setRamp(meterRamp(),g_rackTintRevision,meterDimRamp()))return false;
 if(dirty||GetTickCount64()-lastScene>=100)refreshScene();
 if(!renderer.present(drawLive)){renderer.reset();dirty=true;return false;}
 return true;
}
static void selectChannel(int idx){
 if(idx<0||idx>=(int)channels.size()||!valid(channels[idx],project))return;
 auto& c=channels[idx];auto* t=c.tr;
 const bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0,shift=(GetKeyState(VK_SHIFT)&0x8000)!=0;
 if(shift&&apiSetTrackSelected){
   auto it=std::find_if(channels.begin(),channels.end(),[](const Channel& a){return a.guid==anchor;});
   int a=it==channels.end()?idx:int(it-channels.begin());if(!ctrl&&apiSetOnlySelected)apiSetOnlySelected(t);
   for(int i=std::min(idx,a);i<=std::max(idx,a);++i)if(valid(channels[i],project))apiSetTrackSelected(channels[i].tr,true);
 }else if(ctrl&&apiSetTrackSelected){apiSetTrackSelected(t,!(apiGetVal(t,"I_SELECTED")>.5));anchor=c.guid;}
 else if(apiSetOnlySelected){apiSetOnlySelected(t);anchor=c.guid;}
 g_primarySelection.set(t);redrawNuageRacks();if(apiJogUpdateArrange)apiJogUpdateArrange();invalidate();
}
static int menu(HMENU menu){
 POINT pt{};GetCursorPos(&pt);int result=(int)TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_NONOTIFY,pt.x,pt.y,0,window,nullptr);
 DestroyMenu(menu);return result;
}
static void routeMenu(Channel source,int slot){
 HMENU m=CreatePopupMenu();if(!m)return;AppendMenuA(m,MF_STRING,1,"No destination");
 std::vector<Channel> dest;
 for(int i=0,n=apiCountTracks(project);i<n;++i){
   auto* t=apiGetTrack(project,i);if(!t||t==source.tr||isControlRoomTrack(t)||routeWouldLoop(source.tr,t))continue;
   auto id=focusGuid(t);if(id.empty())continue;dest.push_back({t,id,i+1});AppendMenuA(m,MF_STRING,(UINT_PTR)dest.size()+1,trackName(t,i).c_str());
 }
 auto* p=project;int id=menu(m);
 if(!window||id<1||!valid(source,p))return;
 MediaTrack* target=nullptr;if(id>1){if(id-2>=(int)dest.size()||!valid(dest[id-2],p))return;target=dest[id-2].tr;}
 if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(p);
 setRouteDestination(source.tr,slot,target);
 if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(p,"ReaNuage desktop routing",-1);
}
static void inputMenu(Channel c){
 HMENU m=CreatePopupMenu();if(!m)return;std::vector<int> inputs;
 auto add=[&](const std::string& title,int value){inputs.push_back(value);AppendMenuA(m,MF_STRING,inputs.size(),title.c_str());};
 add("No input",-1);int n=apiNumAudioInputs?std::clamp(apiNumAudioInputs(),0,512):0;
 for(int i=0;i<n;++i)add(nuageAudioInputName(i),i);
 for(int i=0;i+1<n;++i)add(nuageAudioInputName(i)+" / "+nuageAudioInputName(i+1),1024+i);
 add("All MIDI inputs / All",4096+(63<<5));
 auto* p=project;int id=menu(m);
 if(window&&id>0&&id<=(int)inputs.size()&&valid(c,p)&&apiSetVal){
   if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(p);
   apiSetVal(c.tr,"I_RECINPUT",inputs[id-1]);
   if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(p,"ReaNuage desktop input",-1);
 }
}
static void editRack(Channel c,int slot,bool power){
 if(!valid(c,project))return;
 auto* t=c.tr;
 if(rack==RackInserts){
   int fx=insertFX(t,slot);
   if(power)toggleInsert(t,slot);
   else if(fx>=0)openInsertEditor(t,slot);
   else if(apiFXShow)apiFXShow(t,0,1);
 }else if(rack==RackRouting||rack==RackSends||rack==RackCues){
   if(rack==RackRouting&&slot==0){if(!power)inputMenu(c);}
   else if(power)toggleRouteMute(t,logicalRouteSlot(rack,slot));
   else routeMenu(c,logicalRouteSlot(rack,slot));
 }else if(rack==RackPre){
   int fx=preControlFX(t,channelPreFX(t),slot);if(fx>=0&&apiFXShow)apiFXShow(t,fx,3);
 }else if(rack==RackEQ){
   int fx=channelEQFX(t);
   if(power&&fx>=0){int p=nuageEQParam(t,fx,slot,"Enabled");if(p>=0)qFXWrite(t,fx,p,nuageEQBandOn(t,fx,slot)?0.:1.,true);}
   else if(fx>=0&&apiFXShow)apiFXShow(t,fx,3);
 }else if(rack==RackStrip){
   int role=slot<2?slot:slot-1,fx=slot==2?channelEQFX(t):stripModuleFX(t,role);
   if(power&&slot!=2)toggleStrip(t,role);
   else if(fx>=0&&apiFXShow)apiFXShow(t,fx,3);
 }else if(rack==RackVCA){
   if(slot>0)toggleVCA(t,slot-1);
   else{
     HMENU m=CreatePopupMenu();if(!m)return;AppendMenuA(m,MF_STRING,1,"No group");
     for(int i=1;i<=64;++i)AppendMenuA(m,MF_STRING,i+1,vcaGroupName(i).c_str());
     auto* p=project;int id=menu(m);if(id>0&&id<=65&&valid(c,p))selectVCAGroup(t,id-1);
   }
 }
}
static void overviewAt(int x){
 if(layout.width<=0)return;
 scrollTo((int)std::lround(std::clamp(double(x)/layout.width,0.,1.)*layout.contentWidth()-layout.width*.5));
}
static void click(int x,int y,bool doubleClick=false){
 if(!graphicsReady||project!=wheelProject()){invalidate();return;}
 Hit h=hitAt(x,y);
 if(h.op==Overview){drag=OverviewDrag;SetCapture(window);overviewAt(x);return;}
 if(h.op==Splitter){drag=SplitDrag;dragStartY=y;dragStartRack=layout.rackHeight;SetCapture(window);return;}
 if(h.op==WidthMinus||h.op==WidthPlus){columnWidth=std::clamp(columnWidth+(h.op==WidthPlus?12:-12),DesktopMixerLayout::minWidth,DesktopMixerLayout::maxWidth);refreshLayout();invalidate();return;}
 if(h.op==RackTab){rack=rack==h.slot?-1:h.slot;rackScroll=0;if(rack<0)rackHeight=0;else if(rackHeight<rowH)rackHeight=260;refreshLayout();invalidate();return;}
 if(h.op==ToggleQ){qLinkAction(0);invalidate();return;}
 if(h.op==ControlRoom){CRPanel::show();invalidate();return;}
 if(h.channel<0||h.channel>=(int)channels.size())return;
 const Channel c=channels[h.channel];if(!valid(c,project))return;auto* t=c.tr;
 switch(h.op){
 case Select:selectChannel(h.channel);break;
 case Volume:{
   if(!uiVolume)return;
   if(doubleClick||(GetKeyState(VK_CONTROL)&0x8000)){
     uiVolume(t,1.,false,true,0);break;
   }
   dragChannel=c;dragProject=project;dragBase=surfaceVolume(t);dragValue=dragBase;dragPeers.clear();
   dragLinked=qLinkActive(t);dragAbsolute=g_qAbs;dragMoved=false;
   if(dragLinked)for(auto& peer:qTargets(t,"D_VOL")){auto id=focusGuid(peer.track);if(!id.empty())dragPeers.push_back({{peer.track,id,0},surfaceVolume(peer.track),3});}
   int current=DesktopMixerLayout::toRail(norm(dragBase),layout.faderRailTop(),layout.faderRailBottom());
   dragOffset=std::abs(y-current)<=8?y-current:0;
   drag=FaderDrag;SetCapture(window);
   if(std::abs(y-current)>8){dragMoved=true;setDragVolume(gain(DesktopMixerLayout::fromRail(y,layout.faderRailTop(),layout.faderRailBottom())),false);}
   break;}
 case Pan:case PanRight:{
   auto ctrl=nativePanControl(t,0,h.op==PanRight?1:0);
   if(ctrl!=NativeNone){double v=doubleClick||(GetKeyState(VK_CONTROL)&0x8000)?nativePanDefault(ctrl):std::clamp(2.*(x-h.rect.left)/std::max(1L,h.rect.right-h.rect.left)-1.,-1.,1.);
     nativePanWrite(t,ctrl,v,true);}
   break;}
 case Surround:{int fx=surroundPanFX(t);if(fx>=0&&apiFXShow)apiFXShow(t,fx,3);break;}
 case Mute:qMute(t,apiGetVal(t,"B_MUTE")>.5?0:1);break;
 case Solo:qSolo(t,apiGetVal(t,"I_SOLO")>.5?0:1);break;
 case Arm:if(uiRecArm)uiRecArm(t,apiGetVal(t,"I_RECARM")>.5?0:1,0);break;
 case Monitor:if(uiMonitor)uiMonitor(t,apiGetVal(t,"I_RECMON")>.5?0:1,0);break;
 case Mode:{
   HMENU m=CreatePopupMenu();if(!m)break;const char* modes[]={"Trim / Read","Read","Touch","Write","Latch","Latch Preview"};
   for(int i=0;i<6;++i)AppendMenuA(m,MF_STRING,i+1,modes[i]);
   auto* p=project;int id=menu(m);if(id>0&&id<=6&&valid(c,p))qAuto(t,id-1);break;}
 case FXChain:if(apiFXShow)apiFXShow(t,0,1);break;
 case RackEdit:editRack(c,h.slot,false);break;
 case RackPower:editRack(c,h.slot,true);break;
 default:break;
 }
 redrawNuageRacks();invalidate();
}
static void save(){
 if(!window)return;WINDOWPLACEMENT wp{};wp.length=sizeof(wp);if(!GetWindowPlacement(window,&wp))return;
 const auto ini=windowSettingsPath();auto put=[&](const char* key,int v){std::string s=std::to_string(v);WritePrivateProfileStringA("DesktopMixer",key,s.c_str(),ini.c_str());};
 put("Left",wp.rcNormalPosition.left);put("Top",wp.rcNormalPosition.top);put("Width",wp.rcNormalPosition.right-wp.rcNormalPosition.left);
 put("Height",wp.rcNormalPosition.bottom-wp.rcNormalPosition.top);put("ColumnWidth",columnWidth);put("RackHeight",rackHeight);put("Rack",rack);put("Maximized",IsZoomed(window)?1:0);
}
static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
 switch(msg){
 case WM_GETMINMAXINFO:{auto* mm=reinterpret_cast<MINMAXINFO*>(lp);mm->ptMinTrackSize.x=720;mm->ptMinTrackSize.y=400;return 0;}
 case WM_ERASEBKGND:return 1;
 case WM_SIZE:if(window==hwnd){endDrag();refreshLayout();renderer.reset();invalidate();}return 0;
 case WM_TIMER:
   if(wp==timerId&&visible()){
     if(drag==FaderDrag&&!valid(dragChannel,dragProject))endDrag();
     scan();refreshRackPalette();if(paletteRevision!=g_rackTintRevision){paletteRevision=g_rackTintRevision;dirty=true;}
     // Do not run the idle graphic timer when there is no visible window.
     InvalidateRect(hwnd,nullptr,FALSE); // include live input monitoring while stopped
   }return 0;
 case WM_PAINT:{
   PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);
   if(window==hwnd){
     if(!visible()){EndPaint(hwnd,&ps);return 0;}
     refreshLayout();scan();graphicsReady=paint();
     if(!graphicsReady){RECT rc{};GetClientRect(hwnd,&rc);FillRect(dc,&rc,(HBRUSH)(COLOR_WINDOW+1));SetTextColor(dc,RGB(10,10,10));SetBkMode(dc,TRANSPARENT);DrawTextA(dc,"Direct2D unavailable. Close and reopen the desktop mixer.",-1,&rc,DT_CENTER|DT_VCENTER|DT_SINGLELINE);dirty=true;}
   }
   EndPaint(hwnd,&ps);return 0;}
 case WM_HSCROLL:{
   SCROLLINFO si{};si.cbSize=sizeof(si);si.fMask=SIF_ALL;GetScrollInfo(hwnd,SB_HORZ,&si);
   int v=scroll;
   switch(LOWORD(wp)){case SB_LINELEFT:v-=columnWidth;break;case SB_LINERIGHT:v+=columnWidth;break;case SB_PAGELEFT:v-=layout.width;break;case SB_PAGERIGHT:v+=layout.width;break;case SB_THUMBTRACK:case SB_THUMBPOSITION:v=si.nTrackPos;break;case SB_LEFT:v=0;break;case SB_RIGHT:v=layout.maxScroll();break;}
   scrollTo(v);return 0;}
 case WM_MOUSEHWHEEL:scrollTo(scroll+(short)HIWORD(wp)*columnWidth/WHEEL_DELTA);return 0;
 case WM_MOUSEWHEEL:{
   POINT pt{(short)LOWORD(lp),(short)HIWORD(lp)};ScreenToClient(hwnd,&pt);int delta=(short)HIWORD(wp)/WHEEL_DELTA;
   if(!delta)return 0;
   if(GetKeyState(VK_CONTROL)&0x8000){columnWidth=std::clamp(columnWidth+delta*10,DesktopMixerLayout::minWidth,DesktopMixerLayout::maxWidth);refreshLayout();invalidate();}
   else if(pt.y>=DesktopMixerLayout::top&&pt.y<layout.rackBottom()&&!(GetKeyState(VK_SHIFT)&0x8000)){
     int maxRows=std::max(0,rows()-std::max(1,layout.rackHeight/rowH));rackScroll=std::clamp(rackScroll/rowH-delta,0,maxRows)*rowH;invalidate();
   }else scrollTo(scroll-delta*columnWidth);
   return 0;}
 case WM_LBUTTONDOWN:click((short)LOWORD(lp),(short)HIWORD(lp));return 0;
 case WM_LBUTTONDBLCLK:click((short)LOWORD(lp),(short)HIWORD(lp),true);return 0;
 case WM_MOUSEMOVE:
   if(GetCapture()==hwnd){
     int x=(short)LOWORD(lp),y=(short)HIWORD(lp);
     if(drag==FaderDrag&&valid(dragChannel,dragProject)){dragMoved=true;setDragVolume(gain(DesktopMixerLayout::fromRail(y-dragOffset,layout.faderRailTop(),layout.faderRailBottom())),false);InvalidateRect(hwnd,nullptr,FALSE);}
     else if(drag==SplitDrag){rackHeight=std::clamp(dragStartRack+y-dragStartY,0,std::max(0,layout.height-DesktopMixerLayout::top-DesktopMixerLayout::splitter-DesktopMixerLayout::minFader));refreshLayout();invalidate();}
     else if(drag==OverviewDrag)overviewAt(x);
   }return 0;
 case WM_LBUTTONUP:case WM_CANCELMODE:case WM_CAPTURECHANGED:endDrag();invalidate();return 0;
 case WM_RBUTTONUP:{
   if(graphicsReady&&project==wheelProject()){
     Hit h=hitAt((short)LOWORD(lp),(short)HIWORD(lp));
     if(h.channel>=0&&h.channel<(int)channels.size()&&valid(channels[h.channel],project)){
       auto* t=channels[h.channel].tr;
       if((h.op==Pan||h.op==PanRight)&&nativePanModeAvailable(t))toggleNativePanMode(t);
     }
   }invalidate();return 0;}
 case WM_CLOSE:close();return 0;
 case WM_DESTROY:endDrag();KillTimer(hwnd,timerId);renderer.reset();hits.clear();channels.clear();project=nullptr;graphicsReady=false;window=nullptr;return 0;
 }
 return DefWindowProcA(hwnd,msg,wp,lp);
}
static void close(){if(window){save();endDrag();DestroyWindow(window);}}
static bool open(){return window!=nullptr;}
static void show(){
 if(window){close();return;}if(!g_host)return;
 uiVolume=(decltype(uiVolume))g_host->GetFunc("SetTrackUIVolume");
 uiRecArm=(decltype(uiRecArm))g_host->GetFunc("SetTrackUIRecArm");
 uiMonitor=(decltype(uiMonitor))g_host->GetFunc("SetTrackUIInputMonitor");
 if(!apiValidatePtr2||!apiTrackString||!uiVolume)return;
 WNDCLASSA wc{};wc.style=CS_DBLCLKS;wc.lpfnWndProc=proc;wc.hInstance=g_dll;wc.lpszClassName="ReaNuageDesktopMixer";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
 if(!RegisterClassA(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return;
 auto ini=windowSettingsPath();auto get=[&](const char* key,int fallback){return (int)GetPrivateProfileIntA("DesktopMixer",key,fallback,ini.c_str());};
 int x=get("Left",100),y=get("Top",100),w=std::clamp(get("Width",1150),720,8192),h=std::clamp(get("Height",760),400,8192);
 RECT r{(LONG)x,(LONG)y,(LONG)(x+w),(LONG)(y+h)};if(!MonitorFromRect(&r,MONITOR_DEFAULTTONULL)){x=CW_USEDEFAULT;y=CW_USEDEFAULT;}
 columnWidth=std::clamp(get("ColumnWidth",126),DesktopMixerLayout::minWidth,DesktopMixerLayout::maxWidth);
 rackHeight=std::clamp(get("RackHeight",260),0,4096);rack=std::clamp(get("Rack",RackInserts),-1,RackCount-1);
 scroll=rackScroll=0;lastScan=lastScene=0;dirty=true;paletteRevision=~0ULL;
 window=CreateWindowExA(0,wc.lpszClassName,"ReaNuage Desktop Mixer (Experimental)",WS_OVERLAPPEDWINDOW|WS_HSCROLL,x,y,w,h,g_host->hwnd_main,nullptr,g_dll,nullptr);
 if(!window)return;
 scan(true);refreshLayout();ShowWindow(window,get("Maximized",0)?SW_SHOWMAXIMIZED:SW_SHOW);SetTimer(window,timerId,16,nullptr);InvalidateRect(window,nullptr,FALSE);
}
}
