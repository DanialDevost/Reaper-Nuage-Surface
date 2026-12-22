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
static constexpr int rowH=DesktopMixerLayout::rackRow;
static constexpr int ButtonHeight=22;
static int scroll=0,columnWidth=126,rackHeight=260,rackScroll=0,selectorScroll=0;
static unsigned zones=DesktopMixerLayout::allZones;
// Desktop console splits the existing routing controls into a primary
// routing header and the remaining direct destinations. The surface rack IDs
// and the actual send mapping stay unchanged.
static constexpr int consoleRackCount=RackCount+1,consoleDirect=RackVCA;
static constexpr unsigned allRacks=(1u<<consoleRackCount)-1u;
static const char* consoleRackNames[consoleRackCount]={"Routing","Pre","Inserts","EQ","Strip","Sends","Cues","Direct","VCA"};
static int nativeRack(int group){return group==consoleDirect?RackRouting:group==consoleRackCount-1?RackVCA:group;}
static int consoleRows(int group){
 if(group==RackRouting)return 2;if(group==consoleDirect)return 7;
 if(group==RackEQ)return 4*4;if(group==RackStrip)return 6*3;
 if(group==RackSends)return rackSlots(RackSends)*2;
 if(group==RackCues)return rackSlots(RackCues)*3;
 return rackSlots(nativeRack(group));
}
static int firstSlot(int group){return group==consoleDirect?2:0;}
static unsigned expandedRacks=0,visibleRacks=allRacks;
static std::vector<DesktopMixerLayout::RackSection> sections;
static int rackContent=0;
struct EQBitmap {int w=0,h=0;ULONGLONG when=0;std::shared_ptr<const std::vector<uint32_t>> data;};
static std::map<std::string,EQBitmap> eqBitmaps;
static bool dirty=true,graphicsReady=false;
static ULONGLONG lastScan=0,lastScene=0;
static unsigned long long paletteRevision=~0ULL;
static std::string anchor;
static double (*uiVolume)(MediaTrack*,double,bool,bool,int)=nullptr;
static int (*uiRecArm)(MediaTrack*,int,int)=nullptr;
static int (*uiMonitor)(MediaTrack*,int,int)=nullptr;
struct Channel {MediaTrack* tr;std::string guid;int number;};
static std::vector<Channel> channels,allChannels;
struct Peer {Channel channel;double start;int flags;};
enum Op {NoOp,Select,Volume,Pan,PanRight,Surround,Mode,Mute,Solo,Arm,Monitor,FXChain,
 RackMenu,RackToggle,RackEdit,RackPower,WidthMinus,WidthPlus,ToggleQ,LayoutMenu,Splitter,Overview,VisibilityToggle,VisibilitySelect,ShowAll,EQEditor,RackParam,RackPrePost,RackType};
struct Hit {RECT rect;Op op;int channel,slot,rack=-1;int sourceX=0,sourceW=0,field=0;};
static std::vector<Hit> hits;
static Layout layout{};
static std::vector<Peer> dragPeers;
static enum Drag {NotDragging,FaderDrag,SplitDrag,OverviewDrag,ParamDrag} drag=NotDragging;
static int dragOffset=0,dragStartY=0,dragStartRack=0;
static double dragBase=1.,dragValue=1.;
static bool dragAbsolute=false,dragLinked=false,dragMoved=false;
static Channel dragChannel{};
static ReaProject* dragProject=nullptr;
static COLORREF base,ink,edge,face,accent,metal,soft,scaleInk;
static constexpr COLORREF dark=RGB(18,22,26),active=RGB(60,145,144);
static constexpr int capH=30;
struct CapSkin { ThemeArt::Raster pixels; int w=0,h=0; };
static std::map<std::string,CapSkin> capSkins;
static std::string stripArtLayout;
struct RackGR {Channel channel;int role,x,y,w;};
static std::vector<RackGR> liveGR;
struct ParamTarget {int fx=-1,param=-1,logical=-1;bool send=false,pan=false;const StripXML::Parameter* profile=nullptr;};
static Hit paramHit{};
static GUID paramGuid{};
static std::string paramDest;
static int paramStartX=0,paramStartY=0,paramId=-1;
static double paramStart=0.;

static bool valid(const Channel& c,ReaProject* p){
 return p&&p==wheelProject()&&c.tr&&!c.guid.empty()&&apiValidatePtr2&&
   apiValidatePtr2(p,c.tr,"MediaTrack*")&&focusGuid(c.tr)==c.guid&&!isControlRoomTrack(c.tr);
}
static bool visible(){return window&&IsWindowVisible(window)&&!IsIconic(window);}
static void invalidate(){dirty=true;if(window)InvalidateRect(window,nullptr,FALSE);}
static void refreshLayout(){
 RECT r{};GetClientRect(window,&r);
 int sizes[consoleRackCount]{};for(int i=0;i<consoleRackCount;++i)sizes[i]=consoleRows(i);
 sections=DesktopMixerLayout::rackSections(sizes,consoleRackCount,visibleRacks,expandedRacks);
 rackContent=sections.empty()?0:sections.back().bottom();
 // Reserve the preferred maximum rack height, but give unused rack space
 // back to the faders when sections collapse.
 layout=DesktopMixerLayout::make(r.right,r.bottom,columnWidth,
   DesktopMixerLayout::rackViewport(rackHeight,rackContent),scroll,(int)channels.size(),zones);
 rackScroll=std::clamp(rackScroll,0,std::max(0,rackContent-layout.rackHeight));
 selectorScroll=std::clamp(selectorScroll,0,std::max(0,(int)allChannels.size()-std::max(1,(layout.height-DesktopMixerLayout::toolbar-36)/22)));
 scroll=layout.scroll;
 SCROLLINFO si{};si.cbSize=sizeof(si);si.fMask=SIF_RANGE|SIF_PAGE|SIF_POS;
 si.nMin=0;si.nMax=std::max(0,layout.contentWidth()-1);si.nPage=layout.centerWidth;si.nPos=scroll;
 SetScrollInfo(window,SB_HORZ,&si,TRUE);
 if(layout.controlWidth)CRPanel::attach(window,layout.controlX(),DesktopMixerLayout::toolbar,layout.controlWidth,layout.height-DesktopMixerLayout::toolbar);
 else CRPanel::detach(window);
}
static void scrollTo(int n){scroll=n;refreshLayout();invalidate();}
static void scan(bool force=false){
 auto* p=wheelProject();const auto now=GetTickCount64();
 if(!force&&p==project&&now-lastScan<250)return;
 lastScan=now;
 std::vector<Channel> list,all;
 if(p&&apiGetTrack&&apiCountTracks&&apiValidatePtr2){
   const int n=apiCountTracks(p);list.reserve(n);
   for(int i=0;i<n;++i){
     auto* t=apiGetTrack(p,i);
     if(!t||isControlRoomTrack(t))continue;
     auto id=focusGuid(t);if(!id.empty()){
       Channel c{t,std::move(id),i+1};all.push_back(c);
       if(channelNativeVisible(t))list.push_back(c);
     }
   }
 }
 bool changed=p!=project||list.size()!=channels.size();
 if(!changed)for(size_t i=0;i<list.size();++i)
   if(list[i].guid!=channels[i].guid||list[i].tr!=channels[i].tr||list[i].number!=channels[i].number){changed=true;break;}
 bool allChanged=p!=project||all.size()!=allChannels.size();
 if(!allChanged)for(size_t i=0;i<all.size();++i)
   if(all[i].guid!=allChannels[i].guid||all[i].tr!=allChannels[i].tr||all[i].number!=allChannels[i].number){allChanged=true;break;}
 if(p!=project){anchor.clear();scroll=selectorScroll=0;eqBitmaps.clear();}
 project=p;
 if(allChanged){allChannels.swap(all);dirty=true;}
 if(changed){channels.swap(list);dirty=true;}
 if(changed||allChanged)refreshLayout();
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
static void hit(Op op,int idx,int slot,int x,int y,int w,int h,int rack=-1,int field=0){
 bool center=idx>=0&&op!=VisibilityToggle&&op!=VisibilitySelect;
 RECT rc{(LONG)std::max(center?layout.centerX:0,x),(LONG)std::max(0,y),
   (LONG)std::min(center?layout.right():layout.width,x+w),(LONG)std::min(layout.height,y+h)};
 if(rc.right>rc.left&&rc.bottom>rc.top)hits.push_back({rc,op,idx,slot,rack,x,w,field});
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
// All bevels are recorded in the cached Direct2D static scene. No images
// are loaded or scaled in the live meter path.
static void gradient(int x,int y,int w,int h,COLORREF top,COLORREF bottom,int bands=5){
 if(w<1||h<1)return;
 const int n=std::min(h,bands);
 for(int j=0;j<n;++j){
   const int a=j*h/n,b=(j+1)*h/n;
   box(x,y+a,w,b-a,mixColor(top,bottom,n==1?0.:double(j)/(n-1)));
 }
}
static bool art(const char* name,int x,int y,int w,int h,COLORREF tint=CLR_INVALID,int clipL=-1000000000,int clipR=-1000000000);
static void metalFace(int x,int y,int w,int h,COLORREF color,bool raised=true){
 // Use the active theme's real button face, with tint for a custom active state.
 if(w>=4&&h>=4&&art("@button_face",x,y,w,h,(color==metal||color==face)?CLR_INVALID:color))return;
 if(w<4||h<4){box(x,y,w,h,color);return;}
 box(x,y,w,h,shade(color,-32));
 gradient(x+1,y+1,w-2,h-2,shade(color,raised?21:5),shade(color,raised?-12:-9));
 box(x+2,y+1,w-4,1,shade(color,raised?32:10));
 box(x+1,y+2,1,h-4,shade(color,raised?10:0));
 box(x+2,y+h-2,w-4,1,shade(color,-22));
 box(x+w-2,y+2,1,h-4,shade(color,-22));
}
static void inset(int x,int y,int w,int h,COLORREF color){
 if(w<3||h<3){box(x,y,w,h,color);return;}
 box(x,y,w,h,shade(base,18));
 box(x,y,w-1,h-1,shade(dark,-5));
 box(x+1,y+1,w-2,h-2,color);
 box(x+2,y+2,w-4,1,shade(color,-7));
}
static void led(int x,int y,COLORREF tint,bool on){
 renderer.addEllipse(float(x),float(y),4.0f,shade(dark,-4),shade(base,17),1.f);
 renderer.addEllipse(float(x),float(y),2.6f,on?tint:shade(face,-20));
 if(on)renderer.addEllipse(float(x)-.7f,float(y)-.7f,.8f,shade(tint,42));
}
static bool art(const char* name,int x,int y,int w,int h,COLORREF tint,int clipL,int clipR){
 if(!name||w<1||h<1)return false;
 const int l=clipL==-1000000000?x:std::max(x,clipL),r=clipR==-1000000000?x+w:std::min(x+w,clipR);
 if(r<=l)return false;
 auto k=ThemeArt::resolve(stripArtLayout,name);
 auto pixels=ThemeArt::raster(k.c_str(),w,h,tint);
 return pixels&&renderer.addBitmap(pixels,x,y,w,h,NuageGPU::bounds(l,y,r-l,h));
}
static const char* buttonArt(Op op,bool on,int state){
 switch(op){
  case Mute:return on?"mcp_mute_on.png":"mcp_mute_off.png";
  case Solo:return on?"mcp_solo_on.png":"mcp_solo_off.png";
  case Arm:return state==2?(on?"mcp_recarm_auto_on.png":"mcp_recarm_auto_norec.png"):on?"mcp_recarm_on.png":"mcp_recarm_off.png";
  case Monitor:return state==2?"mcp_monitor_auto.png":on?"mcp_monitor_on.png":"mcp_monitor_off.png";
  case FXChain:return !on?"mcp_fx_empty.png":state==0?"mcp_fx_dis.png":"mcp_fx_norm.png";
  case Mode:{static const char* a[]={"mcp_env.png","mcp_env_read.png","mcp_env_touch.png","mcp_env_write.png","mcp_env_latch.png","mcp_env_preview.png"};return a[std::clamp(state,0,5)];}
  default:return nullptr;
 }
}
static void button(const std::string& text,Op op,int idx,int slot,int x,int y,int w,int h,bool on=false,COLORREF lit=active){
 if(w<2||h<2)return;
 const bool toolbarButton=op==RackMenu||op==ToggleQ||op==LayoutMenu||op==WidthMinus||op==WidthPlus;
 const COLORREF unlit=toolbarButton?metal:face;
 const COLORREF color=on?mixColor(unlit,lit,.64):unlit;
 const char* asset=buttonArt(op,on,slot);
 // Theme buttons contain their native glyphs; don't paint a second label.
 if(asset){
   box(x,y,w,h,base);
   if(!art(asset,x,y,w,h)){metalFace(x,y,w,h,color);label(text,x+3,y+1,w-6,h-3,11,contrastInk(color),true);}
 }else{
   metalFace(x,y,w,h,color);
   if(on&&w>9)box(x+3,y+h-4,w-6,2,shade(lit,24));
   label(text,x+3,y+1,w-6,h-3,11,contrastInk(color),true);
 }
 if(op!=NoOp)hit(op,idx,slot,x,y,w,h);
}
static std::string fxName(MediaTrack* t,int fx){return fx>=0?insertName(t,fx):"Not installed";}
static COLORREF rackAccent(int rack,int slot){
 switch(rack){
  case RackRouting:return rackTint(slot==0?TintInput:TintDirect);
  case RackPre:return rackPreColor(slot);
  case RackInserts:return rackTint(TintInsert);
  case RackEQ:return rackTint(TintEQ);
  case RackStrip:return slot==2?rackTint(TintEQ):rackStripColor(slot<2?slot:slot-1);
  case RackSends:return rackTint(TintSendPost);
  case RackCues:return rackTint(TintCuePost);
  case RackVCA:return rackTint(TintVCA);
  default:return accent;
 }
}
static void rackRow(int i,int rack,int slot,int x,int y,int w,const std::string& title,const std::string& value,bool enabled,bool canPower,bool prepost=false,bool pre=false){
 const bool empty=value=="No Bus"||value=="Add FX"||value=="Not installed"||value=="--";
 const bool send=rack==RackSends||rack==RackCues;
 const COLORREF tint=send?rackSendColor(rack==RackCues,pre):rackAccent(rack,slot);
 const COLORREF color=enabled?mixColor(face,tint,.35):empty?mixColor(base,dark,.17):mixColor(face,base,.35);
 const char* asset=send?(empty?"mcp_sendlist_empty.png":enabled?"mcp_sendlist_norm.png":"mcp_sendlist_mute.png"):
   (empty?"mcp_fxlist_empty.png":enabled?"mcp_fxlist_norm.png":"mcp_fxlist_byp.png");
 // Native theme slot faces with active, bypassed and unassigned variants.
 inset(x,y,w,rowH-2,empty?shade(base,-14):color);
 bool themed=art(asset,x+1,y+1,w-2,rowH-4,rack==RackInserts||empty?CLR_INVALID:color);
 if(!themed&&!empty)gradient(x+1,y+1,w-2,rowH-4,shade(color,12),shade(color,-8),4);
 const int left=canPower?22:7,right=prepost?23:4;
 if(canPower){
   if(rack!=RackPre||slot!=5||!art(enabled?"mcp_phase_inv.png":"mcp_phase_norm.png",x+2,y+3,17,rowH-8)){
     metalFace(x+2,y+3,17,rowH-8,enabled?mixColor(face,tint,.35):face);
     led(x+10,y+(rowH-2)/2,mixColor(tint,accent,.42),enabled);
   }
   hit(RackPower,i,slot,x+1,y+1,19,rowH-4,rack);
 }
 if(prepost){
   metalFace(x+w-22,y+3,19,rowH-8,pre?mixColor(face,tint,.5):face);
   label(pre?"Pre":"Post",x+w-22,y+3,19,rowH-8,8,ink,true);
   hit(RackPrePost,i,slot,x+w-23,y+1,23,rowH-4,rack);
 }
 const COLORREF fg=rack==RackInserts&&themed&&!empty?themeColor(enabled?"mcp_fx_normal":"mcp_fx_bypassed",ink):empty?soft:contrastInk(color);
 label(title,x+left,y+1,w-left-right,11,9,empty?soft:mixColor(fg,color,.22),false,1);
 label(value,x+left,y+11,w-left-right,12,11,fg,!empty,1);
 hit(RackEdit,i,slot,x+left,y,w-left-right,rowH-2,rack);
}
static void paramRow(int i,int rack,int slot,int field,int x,int y,int w,const Param& p,bool on,COLORREF tint,bool bipolar=false,bool enabled=true){
 const int hh=rowH-2,inner=w-4;
 const COLORREF recess=shade(base,-19);
 inset(x,y,w,hh,recess);
 const bool send=rack==RackSends||rack==RackCues;
 const char* empty=send?"mcp_sendlist_empty.png":"mcp_fxlist_empty.png";
 const char* fill=send?"mcp_sendlist_norm.png":"mcp_fxlist_norm.png";
 art(empty,x+1,y+1,w-2,hh-2);
 if(p.value!="--"&&enabled){
   const int from=bipolar?inner/2:0,to=(int)std::lround(clamp01(p.norm)*inner);
   const int l=x+2+std::min(from,to),r=x+2+std::max(from,to);
   const COLORREF c=mixColor(recess,tint,on?.78:.28);
   if(r>l&&!art(fill,x+2,y+2,inner,hh-4,c,l,r))box(l,y+2,r-l,hh-4,c);
   if(bipolar)box(x+2+from,y+2,1,hh-4,shade(soft,-15));
 }
 label(p.title,x+5,y+1,w-10,11,9,enabled?ink:soft,false,1);
 label(p.value,x+5,y+11,w-10,12,11,enabled?ink:soft,true,2);
 if(enabled&&p.value!="--")hit(RackParam,i,slot,x,y,w,hh,rack,field);
}
static void drawRack(const Channel& c,int i,int x,int w){
 if(layout.rackHeight<=0)return;
 auto* t=c.tr;
 const int top=layout.rackY,bottom=layout.rackBottom();
 const auto order=(expandedRacks&(1u<<RackStrip))?stripOrder(t):std::array<int,6>{{0,1,5,2,3,4}};
 for(const auto& section:sections){
  const int group=section.rack,rack=nativeRack(group);
  const int hy=top+section.y-rackScroll;
  if(hy>=top&&hy+section.headerH<=bottom){
    const bool on=(expandedRacks&(1u<<group))!=0;
    const COLORREF color=on?mixColor(metal,rackAccent(rack,0),.22):metal;
    metalFace(x+3,hy+2,w-6,section.headerH-3,color);
    label(on?"-":"+",x+6,hy+2,14,section.headerH-3,12,contrastInk(color),true);
    label(consoleRackNames[group],x+20,hy+2,w-29,section.headerH-3,11,contrastInk(color),true,1);
    hit(RackToggle,i,group,x+3,hy+2,w-6,section.headerH-3,group);
  }
  for(int row=0;row<section.rows;++row){
   int y=hy+section.headerH+row*rowH;
   if(y<top||y+rowH>bottom)continue;
   int slot=firstSlot(group)+row;
   const int sx=x+4,sw=w-8;
   if(rack==RackEQ){
     const int band=row/4,field=row%4,fx=channelEQFX(t);
     const bool on=nuageEQBandOn(t,fx,band)&&nuageEQGlobalOn(t,fx);
     if(field==0){
       auto type=inlinePanParam(t,fx,nuageEQParam(t,fx,band,"Type"),"Type");
       rackRow(i,rack,band,sx,y,sw,nuageEQShort[band],fx<0?"Not installed":type.value=="--"?"Bell":type.value,on,fx>=0);
       if(fx>=0&&nuageEQParam(t,fx,band,"Type")>=0)hit(RackType,i,band,sx+22,y,sw-26,rowH-2,rack);
     }else{
       Param v=field==3?inlinePanParam(t,fx,nuageEQParam(t,fx,band,"Q"),"Q"):nuageEQRead(t,fx,band,field==2);
       v.title=field==1?"Gain":field==2?"Frequency":"Q";
       paramRow(i,rack,band,field-1,sx,y,sw,v,on,rackTint(TintEQ),field==1);
     }
     continue;
   }
   if(rack==RackPre){
     const int fx=channelPreFX(t),owner=preControlFX(t,fx,slot);
     Param v=preRead(t,fx,slot);bool on=preActive(t,fx,slot);
     if(slot==5){
       v={"Polarity",apiGetVal(t,"B_PHASE")>.5?"Inverted":"Normal",apiGetVal(t,"B_PHASE")>.5?1.:0.};
       rackRow(i,rack,slot,sx,y,sw,v.title,v.value,v.norm>.5,true);
     }else if(slot<2){
       rackRow(i,rack,slot,sx,y,sw,v.title,v.value,on,preParam(t,owner,preSpecs[slot].press)>=0);
       if(preParam(t,owner,preSpecs[slot].name)>=0)hit(RackParam,i,slot,sx+22,y,sw-26,rowH-2,rack);
     }else paramRow(i,rack,slot,0,sx,y,sw,v,on,rackPreColor(slot),slot==4,preParam(t,owner,preSpecs[slot].name)>=0);
     continue;
   }
   if(rack==RackStrip){
     const int role=order[row/3],field=row%3;
     if(role==5){
       const int fx=channelEQFX(t);const bool on=nuageEQGlobalOn(t,fx);
       if(field==0)rackRow(i,rack,role,sx,y,sw,"Equalizer",fxName(t,fx),on,fx>=0&&!surfaceReaEQ(t,fx));
       else if(field==1){metalFace(sx,y,sw,rowH-2,face);label("Open EQ editor",sx+3,y,sw-6,rowH-2,10,contrastInk(face));hit(RackEdit,i,role,sx,y,sw,rowH-2,rack);}
       continue;
     }
     const int fx=stripModuleFX(t,role);const bool on=stripOn(t,fx,role);
     if(field==0){
       rackRow(i,rack,role,sx,y,sw,stripSpecs[role].title,fx>=0?stripTitle(t,role):"Not installed",on,fx>=0);
       if(fx>=0&&stripSpecs[role].meter){box(sx+3,y+rowH-5,sw-6,2,shade(dark,4));liveGR.push_back({c,role,sx+3,y+rowH-5,sw-6});}
     }else{
       Param v=stripRead(t,fx,role,field==2);
       paramRow(i,rack,role,field-1,sx,y,sw,v,on,rackStripColor(role),false,fx>=0);
     }
     continue;
   }
   if(rack==RackSends||rack==RackCues){
     const int per=rack==RackCues?3:2;slot=row/per;
     const int field=row%per,logical=logicalRouteSlot(rack,slot),send=nuageRouteSend(t,logical);
     const bool exists=auxSendValid(t,send),on=exists&&auxValue(t,send,"B_MUTE",0)<.5,pre=exists&&auxValue(t,send,"I_SENDMODE",0)!=0;
     if(field==0)rackRow(i,rack,slot,sx,y,sw,(rack==RackSends?"Send ":"Cue ")+std::to_string(slot+1),
       nuageOutputRoute(t,logical),on,exists,exists,pre);
     else{auto v=sendRead(t,logical,field==2);v.title=field==2?"Pan":"Level";paramRow(i,rack,slot,field-1,sx,y,sw,v,on,rackSendColor(rack==RackCues,pre),field==2,exists);}
     continue;
   }
   std::string a,b;bool enabled=false,power=false;
   if(rack==RackInserts){
     const int fx=insertFX(t,slot);a="Insert "+std::to_string(slot+1);b=fx>=0?fxName(t,fx):"Add FX";
     enabled=fx>=0&&apiFXGetEnabled&&apiFXGetEnabled(t,fx);power=fx>=0;
   }else if(rack==RackRouting){
     if(slot==0){a="Input";b=nuageInputRoute(t);enabled=b!="No Bus";}
     else{int logical=logicalRouteSlot(rack,slot),send=nuageRouteSend(t,logical);a="Output "+std::to_string(slot);
       b=nuageOutputRoute(t,logical);power=auxSendValid(t,send);enabled=power&&auxValue(t,send,"B_MUTE",0)<.5;}
   }else if(rack==RackVCA){
     int vg=vcaGroup(t);a=slot==0?"VCA group":vcaLabels[slot-1];b=slot==0?vcaGroupName(vg):vg?(vcaOn(t,slot-1,vg)?"On":"Off"):"--";
     enabled=slot==0?vg>0:vcaOn(t,slot-1,vg);power=slot>0&&vg>0;
   }
   rackRow(i,rack,slot,sx,y,sw,a,b,enabled,power);
  }
 }
}
static std::shared_ptr<const std::vector<uint32_t>> eqImage(const Channel& c,int w,int h){
 if(w<8||h<8)return {};
 if(eqBitmaps.size()>256)eqBitmaps.clear();
 auto& img=eqBitmaps[c.guid];const auto now=GetTickCount64();
 if(img.data&&img.w==w&&img.h==h&&now-img.when<250)return img.data;
 BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=w;
 bi.bmiHeader.biHeight=-h;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
 void* pixels=nullptr;HDC dc=CreateCompatibleDC(nullptr);
 if(!dc)return {};
 HBITMAP bmp=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&pixels,nullptr,0);
 if(!bmp||!pixels){if(bmp)DeleteObject(bmp);DeleteDC(dc);return {};}
 HGDIOBJ old=SelectObject(dc,bmp);
 // The existing curve renderer handles both the native ReaEQ and strip EQ,
 // including pre filters. No extra audio processing or parameter writes.
 const int oldGPU=g_gpuPaintPanel;g_gpuPaintPanel=-1;
 paintNuageEQGraph(dc,c.tr,channelEQFX(c.tr),0,0,w,h);
 g_gpuPaintPanel=oldGPU;GdiFlush();
 auto data=std::make_shared<std::vector<uint32_t>>((size_t)w*h);
 const auto* src=static_cast<const uint32_t*>(pixels);
 for(size_t k=0;k<data->size();++k)(*data)[k]=src[k]|0xff000000u;
 SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
 img={w,h,now,data};return data;
}
static void panelFrame(int y,int h){
 if(h<=0)return;
 renderer.addRound(layout.centerX+1,y,layout.centerWidth-2,h,4.f,shade(base,22));
}
static void drawSelector(){
 const int w=layout.selectorWidth;if(!w)return;
 const int y=DesktopMixerLayout::toolbar;
 box(0,y,w,layout.height-y,shade(base,-6));
 metalFace(4,y+4,w-8,27,metal);
 label("Channels",9,y+4,w-70,27,12,contrastInk(metal),true,1);
 button("All",ShowAll,-1,0,w-50,y+7,41,21);
 const int start=y+36;
 for(int i=selectorScroll;i<(int)allChannels.size();++i){
   int yy=start+(i-selectorScroll)*22;if(yy+22>layout.height-2)break;
   const auto& c=allChannels[i];if(!valid(c,project))continue;
   const bool on=channelNativeVisible(c.tr),sel=apiGetVal(c.tr,"I_SELECTED")>.5;
   const COLORREF row=sel?mixColor(base,accent,.22):shade(base,(i%2)?-6:0);
   box(4,yy,w-8,21,row);
   led(13,yy+10,accent,on);
   const int native=apiGetTrackColor?apiGetTrackColor(c.tr):0;
   if(native)box(23,yy+4,3,13,COLORREF(native&0xffffff));
   label(std::to_string(c.number),29,yy,25,21,10,soft,false,2);
   label(trackName(c.tr,c.number-1),58,yy,w-64,21,11,on?ink:soft,false,1);
   hit(VisibilityToggle,i,0,4,yy,24,21);
   hit(VisibilitySelect,i,0,28,yy,w-32,21);
 }
 if(allChannels.empty())label("No tracks",8,start,w-16,22,11,soft);
 renderer.addRound(1,y,w-2,layout.height-y-1,4.f,shade(base,22));
}
static void refreshScene(){
 renderer.clearCurves();hits.clear();liveGR.clear();refreshLayout();
 capSkins.clear();stripArtLayout.clear();
 const auto defaultArtLayout=ThemeArt::defaultMCPLayout();
 base=themeColor("col_mixerbg",RGB(40,47,54));
 // Keep the slate-metal identity but derive it from the user's active theme.
 ink=contrastInk(base);
 edge=mixColor(base,dark,.65);
 face=mixColor(base,RGB(122,137,151),.42);
 metal=mixColor(base,RGB(161,174,182),.53);
 soft=mixColor(base,ink,.53);scaleInk=mixColor(base,ink,.46);
 accent=RGB(98,184,185);
 box(0,0,layout.width,layout.height,shade(base,-14));
 gradient(0,0,layout.width,DesktopMixerLayout::toolbar,shade(base,14),shade(base,-16),8);
 box(0,DesktopMixerLayout::toolbar-1,layout.width,1,shade(base,27));
 button("View",LayoutMenu,-1,0,6,7,65,ButtonHeight);
 button("Racks",RackMenu,-1,0,76,7,65,ButtonHeight);
 button("Q-Link",ToggleQ,-1,0,146,7,68,ButtonHeight,g_qLink&&!g_qSus);
 button("-",WidthMinus,-1,0,222,7,34,ButtonHeight);
 button("+",WidthPlus,-1,0,260,7,34,ButtonHeight);
 label("ReaNuage / Desktop Mixer",307,4,250,28,13,ink,true,1);
 const int cx=layout.centerX,cw=layout.centerWidth;
 if(layout.overviewH){
   const int oy=layout.overviewY,oh=layout.overviewH;
   inset(cx+2,oy+2,cw-4,oh-4,shade(dark,3));
   if(layout.contentWidth()>0){
     const int inner=std::max(1,cw-8);
     // A compact track overview, aligned to the scrollable center (not the sidebars).
     const int count=std::min((int)channels.size(),inner);
     for(int i=0;i<count;++i){
       const int a=cx+4+i*inner/count,b=cx+4+(i+1)*inner/count;
       if(b<=a)continue;
       box(a,oy+6,std::max(1,b-a-1),oh-12,shade(base,10));
     }
     const int left=cx+4+int(layout.scroll*double(inner)/layout.contentWidth());
     const int right=std::min(cx+cw-4,cx+4+int((layout.scroll+cw)*double(inner)/layout.contentWidth()));
     gradient(left,oy+4,std::max(2,right-left),oh-8,shade(metal,20),shade(metal,-12),4);
     box(left,oy+4,std::max(2,right-left),1,accent);
   }
   hit(Overview,-1,0,cx,oy,cw,oh);panelFrame(oy,oh);
 }
 if(layout.bridgeH)box(cx,layout.bridgeY,cw,layout.bridgeH,shade(dark,2));
 if(layout.eqH)box(cx,layout.eqY,cw,layout.eqH,shade(dark,2));
 if(layout.rackHeight)box(cx,layout.rackY,cw,layout.rackHeight,base);
 box(cx,layout.faderTop(),cw,layout.height-layout.faderTop(),base);
 for(int i=layout.first();i<layout.end();++i){
   Channel& c=channels[i];if(!valid(c,project))continue;auto* t=c.tr;
   char layoutName[1024]{};apiTrackString(t,"P_MCP_LAYOUT",layoutName,false);
   stripArtLayout=layoutName[0]?layoutName:defaultArtLayout;

   const int x=layout.x(i),w=layout.channelWidth,fy=layout.faderTop(),h=layout.height;
   bool selected=apiGetVal(t,"I_SELECTED")>.5;
   const COLORREF rackPanel=selected?mixColor(base,accent,.10):base;
   const COLORREF panel=selected?shade(base,7):base;
   box(x,layout.rackY,w-1,layout.rackHeight,rackPanel);
   box(x,fy,w-1,h-fy,panel);hit(Select,i,0,x,fy,w-1,h-fy);
   // Continuous top and bottom panel surfaces, with a dark channel seam.
   box(x+w-1,layout.rackY,1,layout.rackHeight,shade(dark,-5));
   box(x+w-1,fy,1,h-fy,shade(dark,-5));
   if(layout.bridgeH)box(x+w-1,layout.bridgeY,1,layout.bridgeH,shade(base,4));
   if(layout.eqH)box(x+w-1,layout.eqY,1,layout.eqH,shade(base,4));
   box(x+1,layout.rackY,1,layout.rackHeight,shade(rackPanel,12));
   box(x+1,fy,1,h-fy,shade(panel,13));
   drawRack(c,i,x,w);
   if(layout.bridgeH){
     const int y=layout.bridgeY+4,b=layout.bridgeY+layout.bridgeH-5,span=b-y;
     const int n=channelCount(t),mx=x+7,mw=w-14;
     inset(x+4,y-1,w-8,span+3,shade(dark,-3));
     for(int k=0;k<n;++k){
       int a=mx+k*mw/n,e=mx+(k+1)*mw/n;
       box(a,y,std::max(1,e-a-1),span,shade(dark,7));
     }
     for(int db:{0,-12,-24,-36,-48,-60}){
       const int yy=b-(int)std::lround((1.-nuageMeterDepth(db))*span);
       box(mx,yy,mw,1,shade(dark,db==0?65:22));
     }
   }
   if(layout.eqH){
     const int y=layout.eqY+4,hh=layout.eqH-8,ww=w-8;
     const int cl=std::max(x+4,cx),cr=std::min(x+w-4,layout.right());
     if(cr>cl){auto pixels=eqImage(c,ww,hh);
       if(pixels)renderer.addBitmap(pixels,x+4,y,ww,hh,NuageGPU::bounds(cl,y,cr-cl,hh));
     }
     hit(EQEditor,i,0,x+4,y,ww,hh);
   }

   // Panners have a dedicated recessed well instead of a generic flat button.
   const int py=fy+4,ph=28;
   int panfx=surroundPanFX(t);
   if(panfx>=0){
     inset(x+5,py,w-10,ph,dark);
     const int cx=x+w/2,cy=py+ph/2;
     box(cx,py+3,1,ph-6,shade(dark,32));box(x+9,cy,w-18,1,shade(dark,32));
     renderer.addRound(x+9,py+4,w-18,ph-8,3.f,shade(dark,48));
     for(int dx:{-1,1})for(int dy:{-1,1})
       renderer.addEllipse(float(cx+dx*(w/2-15)),float(cy+dy*8),1.5f,shade(dark,72));
     if(apiFXNormalized&&apiFXNumParams&&apiFXNumParams(t,panfx)>4){
       const int px=x+13+(int)(clamp01(apiFXNormalized(t,panfx,3))*(w-26));
       const int sy=py+5+(int)((1.-clamp01(apiFXNormalized(t,panfx,4)))*(ph-10));
       renderer.addEllipse(float(px),float(sy),3.8f,accent,shade(accent,44),1.f);
     }
     label("SUR",x+8,py+1,23,11,9,soft,true,1);
     hit(Surround,i,0,x+5,py,w-10,ph);
   }else{
     const auto p=nativePanState(t);
     auto panControl=[&](int qx,int qw,double pos,Op op,const char* name){
       inset(qx,py,qw,ph,dark);
       const int mid=qx+qw/2,by=py+11;
       if(!art("mcp_panbg.png",qx+4,py+3,qw-8,16))box(qx+6,by,qw-12,2,shade(dark,54));
       box(mid,by-3,1,9,shade(dark,95));
       const int marker=qx+6+(int)((pos+1.)*.5*std::max(0,qw-13));
       auto key=ThemeArt::resolve(stripArtLayout,"mcp_panthumb.png");
       const auto* im=ThemeArt::get(key.c_str());
       if(!im||!art("mcp_panthumb.png",marker-im->w/2,by-im->h/2,im->w,im->h))box(marker-1,by-4,3,10,shade(accent,32));
       char val[20]{};
       if(std::abs(pos)<.005)std::snprintf(val,sizeof(val),"%sC",name);
       else std::snprintf(val,sizeof(val),"%s%c %.0f",name,pos<0?'L':'R',std::abs(pos)*100);
       label(val,qx+3,py+15,qw-6,12,10,ink,true);
       hit(op,i,0,qx,py,qw,ph);
     };
     if(p.mode==6){
       const int half=(w-12)/2;
       panControl(x+5,half,p.first,Pan,"L ");
       panControl(x+7+half,half,p.second,PanRight,"R ");
     }else panControl(x+5,w-10,p.first,Pan,"");
   }
   const int half=(w-12)/2;
   button("M",Mute,i,0,x+4,fy+35,half,22,apiGetVal(t,"B_MUTE")>.5,RGB(202,111,61));
   button("S",Solo,i,0,x+6+half,fy+35,half,22,apiGetVal(t,"I_SOLO")>.5,RGB(204,166,56));

   // Fader taper and PPM have different scales. Keep the fader surface slate,
   // and constrain the dark meter well to the actual peak lanes.
   const int rt=layout.faderRailTop(),rb=layout.faderRailBottom(),count=channelCount(t);
   const auto g=DesktopMixerLayout::strip(w,count);
   const auto capKey=ThemeArt::resolve(stripArtLayout,"mcp_volthumb.png");
   if(auto* im=ThemeArt::get(capKey.c_str())){
     // Keep the actual visible image's proportions and natural size. Only
     // shrink if a narrow strip cannot accommodate it.
     double factor=std::min({1.,double(std::max(1,g.capW))/im->w,double(capH)/im->h});
     int aw=std::max(1,int(std::lround(im->w*factor))),ah=std::max(1,int(std::lround(im->h*factor)));
     capSkins[c.guid]={ThemeArt::raster(capKey.c_str(),aw,ah),aw,ah};
   }
   const int rail=x+g.rail,span=rb-rt;
   inset(rail-3,rt-2,7,span+5,shade(dark,-3));
   box(rail,rt,1,span+1,shade(base,-8));
   art("mcp_volbg.png",rail-4,rt-2,9,span+5);
   const int zero=DesktopMixerLayout::toRail(norm(1.),rt,rb);
   box(rail+4,zero,g.wellX-g.rail-6,1,shade(scaleInk,12));
   int lastLabel=rt-16;
   for(int db:{12,6,0,-6,-12,-18,-24,-36,-48,-60}){
     int y=DesktopMixerLayout::toRail(norm(std::pow(10.,db/20.)),rt,rb);
     if(db!=0&&std::abs(y-zero)<12)continue;
     if(db!=0&&y-lastLabel<11)continue;
     lastLabel=y;
     box(rail+6,y,db==0?7:4,1,db==0?shade(scaleInk,22):scaleInk);
     label(db>0?"+"+std::to_string(db):std::to_string(db),x+g.scaleX,y-7,g.scaleW-2,14,9,db==0?shade(scaleInk,29):scaleInk,false,2);
   }
   inset(x+g.wellX,rt-3,g.wellW,span+7,shade(dark,-4));
   for(int k=0;k<count;++k){
     const int a=x+g.barsX+k*g.barsW/count,b=x+g.barsX+(k+1)*g.barsW/count;
     box(a,rt,std::max(1,b-a-1),span,shade(dark,6));
   }
   // Quiet meter ticks, independent of the nonlinear fader scale.
   int meterLast=rt-16;
   for(int db:{0,-6,-12,-18,-24,-36,-48,-60}){
     const int y=rb-(int)std::lround((1.-nuageMeterDepth(double(db)))*span);
     if(y-meterLast<10)continue;meterLast=y;
     box(x+g.barsX,y,g.barsW,1,shade(dark,db==0?60:20));
     if(g.meterScaleW)label(std::to_string(db),x+g.meterScaleX,y-6,g.meterScaleW,12,9,shade(scaleInk,-7),false,0);
   }
   // Selection is communicated by the meter well outline, not label tint.
   if(selected)renderer.addRound(x+g.wellX-1,rt-4,g.wellW+2,span+9,2.f,mixColor(accent,ink,.2));
   hit(Volume,i,0,x+4,rt-capH/2,g.wellX-5,span+capH+1);

   // Full-width identity row; keep automation and gain above it.
   const int valX=x+5,valW=std::max(30,(w-12)/2),valY=h-73;
   inset(valX,valY,valW,20,shade(base,-18));
   int autoMode=apiGetAutoMode?apiGetAutoMode(t):0;
   static const char* modes[]={"Trim","Read","Touch","Write","Latch","Preview"};
   button(modes[std::clamp(autoMode,0,5)],Mode,i,autoMode,x+7+valW,valY,w-12-valW,20,autoMode>0,RGB(87,150,112));
   const int cell=(w-12)/3;
   button("R",Arm,i,apiGetVal(t,"B_AUTO_RECARM")>.5?2:0,x+4,h-51,cell,22,apiGetVal(t,"I_RECARM")>.5,RGB(196,69,64));
   button("Mon",Monitor,i,(int)apiGetVal(t,"I_RECMON"),x+6+cell,h-51,cell,22,apiGetVal(t,"I_RECMON")>.5,RGB(73,147,190));
   button("FX",FXChain,i,(int)apiGetVal(t,"I_FXEN"),x+8+2*cell,h-51,cell,22,apiFXCount&&apiFXCount(t)>0);
   const int nativeColor=apiGetTrackColor?apiGetTrackColor(t):0;
   const bool custom=(nativeColor&0x1000000)!=0;
   const COLORREF trackColor=custom?COLORREF(nativeColor&0xFFFFFF):mixColor(base,ink,.26);
   const COLORREF nameFill=mixColor(base,trackColor,custom?.45:.22);
   box(x+3,h-27,w-6,24,shade(nameFill,-18));
   gradient(x+4,h-26,w-8,22,shade(nameFill,10),shade(nameFill,-5),4);
   box(x+4,h-26,w-8,3,trackColor);
   const int numW=c.number>=100?26:20;
   box(x+numW+5,h-22,1,16,shade(nameFill,-22));
   label(std::to_string(c.number),x+5,h-22,numW,17,10,contrastInk(nameFill),true);
   label(trackName(t,c.number-1),x+numW+9,h-22,w-numW-14,17,11,contrastInk(nameFill),true,1);
   hit(Select,i,0,x+3,h-27,w-6,24);
 }
 stripArtLayout.clear();
 // Continue the rack bands through unoccupied columns so sections read
 // as whole-console rows, without inventing tracks or hit targets.
 const int start=std::max(cx,layout.x((int)channels.size()));
 if(start<layout.right()){
   for(const auto& section:sections){
     const int y=layout.rackY+section.y-rackScroll;
     if(y<layout.rackY||y+section.headerH>layout.rackBottom())continue;
     gradient(start+3,y+2,layout.right()-start-6,section.headerH-3,shade(metal,-24),shade(base,3),4);
   }
   for(int xx=start;xx<layout.right();xx+=layout.channelWidth){
     if(layout.bridgeH)box(xx,layout.bridgeY+2,1,layout.bridgeH-4,shade(base,2));
     if(layout.eqH)box(xx,layout.eqY+2,1,layout.eqH-4,shade(base,2));
     if(layout.rackHeight)box(xx,layout.rackY+2,1,layout.rackHeight-4,shade(base,-6));
   }
 }
 if(channels.empty())label("No visible mixer tracks",cx+12,layout.faderTop()+24,cw-24,30,14,ink);
 // Mask the partially scrolled edge strips before drawing the fixed panels.
 if(layout.selectorWidth)box(0,DesktopMixerLayout::toolbar,cx,layout.height-DesktopMixerLayout::toolbar,shade(base,-14));
 if(layout.controlWidth)box(layout.right(),DesktopMixerLayout::toolbar,layout.width-layout.right(),layout.height-DesktopMixerLayout::toolbar,shade(base,-14));
 drawSelector();
 panelFrame(layout.bridgeY,layout.bridgeH);panelFrame(layout.eqY,layout.eqH);panelFrame(layout.rackY,layout.rackHeight);
 panelFrame(layout.faderTop(),layout.height-layout.faderTop());
 if(layout.rackHeight){
   gradient(cx,layout.rackBottom(),cw,DesktopMixerLayout::splitter,shade(base,16),shade(dark,-3),4);
   box(cx+cw/2-14,layout.rackBottom()+2,28,1,shade(base,54));
   hit(Splitter,-1,0,cx,layout.rackBottom(),cw,DesktopMixerLayout::splitter);
   if(rackContent>layout.rackHeight){
     const int thumb=std::max(12,layout.rackHeight*layout.rackHeight/rackContent);
     int y=layout.rackY+(layout.rackHeight-thumb)*rackScroll/std::max(1,rackContent-layout.rackHeight);
     box(layout.right()-3,y,2,thumb,shade(metal,8));
   }
 }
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
   const int clipX=std::max(layout.centerX,x),clipW=std::min(layout.right(),x+w)-clipX;
   if(clipW<=0)continue;
   out.clip(clipX,layout.faderTop(),clipW,layout.height-layout.faderTop());
   const int count=channelCount(t);const auto g=DesktopMixerLayout::strip(w,count);
   double vol=surfaceVolume(t);int y=DesktopMixerLayout::toRail(norm(vol),rt,rb);
   // Tactile silver cap, with a dark center index and a short bevel. These
   // are simple live rectangles; the rest of the fader chassis is cached.
   const int capX=x+g.rail-g.capW/2,capY=y-capH/2;
   auto skin=capSkins.find(c.guid);
   if(skin==capSkins.end()||!skin->second.pixels||!out.liveBitmap(skin->second.pixels,x+g.rail-skin->second.w/2,y-skin->second.h/2,skin->second.w,skin->second.h)){
   out.fill(capX+1,capY+2,g.capW,capH,shade(dark,-6));
   out.fill(capX,capY,g.capW,capH,RGB(57,68,78));
   out.fill(capX+1,capY+1,g.capW-2,4,RGB(198,208,214));
   out.fill(capX+1,capY+5,g.capW-2,capH/2-6,RGB(145,160,170));
   out.fill(capX+1,capY+capH/2-1,g.capW-2,2,RGB(61,75,85));
   out.fill(capX+1,capY+capH/2+1,g.capW-2,3,RGB(174,189,198));
   out.fill(capX+1,capY+capH/2+4,g.capW-2,capH/2-6,RGB(109,126,137));
   out.fill(capX+2,capY+2,1,capH-5,RGB(224,231,234));
   }
   liveText(out,dbLabel(vol),x+6,layout.height-72,std::max(30,(w-12)/2)-2,18,11,ink);
   const auto& sample=meterSample(t,count,now);
   for(int k=0;k<count;++k){
     int a=x+g.barsX+k*g.barsW/count,b=x+g.barsX+(k+1)*g.barsW/count;
     const double v=sample.peak[k];double db=v>0&&std::isfinite(v)?20.*std::log10(v):-150.;
     const int px=(int)std::lround((1.-nuageMeterDepth(db))*height);
     const int bar=std::max(1,b-a-1);
     out.peak(a,rb,bar,height,std::clamp(px,0,height));
   }
   out.unclip();
   if(layout.bridgeH){
     const int top=layout.bridgeY+4,bottom=layout.bridgeY+layout.bridgeH-5,mh=bottom-top,mw=w-14;
     out.clip(clipX,layout.bridgeY,clipW,layout.bridgeH);
     for(int k=0;k<count;++k){
       const int a=x+7+k*mw/count,b=x+7+(k+1)*mw/count;
       double v=sample.peak[k],db=v>0.&&std::isfinite(v)?20.*std::log10(v):-150.;
       const int px=(int)std::lround((1.-nuageMeterDepth(db))*mh);
       out.peak(a,bottom,std::max(1,b-a-1),mh,std::clamp(px,0,mh));
     }
     out.unclip();
   }
 }
 for(const auto& gr:liveGR)if(valid(gr.channel,project)){
   const int l=std::max(layout.centerX,gr.x),r=std::min(layout.right(),gr.x+gr.w);
   if(r<=l||gr.y<layout.rackY||gr.y+2>layout.rackBottom())continue;
   const double db=meterGR(gr.channel.tr,gr.role);
   if(db>0){const int size=(int)std::lround(std::clamp(db/24.,0.,1.)*gr.w);
     out.clip(l,gr.y,r-l,2);out.fill(gr.x+gr.w-size,gr.y,size,2,RGB(225,155,72));out.unclip();}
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
// Resolve every edit through the shared native routing / EQ / strip bindings.
static ParamTarget resolveParam(MediaTrack* t,const Hit& h){
 ParamTarget q;
 if(h.rack==RackPre&&h.slot>=0&&h.slot<5){
   q.fx=preControlFX(t,channelPreFX(t),h.slot);q.param=preParam(t,q.fx,preSpecs[h.slot].name);
 }else if(h.rack==RackEQ&&h.slot>=0&&h.slot<4&&h.field>=0&&h.field<3){
   q.fx=channelEQFX(t);q.param=nuageEQParam(t,q.fx,h.slot,h.field==0?"Gain":h.field==1?"Frequency":"Q");
   if(h.field==0&&surfaceReaEQ(t,q.fx)&&(reaActualType(t,q.fx,h.slot)==0||reaActualType(t,q.fx,h.slot)==5))q.param=-1;
 }else if(h.rack==RackStrip&&h.slot>=0&&h.slot<5&&h.field>=0&&h.field<2){
   q.fx=stripModuleFX(t,h.slot);q.param=stripInlineParam(t,q.fx,h.slot,h.field!=0);
   q.profile=stripInlineProfile(t,h.slot,h.field!=0);
 }else if(h.rack==RackSends||h.rack==RackCues){
   q.send=true;q.pan=h.field!=0;q.logical=logicalRouteSlot(h.rack,h.slot);
   q.param=nuageRouteSend(t,q.logical);
   if(!auxSendValid(t,q.param))q.param=-1;
 }
 return q;
}
static bool paramValid(const ParamTarget& q){return q.param>=0&&(q.send||q.fx>=0)&&apiFXNormalized;}
static double paramValue(MediaTrack* t,const ParamTarget& q){
 if(q.send)return sendRead(t,q.logical,q.pan).norm;
 const double raw=clamp01(apiFXNormalized(t,q.fx,q.param));
 return q.profile?StripXML::displayPosition(raw,q.profile):raw;
}
static void writeParam(MediaTrack* t,const ParamTarget& q,double value,bool absolute=false){
 if(!paramValid(q))return;value=clamp01(value);
 if(q.send){sendSetNormalized(t,q.logical,q.pan,value);return;}
 const double native=q.profile?StripXML::nativePosition(value,q.profile):value;
 if(qFXWrite(t,q.fx,q.param,native,absolute,q.profile))qFXGestureTouch(t,q.fx,q.param);
}
static void stepParam(MediaTrack* t,const Hit& h,int delta){
 const auto q=resolveParam(t,h);if(!paramValid(q)||!delta)return;
 const double before=paramValue(t,q);
 if(q.profile&&!q.send){
   const double raw=apiFXNormalized(t,q.fx,q.param);const auto value=stripStep(raw,delta,q.profile);
   if(qFXWrite(t,q.fx,q.param,value,false,q.profile,delta,false))qFXGestureTouch(t,q.fx,q.param);
 }else if(h.rack==RackPre&&(h.slot==2||h.slot==3))writeParam(t,q,std::clamp((int)std::lround(before*4)+delta,0,4)/4.);
 else{
   const double step=q.send?(q.pan?.02:.5/102.):h.rack==RackPre&&h.slot==4?.5/48.:
      h.rack==RackEQ&&h.field==0?.5/48.:.01;
   writeParam(t,q,before+delta*step);
 }
 redrawNuageRacks();
}
static void startParam(Channel c,const Hit& h,int x,int y,bool dbl){
 if(!valid(c,project))return;
 const auto q=resolveParam(c.tr,h);if(!paramValid(q))return;
 if(dbl){
   if(q.send)writeParam(c.tr,q,q.pan?.5:90./102.,true);
   else if((h.rack==RackPre&&h.slot==4)||(h.rack==RackEQ&&h.field==0))writeParam(c.tr,q,.5,true);
   else if(q.fx>=0&&apiFXShow)apiFXShow(c.tr,q.fx,3);
   return;
 }
 if(h.rack==RackPre&&(h.slot==2||h.slot==3)){
   const int next=((int)std::lround(paramValue(c.tr,q)*4)+1)%5;writeParam(c.tr,q,next/4.,true);return;
 }
 if(!q.send&&q.profile&&q.profile->kind=="toggle"){writeParam(c.tr,q,paramValue(c.tr,q)>.5?0.:1.,true);return;}
 if(q.send){
   auto* dest=nuageSendDest(c.tr,q.param);paramDest=focusGuid(dest);if(paramDest.empty())return;
 }else{
   const GUID* id=apiFXGUID?apiFXGUID(c.tr,q.fx):nullptr;if(!id)return;paramGuid=*id;
 }
 paramId=q.param;paramHit=h;paramStart=paramValue(c.tr,q);paramStartX=x;paramStartY=y;
 dragChannel=c;dragProject=project;drag=ParamDrag;SetCapture(window);
}
static bool moveParam(int x,int y){
 if(!valid(dragChannel,dragProject))return false;
 auto* t=dragChannel.tr;const auto q=resolveParam(t,paramHit);
 if(!paramValid(q)||q.param!=paramId)return false;
 if(q.send){if(focusGuid(nuageSendDest(t,q.param))!=paramDest)return false;}
 else{const GUID* id=apiFXGUID?apiFXGUID(t,q.fx):nullptr;if(!id||std::memcmp(id,&paramGuid,sizeof(GUID)))return false;}
 // Horizontal and vertical drags are both relative to the starting
 // value; fine adjustment is available with Alt, rack scrolling with Shift.
 const double delta=double((x-paramStartX)-(y-paramStartY))/((GetKeyState(VK_MENU)&0x8000)?750.:150.);
 if(delta!=0.||std::abs(paramValue(t,q)-paramStart)>1e-7)writeParam(t,q,paramStart+delta);
 redrawNuageRacks();invalidate();return true;
}
static void cycleEQType(MediaTrack* t,int band){
 const int fx=channelEQFX(t),p=nuageEQParam(t,fx,band,"Type");
 if(p<0||!apiFXNormalized)return;
 qFXWrite(t,fx,p,((int)std::lround(clamp01(apiFXNormalized(t,fx,p))*2)+1)%3/2.,true);
}
static void insertPopup(Channel c,int slot,bool /*context*/){
 if(!valid(c,project))return;
 auto* t=c.tr;const int fx=insertFX(t,slot);const bool exists=fx>=0;
 GUID original{};bool hasId=false;
 if(exists){const GUID* g=apiFXGUID?apiFXGUID(t,fx):nullptr;if(g){original=*g;hasId=true;}}
 HMENU m=CreatePopupMenu();if(!m)return;
 if(exists){
   AppendMenuA(m,MF_STRING,1,"Open editor");
   AppendMenuA(m,MF_STRING,2,"Bypass / enable");
   if(!insertProtected(t,fx)&&hasId)AppendMenuA(m,MF_STRING,3,"Remove plug-in");
   AppendMenuA(m,MF_SEPARATOR,0,nullptr);
 }
 AppendMenuA(m,MF_STRING,4,"Open FX chain");
 std::vector<std::string> fxNames;
 if(apiEnumFX&&apiFXAdd&&(!exists||(!insertProtected(t,fx)&&hasId))){
   HMENU plugs=CreatePopupMenu();
   if(plugs){
     std::map<std::string,std::vector<std::string>> kinds;
     for(int i=0;i<16384;++i){const char* name=nullptr,*ident=nullptr;if(!apiEnumFX(i,&name,&ident))break;
       if(!name||!*name)continue;std::string n(name);const auto colon=n.find(':');
       kinds[colon!=std::string::npos&&colon<12?n.substr(0,colon):"Other"].push_back(std::move(n));
     }
     for(auto& kind:kinds){
       std::sort(kind.second.begin(),kind.second.end());
       HMENU sub=CreatePopupMenu();if(!sub)continue;
       // Native menus are split into manageable submenus for large VST lists.
       for(size_t first=0;first<kind.second.size();first+=40){
         HMENU page=kind.second.size()>40?CreatePopupMenu():sub;if(!page)continue;
         size_t end=std::min(kind.second.size(),first+40);
         for(size_t j=first;j<end;++j){fxNames.push_back(kind.second[j]);AppendMenuA(page,MF_STRING,100+fxNames.size()-1,kind.second[j].c_str());}
         if(page!=sub){std::string title=std::to_string(first+1)+"-"+std::to_string(end);AppendMenuA(sub,MF_POPUP,(UINT_PTR)page,title.c_str());}
       }
       AppendMenuA(plugs,MF_POPUP,(UINT_PTR)sub,kind.first.c_str());
     }
     AppendMenuA(m,MF_POPUP,(UINT_PTR)plugs,exists?"Replace plug-in":"Add plug-in");
   }
 }
 auto* p=project;int choice=menu(m);if(!choice||!valid(c,p))return;
 const int now=insertFX(t,slot);
 if(exists){const GUID* g=now>=0&&apiFXGUID?apiFXGUID(t,now):nullptr;if(!g||!hasId||std::memcmp(g,&original,sizeof(GUID)))return;}
 else if(now>=0)return;
 if(choice==1)openInsertEditor(t,slot);else if(choice==2)toggleInsert(t,slot);else if(choice==3)removeInsert(t,slot);
 else if(choice==4&&apiFXShow)apiFXShow(t,0,1);
 else if(choice>=100&&choice-100<(int)fxNames.size()){
   if(exists)replaceInsert(t,slot,fxNames[choice-100]);else addInsert(t,slot,fxNames[choice-100]);
 }
 invalidate();
}
static void editRack(Channel c,int rack,int slot,bool power){
 if(!valid(c,project))return;
 auto* t=c.tr;
 if(rack==RackInserts){
   int fx=insertFX(t,slot);
   if(power)toggleInsert(t,slot);
   else if(fx>=0)openInsertEditor(t,slot);
   else insertPopup(c,slot,false);
 }else if(rack==RackRouting||rack==RackSends||rack==RackCues){
   if(rack==RackRouting&&slot==0){if(!power)inputMenu(c);}
   else if(power)toggleRouteMute(t,logicalRouteSlot(rack,slot));
   else routeMenu(c,logicalRouteSlot(rack,slot));
 }else if(rack==RackPre){
   const int fx=preControlFX(t,channelPreFX(t),slot);
   if(slot==5){if(apiSetVal){const double v=apiGetVal(t,"B_PHASE")>.5?0.:1.;apiSetVal(t,"B_PHASE",v);for(auto* peer:qStructuralTargets(t))if(routeValid(peer))apiSetVal(peer,"B_PHASE",v);}}
   else if(power&&slot<2){const int p=preParam(t,fx,preSpecs[slot].press);if(p>=0&&apiFXNormalized)qFXWrite(t,fx,p,apiFXNormalized(t,fx,p)>.5?0.:1.,true);}
   else if(fx>=0&&apiFXShow)apiFXShow(t,fx,3);
 }else if(rack==RackEQ){
   int fx=channelEQFX(t);
   if(power&&fx>=0){int p=nuageEQParam(t,fx,slot,"Enabled");if(p>=0)qFXWrite(t,fx,p,nuageEQBandOn(t,fx,slot)?0.:1.,true);}
   else if(fx>=0&&apiFXShow)apiFXShow(t,fx,3);
 }else if(rack==RackStrip){
   const int role=slot,fx=role==5?channelEQFX(t):stripModuleFX(t,role);
   if(power&&role!=5)toggleStrip(t,role);
   else if(power&&role==5&&fx>=0){const bool on=nuageEQGlobalOn(t,fx);if(!surfaceReaEQ(t,fx)){const int p=preParam(t,fx,"EQ Enabled");if(p>=0)qFXWrite(t,fx,p,on?0.:1.,true);}}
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
 if(layout.centerWidth<=0)return;
 scrollTo((int)std::lround(std::clamp(double(x-layout.centerX)/layout.centerWidth,0.,1.)*layout.contentWidth()-layout.centerWidth*.5));
}
static void optionsMenu(){
 HMENU m=CreatePopupMenu();if(!m)return;
 static const char* names[]={"Channel overview","Meter bridge","EQ curves","Channel racks","Channel selector","Control Room / Meter"};
 for(int i=0;i<6;++i)AppendMenuA(m,MF_STRING|((zones&(1u<<i))?MF_CHECKED:MF_UNCHECKED),i+1,names[i]);
 AppendMenuA(m,MF_SEPARATOR,0,nullptr);AppendMenuA(m,MF_STRING,10,"Show all sections");
 std::string artStatus=ThemeArt::images.empty()?"Theme artwork: unavailable":"Theme artwork: "+ThemeArt::loaded.filename().u8string()+" ("+std::to_string(ThemeArt::images.size())+" images)";
 AppendMenuA(m,MF_STRING|MF_GRAYED,0,artStatus.c_str());
 AppendMenuA(m,MF_STRING,11,"Reload theme artwork");
 int id=menu(m);if(id>=1&&id<=6)zones^=1u<<(id-1);else if(id==10)zones=DesktopMixerLayout::allZones;else if(id==11){ThemeArt::checked=0;ThemeArt::signature.clear();ThemeArt::refresh();}
 if(zones&DesktopMixerLayout::Racks&&rackHeight<DesktopMixerLayout::rackHeader)rackHeight=260;
 refreshLayout();invalidate();
}
static void racksMenu(){
 HMENU m=CreatePopupMenu();if(!m)return;
 AppendMenuA(m,MF_STRING,1,"Expand all visible racks");AppendMenuA(m,MF_STRING,2,"Collapse all racks");
 AppendMenuA(m,MF_SEPARATOR,0,nullptr);
 for(int i=0;i<consoleRackCount;++i)AppendMenuA(m,MF_STRING|((visibleRacks&(1u<<i))?MF_CHECKED:MF_UNCHECKED),10+i,consoleRackNames[i]);
 int id=menu(m);
 if(id==1)expandedRacks=visibleRacks;else if(id==2){expandedRacks=0;rackScroll=0;}
 else if(id>=10&&id<10+consoleRackCount)visibleRacks^=1u<<(id-10);
 if(id){zones|=DesktopMixerLayout::Racks;if(rackHeight<DesktopMixerLayout::rackHeader)rackHeight=260;refreshLayout();invalidate();}
}
static void visibilityChanged(){
 if(channelViewAdjustWindows)channelViewAdjustWindows(false);
 if(apiJogUpdateArrange)apiJogUpdateArrange();
 g_lastMixerMapScan=0;forgetChannelAgents();scan(true);redrawNuageRacks();invalidate();
}
static void sidebarClick(const Hit& h){
 if(!apiSetVal||project!=wheelProject())return;
 if(h.op==ShowAll){
  if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(project);
  for(const auto& c:allChannels)if(valid(c,project)&&!channelNativeVisible(c.tr))apiSetVal(c.tr,"B_SHOWINMIXER",1.);
  if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(project,"ReaNuage: Show mixer channels",-1);
  visibilityChanged();return;
 }
 if(h.channel<0||h.channel>=(int)allChannels.size())return;
 Channel c=allChannels[h.channel];if(!valid(c,project))return;
 if(h.op==VisibilityToggle){
   if(apiUndoBegin&&apiUndoEnd)apiUndoBegin(project);
   apiSetVal(c.tr,"B_SHOWINMIXER",channelNativeVisible(c.tr)?0.:1.);
   if(apiUndoBegin&&apiUndoEnd)apiUndoEnd(project,"ReaNuage: Change mixer visibility",-1);
   visibilityChanged();return;
 }
 auto it=std::find_if(channels.begin(),channels.end(),[&](const Channel& q){return q.guid==c.guid;});
 if(it!=channels.end()){
   int i=int(it-channels.begin());selectChannel(i);
   if(layout.x(i)<layout.centerX||layout.x(i)+layout.channelWidth>layout.right())
     scrollTo(i*layout.channelWidth);
 }else if(apiSetOnlySelected){apiSetOnlySelected(c.tr);g_primarySelection.set(c.tr);redrawNuageRacks();invalidate();}
}
static void click(int x,int y,bool doubleClick=false){
 if(!graphicsReady||project!=wheelProject()){invalidate();return;}
 Hit h=hitAt(x,y);
 if(h.op==Overview){drag=OverviewDrag;SetCapture(window);overviewAt(x);return;}
 if(h.op==Splitter){drag=SplitDrag;dragStartY=y;dragStartRack=layout.rackHeight;SetCapture(window);return;}
 if(h.op==WidthMinus||h.op==WidthPlus){columnWidth=std::clamp(columnWidth+(h.op==WidthPlus?12:-12),DesktopMixerLayout::minWidth,DesktopMixerLayout::maxWidth);refreshLayout();invalidate();return;}
 if(h.op==LayoutMenu){optionsMenu();return;}
 if(h.op==RackMenu){racksMenu();return;}
 if(h.op==RackToggle&&h.rack>=0&&h.rack<consoleRackCount){expandedRacks^=1u<<h.rack;refreshLayout();invalidate();return;}
 if(h.op==ShowAll||h.op==VisibilityToggle||h.op==VisibilitySelect){sidebarClick(h);return;}
 if(h.op==ToggleQ){qLinkAction(0);invalidate();return;}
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
   dragOffset=std::abs(y-current)<=capH/2+2?y-current:0;
   drag=FaderDrag;SetCapture(window);
   if(std::abs(y-current)>capH/2+2){dragMoved=true;setDragVolume(gain(DesktopMixerLayout::fromRail(y,layout.faderRailTop(),layout.faderRailBottom())),false);}
   break;}
 case Pan:case PanRight:{
   auto ctrl=nativePanControl(t,0,h.op==PanRight?1:0);
   if(ctrl!=NativeNone){double v=doubleClick||(GetKeyState(VK_CONTROL)&0x8000)?nativePanDefault(ctrl):std::clamp(2.*(x-h.sourceX)/std::max(1,h.sourceW)-1.,-1.,1.);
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
 case RackParam:startParam(c,h,x,y,doubleClick);break;
 case RackPrePost:toggleSendPre(t,logicalRouteSlot(h.rack,h.slot));break;
 case RackType:cycleEQType(t,h.slot);break;
 case RackEdit:editRack(c,h.rack,h.slot,false);break;
 case RackPower:editRack(c,h.rack,h.slot,true);break;
 case EQEditor:{int fx=channelEQFX(t);if(fx<0)fx=channelPreFX(t);if(fx>=0&&apiFXShow)apiFXShow(t,fx,3);break;}
 default:break;
 }
 redrawNuageRacks();invalidate();
}
static void save(){
 if(!window)return;WINDOWPLACEMENT wp{};wp.length=sizeof(wp);if(!GetWindowPlacement(window,&wp))return;
 const auto ini=windowSettingsPath();auto put=[&](const char* key,int v){std::string s=std::to_string(v);WritePrivateProfileStringA("DesktopMixer",key,s.c_str(),ini.c_str());};
 put("Left",wp.rcNormalPosition.left);put("Top",wp.rcNormalPosition.top);put("Width",wp.rcNormalPosition.right-wp.rcNormalPosition.left);
 put("Height",wp.rcNormalPosition.bottom-wp.rcNormalPosition.top);put("ColumnWidth",columnWidth);put("RackHeight",rackHeight);put("Zones2",(int)zones);put("ExpandedRacks2",(int)expandedRacks);put("VisibleRacks2",(int)visibleRacks);put("Maximized",IsZoomed(window)?1:0);
}
static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
 switch(msg){
 case WM_GETMINMAXINFO:{auto* mm=reinterpret_cast<MINMAXINFO*>(lp);mm->ptMinTrackSize.x=720;mm->ptMinTrackSize.y=400;return 0;}
 case WM_ERASEBKGND:return 1;
 case WM_SIZE:if(window==hwnd){endDrag();refreshLayout();renderer.reset();invalidate();}return 0;
 case WM_TIMER:
   if(wp==timerId&&visible()){
     if((drag==FaderDrag||drag==ParamDrag)&&!valid(dragChannel,dragProject))endDrag();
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
   switch(LOWORD(wp)){case SB_LINELEFT:v-=columnWidth;break;case SB_LINERIGHT:v+=columnWidth;break;case SB_PAGELEFT:v-=layout.centerWidth;break;case SB_PAGERIGHT:v+=layout.centerWidth;break;case SB_THUMBTRACK:case SB_THUMBPOSITION:v=si.nTrackPos;break;case SB_LEFT:v=0;break;case SB_RIGHT:v=layout.maxScroll();break;}
   scrollTo(v);return 0;}
 case WM_MOUSEHWHEEL:scrollTo(scroll+(short)HIWORD(wp)*columnWidth/WHEEL_DELTA);return 0;
 case WM_MOUSEWHEEL:{
   POINT pt{(short)LOWORD(lp),(short)HIWORD(lp)};ScreenToClient(hwnd,&pt);int delta=(short)HIWORD(wp)/WHEEL_DELTA;
   if(!delta)return 0;
   const Hit ph=hitAt(pt.x,pt.y);
   if(!(GetKeyState(VK_SHIFT)&0x8000)&&!(GetKeyState(VK_CONTROL)&0x8000)&&ph.op==RackParam&&ph.channel>=0&&ph.channel<(int)channels.size()&&valid(channels[ph.channel],project)){
     stepParam(channels[ph.channel].tr,ph,delta);invalidate();return 0;
   }
   if(GetKeyState(VK_CONTROL)&0x8000){columnWidth=std::clamp(columnWidth+delta*10,DesktopMixerLayout::minWidth,DesktopMixerLayout::maxWidth);refreshLayout();invalidate();}
   else if(pt.x<layout.selectorWidth&&pt.y>=DesktopMixerLayout::toolbar){selectorScroll=std::clamp(selectorScroll-delta*3,0,std::max(0,(int)allChannels.size()-std::max(1,(layout.height-DesktopMixerLayout::toolbar-36)/22)));invalidate();}
   else if(pt.x>=layout.centerX&&pt.x<layout.right()&&pt.y>=layout.rackY&&pt.y<layout.rackBottom()){
     rackScroll=std::clamp(rackScroll-delta*rowH,0,std::max(0,rackContent-layout.rackHeight));invalidate();
   }else scrollTo(scroll-delta*columnWidth);
   return 0;}
 case WM_LBUTTONDOWN:click((short)LOWORD(lp),(short)HIWORD(lp));return 0;
 case WM_LBUTTONDBLCLK:click((short)LOWORD(lp),(short)HIWORD(lp),true);return 0;
 case WM_MOUSEMOVE:
   if(GetCapture()==hwnd){
     int x=(short)LOWORD(lp),y=(short)HIWORD(lp);
     if(drag==FaderDrag&&valid(dragChannel,dragProject)){dragMoved=true;setDragVolume(gain(DesktopMixerLayout::fromRail(y-dragOffset,layout.faderRailTop(),layout.faderRailBottom())),false);InvalidateRect(hwnd,nullptr,FALSE);}
     else if(drag==ParamDrag){if(!moveParam(x,y))endDrag();}
     else if(drag==SplitDrag){const int limit=std::max(0,layout.height-layout.rackY-DesktopMixerLayout::splitter-DesktopMixerLayout::minFader);rackHeight=std::clamp(dragStartRack+y-dragStartY,std::min(limit,DesktopMixerLayout::rackHeader),limit);refreshLayout();invalidate();}
     else if(drag==OverviewDrag)overviewAt(x);
   }return 0;
 case WM_LBUTTONUP:case WM_CANCELMODE:case WM_CAPTURECHANGED:endDrag();invalidate();return 0;
 case WM_RBUTTONUP:{
   if(graphicsReady&&project==wheelProject()){
     Hit h=hitAt((short)LOWORD(lp),(short)HIWORD(lp));
     if(h.channel>=0&&h.channel<(int)channels.size()&&valid(channels[h.channel],project)){
       auto* t=channels[h.channel].tr;
       if((h.op==Pan||h.op==PanRight)&&nativePanModeAvailable(t))toggleNativePanMode(t);
       else if(h.op==RackEdit&&h.rack==RackInserts)insertPopup(channels[h.channel],h.slot,true);
       else if(h.op==RackParam){ParamTarget q=resolveParam(t,h);if(!q.send&&q.fx>=0&&apiFXShow)apiFXShow(t,q.fx,3);}
     }
   }invalidate();return 0;}
 case WM_CLOSE:close();return 0;
 case WM_DESTROY:CRPanel::detach(hwnd);endDrag();KillTimer(hwnd,timerId);renderer.reset();hits.clear();channels.clear();allChannels.clear();eqBitmaps.clear();capSkins.clear();stripArtLayout.clear();liveGR.clear();project=nullptr;graphicsReady=false;window=nullptr;return 0;
 }
 return DefWindowProcA(hwnd,msg,wp,lp);
}
static void close(){if(window){save();endDrag();CRPanel::detach(window);DestroyWindow(window);}}
static bool open(){return window!=nullptr;}
static void show(){
 if(window){close();return;}if(!g_host)return;
 uiVolume=(decltype(uiVolume))g_host->GetFunc("SetTrackUIVolume");
 uiRecArm=(decltype(uiRecArm))g_host->GetFunc("SetTrackUIRecArm");
 uiMonitor=(decltype(uiMonitor))g_host->GetFunc("SetTrackUIInputMonitor");
 if(!apiValidatePtr2||!apiTrackString||!uiVolume)return;
 ThemeArt::resourcePath=apiResourcePath;
 ThemeArt::getLayout=(decltype(ThemeArt::getLayout))g_host->GetFunc("ThemeLayout_GetLayout");
 ThemeArt::checked=0;ThemeArt::refresh();
 WNDCLASSA wc{};wc.style=CS_DBLCLKS;wc.lpfnWndProc=proc;wc.hInstance=g_dll;wc.lpszClassName="ReaNuageDesktopMixer";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
 if(!RegisterClassA(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return;
 auto ini=windowSettingsPath();auto get=[&](const char* key,int fallback){return (int)GetPrivateProfileIntA("DesktopMixer",key,fallback,ini.c_str());};
 int x=get("Left",100),y=get("Top",100),w=std::clamp(get("Width",1150),720,8192),h=std::clamp(get("Height",760),400,8192);
 RECT r{(LONG)x,(LONG)y,(LONG)(x+w),(LONG)(y+h)};if(!MonitorFromRect(&r,MONITOR_DEFAULTTONULL)){x=CW_USEDEFAULT;y=CW_USEDEFAULT;}
 columnWidth=std::clamp(get("ColumnWidth",126),DesktopMixerLayout::minWidth,DesktopMixerLayout::maxWidth);
 rackHeight=std::clamp(get("RackHeight",260),DesktopMixerLayout::rackHeader,4096);
 zones=(unsigned)get("Zones2",DesktopMixerLayout::allZones)&DesktopMixerLayout::allZones;
 expandedRacks=(unsigned)get("ExpandedRacks2",0)&allRacks;
 visibleRacks=(unsigned)get("VisibleRacks2",allRacks)&allRacks;
 scroll=rackScroll=selectorScroll=0;lastScan=lastScene=0;dirty=true;paletteRevision=~0ULL;
 window=CreateWindowExA(0,wc.lpszClassName,"ReaNuage Desktop Mixer (Experimental)",WS_OVERLAPPEDWINDOW|WS_HSCROLL|WS_CLIPCHILDREN,x,y,w,h,g_host->hwnd_main,nullptr,g_dll,nullptr);
 if(!window)return;
 scan(true);refreshLayout();ShowWindow(window,get("Maximized",0)?SW_SHOWMAXIMIZED:SW_SHOW);SetTimer(window,timerId,16,nullptr);InvalidateRect(window,nullptr,FALSE);
}
}


