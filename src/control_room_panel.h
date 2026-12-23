#pragma once
// Native dockable Control Room. Shares the existing CR backend; no routing is
// created or cloned here. Included after MasterMFD so its talkback gate is shared.
namespace CRPanel {
static HWND window=nullptr,embeddedParent=nullptr,compact=nullptr;
static bool compactDocked=false,forceEvoPanel=false;static int evoDest=0;
static bool closing=false,docked=false,meters=false,loudness=false,shortTerm=false,meterControls=true,holdingTalk=false;
static int expanded=0,scroll=0,contentHeight=0,dragDest=-1,dragY=0;
static double dragNorm=0.;
static ReaProject* dragProject=nullptr;
static ReaProject* paintProject=nullptr;
static std::string dragGuid,status;
static ULONGLONG statusUntil=0;
static void (*dockAdd)(HWND,const char*,int,bool)=nullptr;
static void (*dockAddEx)(HWND,const char*,const char*,bool)=nullptr;
static void (*dockRemove)(HWND)=nullptr;
static int (*dockChild)(HWND,bool*)=nullptr;
static constexpr const char* ident="ReaNuage_ControlRoomPanel";
static constexpr int header=34;
enum Op { ViewCR=1,ViewMeter,PagePeak,PageLUFS,ResetPeaks,OpenSetup,MeterControls,LufsMomentary,LufsShortTerm,ResetLufs,
          Expand=20, Volume=100,Mute=110,Destination=120,Mix=160,External=170,
          Sum=180,Monitor=190,Fold=200,Speaker=210,SpeakerGroup=230,ClearSpeaker=235,
          Dim=240,Reference=241,SetReference=242,MuteAll=243,Talk=244,MicMute=245,
          TalkDest=250,TalkGain=260,Click=270,ClickGain=271,ClickDest=280,ClickDestGain=290,
          OpenFX=300, EvoSource=400, EvoTarget=430, EvoSetup=431 };
struct Hit{RECT rc;int op;bool enabled;};
static std::vector<Hit> hits;
static HDC buffer=nullptr;static HBITMAP bitmap=nullptr;static HGDIOBJ oldBitmap=nullptr;
static int bufferW=0,bufferH=0;
static void freeBuffer(){
 if(buffer){if(oldBitmap)SelectObject(buffer,oldBitmap);if(bitmap)DeleteObject(bitmap);DeleteDC(buffer);}
 buffer=nullptr;bitmap=nullptr;oldBitmap=nullptr;bufferW=bufferH=0;
}
static bool ensureBuffer(HDC dc,int w,int h){
 if(buffer&&w==bufferW&&h==bufferH)return true;
 freeBuffer();buffer=CreateCompatibleDC(dc);if(!buffer)return false;
 bitmap=CreateCompatibleBitmap(dc,w,h);if(!bitmap){freeBuffer();return false;}
 oldBitmap=SelectObject(buffer,bitmap);bufferW=w;bufferH=h;return true;
}
static COLORREF base(){return themeColor("col_main_bg2",rgb(52,57,63));}
static COLORREF fg(){return contrastInk(base());}
static COLORREF edge(){return mixColor(base(),fg(),.25);}
static COLORREF accent(){return themeColor("col_env7",rgb(47,119,191));}
static const char* destName(int d){static const char* n[]={"Main","Phones","Studio 1","Studio 2","Studio 3","Studio 4"};return d>=0&&d<6?n[d]:"";}
static void notice(const char* text){status=text;statusUntil=GetTickCount64()+3000;}
static void changed(bool ok){if(!ok)notice("Check Control Room configuration");else status.clear();redrawNuageRacks();if(window)InvalidateRect(window,nullptr,FALSE);}
static bool ready(){return (!forceEvoPanel||CRNative::evo())&&CRSources::ready()&&CRLevels::ready();}
static bool visible(){return window&&IsWindow(window)&&IsWindowVisible(window)&&!IsIconic(window)&&(!embeddedParent||!IsIconic(embeddedParent));}
static void save(){
 if(!window)return;
 auto path=windowSettingsPath();
 auto set=[&](const char* key,int v){auto a=std::to_string(v);WritePrivateProfileStringA("ControlRoomPanel",key,a.c_str(),path.c_str());};
 set("Meter",meters);set("Loudness",loudness);set("ShortTerm",shortTerm);set("MeterControls",meterControls);set("Expanded",expanded);
 bool floating=false;
 if(!embeddedParent&&(!dockChild||dockChild(window,&floating)<0)){
  RECT r{};if(GetWindowRect(window,&r)){set("Left",r.left);set("Top",r.top);set("Width",r.right-r.left);set("Height",r.bottom-r.top);}
 }
}
// Match the MixConsole's theme-derived silver rack face, preserving
// the existing active-state colours and dark disabled controls.
static void button(HDC dc,int x,int y,int w,int h,const std::string& name,int op,bool on=false,bool enabled=true,COLORREF tint=0){
 if(w<1||h<1)return;
 const auto head=nuageHeader(base());
 const auto c=enabled?(on?(tint?tint:accent()):shade(head,-3)):shade(base(),-12);
 const COLORREF top=shade(c,enabled?13:3),bottom=shade(c,enabled?-12:-5);
 rect(dc,x,y,w,h,shade(c,-32));
 if(w>2&&h>2)nuageGradient(dc,x+1,y+1,w-2,h-2,top,bottom);
 if(w>=5&&h>=5){
  line(dc,x+1,y+1,x+w-2,y+1,shade(top,12));
  line(dc,x+1,y+h-2,x+w-2,y+h-2,shade(bottom,-12));
 }
 label(dc,name,x+3,y,w-6,h,12,enabled?contrastInk(c):mixColor(base(),fg(),.38),true,on);
 if(op)hits.push_back({{x,y,x+w,y+h},op,enabled});
}
static void title(HDC dc,int x,int y,int w,const std::string& name){
 const auto head=nuageHeader(base());
 consoleRackHeader(dc,x,y,w,22,head,false);
 label(dc,name,x+6,y,w-12,22,12,contrastInk(head),false,true);
}
static void rowButtons(HDC dc,int x,int y,int w,const std::vector<std::string>& names,int first,const std::vector<bool>& on,const std::vector<bool>& enabled){
 const int n=(int)names.size();if(!n)return;
 for(int i=0;i<n;++i){int l=x+i*w/n,r=x+(i+1)*w/n;button(dc,l,y,r-l-2,24,names[i],first+i,i<(int)on.size()&&on[i],i<(int)enabled.size()&&enabled[i]);}
}
static void section(HDC dc,int x,int& y,int w,int sec,const char* name){
 const bool open=expanded==sec;
 const auto head=nuageHeader(base());
 consoleRackHeader(dc,x,y,w,25,head,open);
 const auto ink=contrastInk(head);
 const auto lamp=open?mixColor(head,accent(),.65):mixColor(head,contrastInk(ink),.65);
 auto brush=SelectObject(dc,cachedBrush(lamp));auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
 Ellipse(dc,x+6,y+8,x+15,y+17);SelectObject(dc,pen);SelectObject(dc,brush);
 label(dc,std::string(open?"-  ":"+  ")+name,x+19,y,w-23,25,12,ink,false,true);
 hits.push_back({{x,y,x+w,y+25},Expand+sec,true});y+=29;
}
static int nchan(MediaTrack* t){return t&&apiGetVal?std::clamp((int)apiGetVal(t,"I_NCHAN"),1,128):0;}
static double peak(MediaTrack* t,int c){double v=t&&apiGetTrackUIPeak?apiGetTrackUIPeak(t,c):0.;return std::isfinite(v)?std::max(0.,v):0.;}
static double peakDB(double v){return v>0.?20.*std::log10(v):-120.;}
static std::string dbText(double db){if(db<=-119.)return "-inf";char s[32]{};snprintf(s,sizeof(s),"%.1f dB",db);return s;}
static COLORREF topColor(){return themeColor("col_vutop",rgb(255,119,9));}
static COLORREF bottomColor(){return themeColor("col_vubot",rgb(166,72,0));}
static COLORREF clipColor(){return themeColor("col_vuclip",rgb(199,39,27));}
static void drawMini(HDC dc,MediaTrack* t,int x,int y,int w,int h){
 const int n=nchan(t);consoleSlot(dc,x,y,w,h,rgb(12,15,18),edge(),2);
 if(!apiGetTrackUIPeak||!n)return;
 for(int c=0;c<n;++c){
  int a=x+2+c*(w-4)/n,b=x+2+(c+1)*(w-4)/n;
  if(b<=a)continue;
  double v=peakDB(peak(t,c));int hh=(int)std::lround(std::clamp((v+60.)/60.,0.,1.)*(h-4));
  if(hh>0)rect(dc,a,y+h-2-hh,std::max(1,b-a-1),hh,v>=0?clipColor():topColor());
 }
}
static void destination(HDC dc,int x,int& y,int w,int d,bool good){
 title(dc,x,y,w,destName(d));y+=24;
 const bool route=good&&CRSources::receives(d).valid;
 int selected=good?CRSources::selected(d):-3;
 std::vector<std::string> names={"Mix","Ext","C1","C2","C3","C4"};std::vector<bool> on,en;
 for(int i=0;i<6;++i){on.push_back(selected==i);en.push_back(route&&(i==0?(CRSources::sum()||CRSources::activeCount(false)<=1):i==1?CRSources::activeCount(true)<=1:true));}
 rowButtons(dc,x,y,w,names,Destination+d*6,on,en);y+=28;
 const int kw=std::max(44,std::min(75,w/3)),kr=std::min(29,kw/2-3),cy=y+kr+4;
 const bool level=good&&CRLevels::track(d);
 paintStripKnob(dc,x+kw/2,cy,kr,level?CRLevels::norm(d):0.,base(),d==0?rgb(153,66,62):rgb(62,142,82));
 hits.push_back({{x,y,x+kw,y+2*kr+24},Volume+d,level});
 label(dc,level?CRLevels::levelText(d):"--",x,y+2*kr+5,kw,18,12,fg(),true,true);
 const int bx=x+kw+4,bw=std::max(1,w-kw-4),meterW=std::min(44,bw/3),ctlW=std::max(1,bw-meterW-4);
 button(dc,bx,y,ctlW,24,"Mute",Mute+d,level&&CRLevels::muted(d),level,rgb(153,66,62));
 if(d==0){
  const bool dim=good&&CRLevels::dimFX()>=0&&CRLevels::fxReady(CRLevels::dimFX());
  button(dc,bx,y+27,ctlW,23,"Dim",Dim,good&&CRLevels::dimOn(),dim);
  button(dc,bx,y+53,ctlW,22,"Reference",Reference,good&&CRLevels::referenceOn(),good);
 }else{
  int td=d-1;
  bool tb=good&&MasterMFD::CRTalk::available()&&!MasterMFD::CRTalk::open()&&!MasterMFD::CRTalk::held();
  button(dc,bx,y+27,ctlW,23,"Talkback",TalkDest+td,good&&MasterMFD::CRTalk::enabled(td),tb);
 }
 drawMini(dc,level?CRLevels::track(d):nullptr,bx+ctlW+4,y,meterW,76);
 y+=std::max(79,2*kr+24)+4;
}
static void controls(HDC dc,int x,int& y,int w,bool good){
 section(dc,x,y,w,0,"Mix and external sources");
 if(expanded==0){
  button(dc,x,y,w,23,"Sum mix sources",Sum,good&&CRSources::sum(),good);y+=26;
  for(int i=0;i<8;++i){auto* t=good?CRSources::mixTrack(i):nullptr;if(!t)continue;button(dc,x,y,w,23,CRSources::mixName(i),Mix+i,CRSources::active(t),CRSources::sourcePath(t,false));y+=26;}
  for(int i=0;i<6;++i){auto* t=good?CRSources::extTrack(i):nullptr;if(!t)continue;button(dc,x,y,w,23,CRSources::extName(i),External+i,CRSources::active(t),CRSources::sourcePath(t,true));y+=26;}
 }
 for(int d=2;d<6;++d){section(dc,x,y,w,d-1,destName(d));if(expanded==d-1)destination(dc,x,y,w,d,good);}
 section(dc,x,y,w,5,"Speaker channels");
 if(expanded==5){
  auto sm=good?CRSpeakers::resolve():CRSpeakers::Map{};unsigned mask=CRSpeakers::mask(sm);
  if(sm.valid()){
   for(int i=0;i<sm.count;++i){int col=i%4,b=x+col*w/4,e=x+(col+1)*w/4;button(dc,b,y,e-b-2,24,CRSpeakers::label(sm,i),Speaker+i,(mask&(1u<<i))!=0,true);if(col==3||i==sm.count-1)y+=27;}
   const char* names[]={"L/R","Front","Surround","LFE","Height"};
   for(int i=0;i<5;++i){auto m=CRSpeakers::group(sm,i);button(dc,x,y,w,23,names[i],SpeakerGroup+i,m&&m==mask,m!=0);y+=26;}
  }else{label(dc,"Speaker control unavailable",x,y,w,22,12,fg(),true);y+=24;}
  button(dc,x,y,w,24,"Clear speaker solo",ClearSpeaker,mask!=0,sm.valid());y+=27;
 }
 section(dc,x,y,w,6,"Downmix presets");
 if(expanded==6){
  for(int i=0;i<4;++i){bool ok=good&&CRLevels::foldAvailable(i);button(dc,x,y,w,24,ok?CRLevels::title(i):"Unused preset",Fold+i,ok&&CRLevels::foldOn(i),ok);y+=27;}
  label(dc,good?CRLevels::foldName():"--",x,y,w,20,12,fg(),true);y+=22;
 }
 section(dc,x,y,w,7,"Monitors");
 if(expanded==7){for(int i=0;i<4;++i){button(dc,x,y,w,24,std::string(1,char('A'+i))+"  "+(good?CRMonitors::name(i):"--"),Monitor+i,good&&CRMonitors::on(i),good&&CRMonitors::available(i));y+=27;}}
 section(dc,x,y,w,8,"Talkback destinations");
 if(expanded==8){for(int i=0;i<5;++i){
  bool ok=good&&MasterMFD::CRTalk::available()&&!MasterMFD::CRTalk::open()&&!MasterMFD::CRTalk::held();
  button(dc,x,y,w*2/3-2,24,destName(i+1),TalkDest+i,good&&MasterMFD::CRTalk::enabled(i),ok);
  button(dc,x+w*2/3,y,w-w*2/3,24,good?MasterMFD::CRTalk::gainText(i):"--",TalkGain+i,false,ok);y+=27;
 }}
 section(dc,x,y,w,9,"Click");
 if(expanded==9){
  button(dc,x,y,w*2/3-2,24,"CLICK",Click,CRClick::on(),CRClick::available());
  button(dc,x+w*2/3,y,w-w*2/3,24,CRClick::globalLevel(),ClickGain,false,CRClick::available());y+=27;
  for(int i=0;i<6;++i){auto rt=CRClick::route(i);
   button(dc,x,y,w*2/3-2,24,destName(i),ClickDest+i,CRClick::sendOn(rt),rt.valid());
   button(dc,x+w*2/3,y,w-w*2/3,24,CRClick::sendLevel(rt),ClickDestGain+i,false,rt.valid());y+=27;}
 }
 section(dc,x,y,w,10,"Monitoring inserts");
 if(expanded==10){for(int i=0;i<6;++i){button(dc,x,y,w,24,std::string(destName(i))+" FX",OpenFX+i,false,good&&CRLevels::track(i)&&apiFXShow&&apiFXCount&&apiFXCount(CRLevels::track(i))>0);y+=27;}}
}
static ReaProject* meterProject=nullptr;static std::string meterGuid;
static std::vector<double> heldPeaks;static bool clipped=false;
static double lufsMax[2]={-120.,-120.};
static void resetPeaks(){heldPeaks.clear();clipped=false;}
static void resetLufs(){lufsMax[0]=lufsMax[1]=-120.;}
static MediaTrack* meterTrack(){return CRNative::valid()?CRNative::roleTrack("MIX_SOURCES"):nullptr;}
// I_VUMODE is a track display setting; temporarily borrow it only while the
// Meter view is visible. All audio/routing settings remain untouched.
struct ModeLease{ReaProject* project=nullptr;MediaTrack* track=nullptr;std::string guid;int original=0,applied=0,wanted=-1;};
static ModeLease modeLease;
static bool leaseAlive(){
 if(!modeLease.track||!modeLease.project||!apiWheelProject||!apiValidatePtr2)return false;
 for(int i=0;;++i){auto* p=apiWheelProject(i,nullptr,0);if(!p)return false;
  if(p==modeLease.project)return apiValidatePtr2(p,modeLease.track,"MediaTrack*")&&focusGuid(modeLease.track)==modeLease.guid;}
}
static void restoreMeterMode(){
 if(leaseAlive()&&apiGetVal&&apiSetVal&&(int)apiGetVal(modeLease.track,"I_VUMODE")==modeLease.applied&&modeLease.original!=modeLease.applied)
  apiSetVal(modeLease.track,"I_VUMODE",modeLease.original);
 modeLease=ModeLease{};
}
static bool syncMeterMode(){
 auto* p=wheelProject();auto* t=meters&&visible()?meterTrack():nullptr;
 const int wanted=loudness?(shortTerm?20:12):2;
 if(!t||!p||!apiGetVal||!apiSetVal||!apiGetTrackUIPeak){restoreMeterMode();return false;}
 const auto guid=focusGuid(t);if(guid.empty()){restoreMeterMode();return false;}
 if(modeLease.project!=p||modeLease.track!=t||modeLease.guid!=guid||modeLease.wanted!=wanted){
  restoreMeterMode();const int original=(int)apiGetVal(t,"I_VUMODE");
  // Clear disabled bit and stereo-only loudness flag: measure the full bus.
  const int applied=(original&~63)|wanted;
  if(applied!=original&&!apiSetVal(t,"I_VUMODE",applied))return false;
  modeLease={p,t,guid,original,applied,wanted};
 }
 return (int)apiGetVal(t,"I_VUMODE")==modeLease.applied;
}
static std::string lufsText(double db){
 if(!std::isfinite(db)||db<=-119.)return "--";
 char b[32]{};snprintf(b,sizeof(b),"%.1f LUFS",db);return b;
}
static void loudnessMeter(HDC dc,MediaTrack* t,bool active,int x,int& y,int w,int height){
 button(dc,x,y,w/2-2,24,"Momentary",LufsMomentary,!shortTerm);button(dc,x+w/2,y,w-w/2,24,"Short-term",LufsShortTerm,shortTerm);y+=28;
 const double db=active?peakDB(peak(t,1024)):-120.;
 const int which=shortTerm?1:0;if(active)lufsMax[which]=std::max(lufsMax[which],db);
 const int mh=std::max(140,height-28),gw=std::max(24,std::min(70,w/3)),gx=x+(w-gw)/2,gy=y;
 consoleSlot(dc,gx,gy,gw,mh,rgb(12,15,18),edge(),2);
 auto py=[&](double v){return gy+mh-2-(int)std::lround(std::clamp((v+60.)/60.,0.,1.)*(mh-4));};
 if(active){int fill=gy+mh-2-py(db);if(fill>0)rect(dc,gx+3,py(db),gw-6,fill,topColor());
  if(lufsMax[which]>-60.)rect(dc,gx+3,py(lufsMax[which]),gw-6,1,fg());}
 for(int tick:{0,-6,-12,-18,-24,-30,-36,-48,-60}){int yy=py(tick);
  label(dc,std::to_string(tick),x,yy-8,gx-x-7,16,11,fg(),true);line(dc,gx-5,yy,gx-1,yy,fg());}
 y+=mh+5;
 label(dc,std::string(shortTerm?"Short-term  ":"Momentary  ")+lufsText(db),x,y,w,24,13,fg(),true,true);y+=26;
 label(dc,std::string("Maximum  ")+lufsText(lufsMax[which]),x,y,w,24,12,fg(),true);y+=26;
 button(dc,x,y,w,24,"Reset loudness maximum",ResetLufs,false,active);y+=28;
}
static void meter(HDC dc,int x,int& y,int w,int height){
 button(dc,x,y,w/2-2,25,"Peak",PagePeak,!loudness);button(dc,x+w/2,y,w-w/2,25,"LUFS",PageLUFS,loudness);y+=29;
 button(dc,x,y,w,24,meterControls?"Hide room controls":"Show room controls",MeterControls,meterControls);y+=28;
 auto* t=meterTrack();const int n=nchan(t);auto p=wheelProject();const auto guid=focusGuid(t);
 if(p!=meterProject||guid!=meterGuid||(int)heldPeaks.size()!=n){meterProject=p;meterGuid=guid;heldPeaks.assign(n,-120.);clipped=false;resetLufs();}
 const bool active=t&&modeLease.project==p&&modeLease.guid==guid&&modeLease.track==t&&modeLease.wanted==(loudness?(shortTerm?20:12):2)&&apiGetTrackUIPeak&&apiGetVal&&(int)apiGetVal(t,"I_VUMODE")==modeLease.applied;
 title(dc,x,y,w,t?"Mix Sources - "+std::to_string(n)+" ch":"Mix Sources unavailable");y+=25;
 if(t&&!active){label(dc,"Meter mode unavailable",x,y,w,21,11,fg(),true);y+=23;}
 if(loudness){loudnessMeter(dc,t,active,x,y,w,height-26);return;}
 const int mh=std::max(170,height),gx=x+34,gw=std::max(1,w-44),gy=y;
 consoleSlot(dc,gx,gy,gw,mh,rgb(12,15,18),edge(),2);
 if(active&&n>0){
  for(int c=0;c<n;++c){
   const int a=gx+2+c*(gw-4)/n,b=gx+2+(c+1)*(gw-4)/n;
   const double db=peakDB(peak(t,c));heldPeaks[c]=std::max(heldPeaks[c],db);clipped=clipped||db>=0.;if(b<=a)continue;
   const int fill=(int)std::lround(std::clamp((db+60.)/63.,0.,1.)*(mh-4));int bottom=gy+mh-2;
   const int band=std::max(1,(mh-4)/12);for(int k=0;k<fill;k+=band){const int hh=std::min(band,fill-k);const auto color=mixColor(bottomColor(),topColor(),double(k)/std::max(1,mh-4));rect(dc,a,bottom-k-hh,std::max(1,b-a-1),hh,color);}
   if(db>=0.)rect(dc,a,gy+2,std::max(1,b-a-1),4,clipColor());
   if(heldPeaks[c]>-60.){int py=bottom-(int)std::lround(std::clamp((heldPeaks[c]+60.)/63.,0.,1.)*(mh-4));rect(dc,a,py,std::max(1,b-a-1),1,fg());}
  }
 }else label(dc,"No meter data",gx,gy,gw,mh,12,fg(),true);
 for(int db:{0,-6,-12,-18,-24,-36,-48,-60}){
  int yy=gy+mh-2-(int)std::lround((db+60.)/63.*(mh-4));label(dc,std::to_string(db),x,yy-8,28,16,11,fg(),true);line(dc,gx-5,yy,gx-1,yy,fg());
 }
 y+=mh+5;
 double max=-120.;for(auto v:heldPeaks)max=std::max(max,v);
 label(dc,"Peak max  "+dbText(max),x,y,w,24,13,clipped?clipColor():fg(),true,true);y+=26;
 button(dc,x,y,w,24,"Reset peak hold",ResetPeaks,clipped,active);y+=28;
}
// Artwork is loaded at runtime from the same external asset folder as ILP2.
static std::map<std::string,std::unique_ptr<Gdiplus::Bitmap>> evoArt;
static bool art(HDC dc,const char* name,int x,int y,int w,int h){
 auto it=evoArt.find(name);if(it==evoArt.end())it=evoArt.emplace(name,loadArtwork(name)).first;
 if(!it->second)return false;
 Gdiplus::Graphics g(dc);g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
 return g.DrawImage(it->second.get(),x,y,w,h)==Gdiplus::Ok;
}
static void evoButton(HDC dc,int x,int y,int w,int h,const std::string& text,int op,bool on,bool en,const char* color){
 if(w<1||h<1)return;
 std::string file=en?std::string("BUTTON_CS_")+color+(on?"_ON.bmp":"_DIM.bmp"):"BUTTON_CS_OFF.bmp";
 if(!art(dc,file.c_str(),x,y,w,h)){
  COLORREF c= !en?rgb(50,57,66):_stricmp(color,"RED")==0?rgb(176,86,86):_stricmp(color,"GREEN")==0?rgb(69,143,121):_stricmp(color,"AMBER")==0?rgb(182,132,54):rgb(100,151,173);
  if(!on)c=shade(c,-25);rect(dc,x,y,w,h,c);
 }
 label(dc,text,x+2,y,w-4,h,std::max(10,std::min(15,h/2)),en?rgb(12,27,33):rgb(140,150,160),true,on);
 hits.push_back({{x,y,x+w,y+h},op,en});
}
static void drawEvo(HDC dc,int w,int h){
 const double scale=std::min(w/1047.,std::max(1,h-header)/536.);
 const int x0=(w-(int)(1047*scale))/2,y0=header+(h-header-(int)(536*scale))/2;
 auto X=[&](int x){return x0+(int)std::lround(x*scale);};
 auto Y=[&](int y){return y0+(int)std::lround(y*scale);};
 auto B=[&](int x,int y,int ww,int hh,const std::string& t,int op,bool on,bool en,const char* c){evoButton(dc,X(x),Y(y),X(x+ww)-X(x),Y(y+hh)-Y(y),t,op,on,en,c);};
 auto T=[&](int x,int y,int ww,const std::string& t){label(dc,t,X(x),Y(y),X(x+ww)-X(x),std::max(15,(int)(30*scale)),std::max(11,(int)(19*scale)),rgb(130,174,183),true,true);};
 rect(dc,0,header,w,std::max(1,h-header),rgb(35,42,52));
 art(dc,"MonControl_bkgndB.bmp",X(0),Y(0),X(1047)-X(0),Y(536)-Y(0));
 const bool good=CRNative::evo()&&ready();if(!good||!CRLevels::track(evoDest))evoDest=0;
 T(11,12,216,"Monitor Control");
 T(234,12,802,evoDest==0?"Monitor Source":"Studio 01 Source");
 B(29,48,80,30,"Mute",Mute+evoDest,good&&CRLevels::muted(evoDest),good,"RED");
 B(122,48,80,30,"Fixed",Reference,good&&CRLevels::referenceOn(),good&&evoDest==0,"BLUE");
 B(29,82,80,30,"Dim",Dim,good&&CRLevels::dimOn(),good&&evoDest==0&&CRLevels::dimFX()>=0,"AMBER");
 B(122,82,80,30,good?CRLevels::levelText(evoDest):"--",Volume+evoDest,false,good,"BLUE");
 T(11,152,216,"Speaker Sets");
 for(int i=0;i<4;++i)B(28+(i%2)*94,196+(i/2)*42,82,32,CRMonitors::name(i),Monitor+i,good&&CRMonitors::on(i),good&&CRMonitors::available(i),"GREEN");
 T(11,382,216,"Monitor Format");
 const char* fmt[]={"7.1.4","7.1","Stereo","Mono"};
 for(int i=0;i<4;++i)B(28+(i%2)*94,424+(i/2)*40,82,31,fmt[i],Fold+i,good&&CRLevels::foldOn(i),good&&CRLevels::foldAvailable(i),"AMBER");
 B(256,55,94,35,"Main Mix",EvoSource,good&&CRSources::evoOn(evoDest,0),good&&CRSources::evoReceive(evoDest,0)>=0,"BLUE");
 for(int i=1;i<=8;++i)B(256+(i-1)*94,147,84,35,"Sub "+std::to_string(i),EvoSource+i,good&&CRSources::evoOn(evoDest,i),good&&CRSources::evoReceive(evoDest,i)>=0,"BLUE");
 for(int i=1;i<=12;++i)B(256+((i-1)%6)*94,246+((i-1)/6)*70,84,35,"Aux "+std::to_string(i),EvoSource+8+i,good&&CRSources::evoOn(evoDest,8+i),good&&CRSources::evoReceive(evoDest,8+i)>=0,"BLUE");
 for(int i=21;i<24;++i){
  if(CRSources::evoReceive(evoDest,i)<0)continue;
  B(256+(i-21)*134,420,124,35,CRSources::evoName(i),EvoSource+i,good&&CRSources::evoOn(evoDest,i),good,"BLUE");
 }
 B(690,55,116,35,evoDest==0?"Control Room":"Studio 01",EvoTarget,evoDest!=0,good&&CRLevels::track(2),"GREEN");
 B(820,55,180,35,"Set reference level",SetReference,false,good,"GREEN");
 if(!good){
  T(256,472,720,"EVO template not recognized — validate tracks");
 }else T(256,472,720,status.empty()?CRSources::evoSelectedName(evoDest):status);
 B(875,506,145,24,"Validate tracks",OpenSetup,false,true,"GREEN");
}
static void draw(HDC dc,int w,int h){
 paintProject=wheelProject();rect(dc,0,0,w,h,base());hits.clear();const int x=6,ww=std::max(1,w-12);const bool good=ready();
 if(forceEvoPanel&&!meters&&!embeddedParent){
  drawEvo(dc,w,h);contentHeight=h;scroll=0;
  rect(dc,0,0,w,header,shade(base(),-16));
  button(dc,x,4,ww/2-2,26,"Monitor Control",ViewCR,true);
  button(dc,x+ww/2,4,ww-ww/2,26,"Meter",ViewMeter,false);
  return;
 }
 const int saved=SaveDC(dc);IntersectClipRect(dc,0,header,w,h);
 int y=header+5-scroll;
 if(meters)meter(dc,x,y,ww,std::max(170,h-(meterControls?480:190)));
 else{
  if(!good){label(dc,"Native Control Room not ready",x,y,ww,24,12,fg(),true);y+=26;button(dc,x,y,ww,25,"Validate tracks",OpenSetup);y+=29;}
  controls(dc,x,y,ww,good);
 }
 if((!meters||meterControls)&&!forceEvoPanel&&!CRNative::evo()){
 destination(dc,x,y,ww,1,good);destination(dc,x,y,ww,0,good);
 title(dc,x,y,ww,good?"Monitor: "+CRMonitors::selectedName():"Monitor: --");y+=24;
 std::vector<bool> monOn,monEnabled;for(int i=0;i<4;++i){monOn.push_back(good&&CRMonitors::on(i));monEnabled.push_back(good&&CRMonitors::available(i));}
 rowButtons(dc,x,y,ww,{"A","B","C","D"},Monitor,monOn,monEnabled);y+=28;
 button(dc,x,y,ww/2-2,25,"Mute all",MuteAll,good&&CRLevels::allMuted(),good,rgb(153,66,62));
 button(dc,x+ww/2,y,ww-ww/2,25,"Set reference",SetReference,false,good);y+=29;
 const bool tb=good&&(MasterMFD::CRTalk::canStart()||holdingTalk);
 button(dc,x,y,ww,30,"Talkback (hold)",Talk,holdingTalk,tb,rgb(176,84,55));y+=34;
 if(good&&MasterMFD::CRTalk::open()&&!holdingTalk){button(dc,x,y,ww,25,"Mute microphone",MicMute,true,true,rgb(153,66,62));y+=29;}
 }
 if(!status.empty()&&GetTickCount64()<statusUntil){label(dc,status,x,y,ww,24,11,fg(),true);y+=26;}
 contentHeight=y+scroll;RestoreDC(dc,saved);
 rect(dc,0,0,w,header,shade(base(),-16));button(dc,x,4,ww/2-2,26,"Control Room",ViewCR,!meters);button(dc,x+ww/2,4,ww-ww/2,26,"Meter",ViewMeter,meters);
 // Scrollbar covers only the content; tabs remain pinned.
 SCROLLINFO si{};si.cbSize=sizeof(si);si.fMask=SIF_RANGE|SIF_PAGE|SIF_POS;si.nMin=0;si.nMax=std::max(0,contentHeight-header-1);si.nPage=std::max(1,h-header);si.nPos=scroll;if(window)SetScrollInfo(window,SB_VERT,&si,TRUE);
}
static int hitAt(int x,int y){POINT p{(LONG)x,(LONG)y};for(auto i=hits.rbegin();i!=hits.rend();++i){if(y<header&&i->op!=ViewCR&&i->op!=ViewMeter)continue;if(i->enabled&&PtInRect(&i->rc,p))return i->op;}return 0;}
static void scrollTo(int v){RECT r{};if(!window||!GetClientRect(window,&r))return;scroll=std::clamp(v,0,std::max(0,contentHeight-(int)r.bottom));InvalidateRect(window,nullptr,FALSE);}
static void releaseTalk(){if(!holdingTalk)return;holdingTalk=false;if(!MasterMFD::CRTalk::release())notice("Talkback mute failed - check input");}
static bool dragValid(){return dragDest>=0&&wheelProject()==dragProject&&ready()&&CRLevels::track(dragDest)&&focusGuid(CRLevels::track(dragDest))==dragGuid;}
static void finishInput(){dragDest=-1;dragProject=nullptr;dragGuid.clear();releaseTalk();}
static void invoke(int op){
 if(op==ViewCR||op==ViewMeter){meters=op==ViewMeter;scroll=0;syncMeterMode();save();}
 else if(op==PagePeak||op==PageLUFS){loudness=op==PageLUFS;scroll=0;restoreMeterMode();syncMeterMode();save();}
 else if(op==LufsMomentary||op==LufsShortTerm){shortTerm=op==LufsShortTerm;restoreMeterMode();syncMeterMode();save();}
 else if(op==ResetPeaks){std::fill(heldPeaks.begin(),heldPeaks.end(),-120.);clipped=false;}
 else if(op==ResetLufs)resetLufs();
 else if(op==MeterControls){meterControls=!meterControls;scroll=0;save();}
 else if(op==OpenSetup)CRNative::showStatus();
 else if(op==EvoTarget){evoDest=evoDest==0?2:0;status.clear();}
 else if(op>=EvoSource&&op<EvoSource+CRSources::evoCount){changed(CRSources::evoChoose(evoDest,op-EvoSource));return;}
 else if(op>=Expand&&op<=Expand+10){int s=op-Expand;if(meters){meters=false;restoreMeterMode();expanded=s;scroll=0;}else expanded=expanded==s?-1:s;save();}
 else if(op==Click){changed(CRClick::toggle());return;}
 else if(op==ClickGain){changed(CRClick::configureLevel(-1));return;}
 else if(op>=ClickDest&&op<ClickDest+6){changed(CRClick::toggleSend(op-ClickDest));return;}
 else if(op>=ClickDestGain&&op<ClickDestGain+6){changed(CRClick::configureLevel(op-ClickDestGain));return;}
 else{
  if(!ready())return;bool ok=false;
  if(op>=Mute&&op<Mute+6)ok=CRLevels::toggleMute(op-Mute);
  else if(op>=Destination&&op<Destination+36)ok=CRSources::chooseDestination((op-Destination)/6,(op-Destination)%6);
  else if(op>=Mix&&op<Mix+8)ok=CRSources::chooseMix(op-Mix,(GetKeyState(VK_MENU)&0x8000)!=0);
  else if(op>=External&&op<External+6)ok=CRSources::chooseExternal(op-External);
  else if(op==Sum)ok=CRSources::toggleSum();
  else if(op>=Monitor&&op<Monitor+4)ok=CRMonitors::choose(op-Monitor);
  else if(op>=Fold&&op<Fold+4)ok=CRLevels::chooseFold(op-Fold);
  else if(op>=Speaker&&op<Speaker+16)ok=CRSpeakers::toggle(op-Speaker,(GetKeyState(VK_CONTROL)&0x8000)!=0);
  else if(op>=SpeakerGroup&&op<SpeakerGroup+5)ok=CRSpeakers::toggleGroup(op-SpeakerGroup);
  else if(op==ClearSpeaker)ok=CRSpeakers::clear();
  else if(op==Dim)ok=CRLevels::toggleDim();
  else if(op==Reference)ok=CRLevels::toggleReference();
  else if(op==SetReference)ok=CRLevels::configureReference();
  else if(op==MuteAll)ok=CRLevels::muteAll();
  else if(op==MicMute)ok=MasterMFD::CRTalk::closeMic();
  else if(op>=TalkDest&&op<TalkDest+5)ok=MasterMFD::CRTalk::toggle(op-TalkDest);
  else if(op>=TalkGain&&op<TalkGain+5)ok=MasterMFD::CRTalk::configureGain(op-TalkGain);
  else if(op>=OpenFX&&op<OpenFX+6){auto* t=CRLevels::track(op-OpenFX);if(t&&apiFXShow&&apiFXCount&&apiFXCount(t)>0){apiFXShow(t,0,1);ok=true;}}
  else return;
  changed(ok);return;
 }
 if(window)InvalidateRect(window,nullptr,FALSE);
}
static void close(){
 if(!window||closing)return;closing=true;auto hwnd=window;finishInput();restoreMeterMode();
 if(GetCapture()==hwnd)ReleaseCapture();save();KillTimer(hwnd,1);
 if(docked&&dockRemove)dockRemove(hwnd);docked=false;
 if(IsWindow(hwnd))DestroyWindow(hwnd);window=nullptr;embeddedParent=nullptr;hits.clear();freeBuffer();closing=false;refreshChannelViewActionFeedback();
}
static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
 switch(msg){
 case WM_GETMINMAXINFO:{auto* m=reinterpret_cast<MINMAXINFO*>(lp);m->ptMinTrackSize.x=235;m->ptMinTrackSize.y=240;return 0;}
 case WM_ERASEBKGND:return 1;
 case WM_SIZE:scrollTo(scroll);return 0;
 case WM_TIMER:
  if(wp==1){
   if(holdingTalk&&(GetCapture()!=hwnd||!visible()||!MasterMFD::CRTalk::held()))releaseTalk();
   MasterMFD::CRTalk::service();
   if(dragDest>=0&&!dragValid()){dragDest=-1;if(GetCapture()==hwnd)ReleaseCapture();}
   syncMeterMode();if(visible())InvalidateRect(hwnd,nullptr,FALSE);
  }return 0;
 case WM_PAINT:{PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);RECT r{};GetClientRect(hwnd,&r);int w=r.right,h=r.bottom;
  if(w>0&&h>0){if(ensureBuffer(dc,w,h)){draw(buffer,w,h);BitBlt(dc,0,0,w,h,buffer,0,0,SRCCOPY);}else draw(dc,w,h);}
  EndPaint(hwnd,&ps);if(scroll>std::max(0,contentHeight-h))scrollTo(scroll);return 0;}
 case WM_VSCROLL:{SCROLLINFO si{};si.cbSize=sizeof(si);si.fMask=SIF_ALL;GetScrollInfo(hwnd,SB_VERT,&si);int v=scroll;
  switch(LOWORD(wp)){case SB_LINEUP:v-=27;break;case SB_LINEDOWN:v+=27;break;case SB_PAGEUP:v-=si.nPage;break;case SB_PAGEDOWN:v+=si.nPage;break;case SB_THUMBTRACK:case SB_THUMBPOSITION:v=si.nTrackPos;break;case SB_TOP:v=0;break;case SB_BOTTOM:v=si.nMax;break;}scrollTo(v);return 0;}
 case WM_MOUSEWHEEL:{POINT p{(short)LOWORD(lp),(short)HIWORD(lp)};ScreenToClient(hwnd,&p);int op=hitAt(p.x,p.y),delta=(short)HIWORD(wp)/WHEEL_DELTA;
  if(wheelProject()==paintProject&&op>=Volume&&op<Volume+6&&ready())changed(CRLevels::stepVolume(op-Volume,delta));else scrollTo(scroll-delta*54);return 0;}
 case WM_LBUTTONDOWN:{if(wheelProject()!=paintProject){InvalidateRect(hwnd,nullptr,FALSE);return 0;}int x=(short)LOWORD(lp),y=(short)HIWORD(lp),op=hitAt(x,y);
  if(op==Talk){SetCapture(hwnd);if(GetCapture()==hwnd&&MasterMFD::CRTalk::start())holdingTalk=true;else{if(GetCapture()==hwnd)ReleaseCapture();notice("Talkback unavailable");}InvalidateRect(hwnd,nullptr,FALSE);return 0;}
  if(op>=Volume&&op<Volume+6&&ready()){auto* t=CRLevels::track(op-Volume);dragGuid=focusGuid(t);if(t&&!dragGuid.empty()){dragDest=op-Volume;dragProject=wheelProject();dragY=y;dragNorm=CRLevels::norm(dragDest);SetCapture(hwnd);}return 0;}
  if(op)invoke(op);return 0;}
 case WM_MOUSEMOVE:if(dragDest>=0&&GetCapture()==hwnd&&dragValid()){changed(CRLevels::setNorm(dragDest,dragNorm+(dragY-(short)HIWORD(lp))/180.));}return 0;
 case WM_LBUTTONUP:finishInput();if(GetCapture()==hwnd)ReleaseCapture();InvalidateRect(hwnd,nullptr,FALSE);return 0;
 case WM_CANCELMODE:case WM_CAPTURECHANGED:finishInput();return 0;
 case WM_CLOSE:close();return 0;
 case WM_DESTROY:finishInput();restoreMeterMode();KillTimer(hwnd,1);if(window==hwnd){window=nullptr;embeddedParent=nullptr;}freeBuffer();return 0;
 }
 return DefWindowProcA(hwnd,msg,wp,lp);
}
static void openWindow(HWND parent=nullptr){
 if(window||!g_host)return;
 auto load=[](const char* s){return g_host->GetFunc(s);};
 dockAdd=(decltype(dockAdd))load("DockWindowAdd");dockAddEx=(decltype(dockAddEx))load("DockWindowAddEx");
 dockRemove=(decltype(dockRemove))load("DockWindowRemove");dockChild=(decltype(dockChild))load("DockIsChildOfDock");
 WNDCLASSA wc{};wc.lpfnWndProc=proc;wc.hInstance=g_dll;wc.lpszClassName="ReaNuageControlRoomPanel";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
 if(!RegisterClassA(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return;
 auto path=windowSettingsPath();auto get=[&](const char* k,int fallback){return (int)GetPrivateProfileIntA("ControlRoomPanel",k,fallback,path.c_str());};
 meters=get("Meter",0)!=0;loudness=get("Loudness",0)!=0;shortTerm=get("ShortTerm",0)!=0;meterControls=get("MeterControls",1)!=0;expanded=std::clamp(get("Expanded",-1),-1,10);scroll=0;resetPeaks();resetLufs();meterProject=nullptr;meterGuid.clear();status.clear();
 int w=std::clamp(get("Width",330),235,1600),h=std::clamp(get("Height",840),240,1800),x=get("Left",100),y=get("Top",100);
 if(!parent){forceEvoPanel=true;w=1065;h=615;meters=false;CRNative::discover(true);}else forceEvoPanel=false;
 RECT r{(LONG)x,(LONG)y,(LONG)(x+w),(LONG)(y+h)};if(!MonitorFromRect(&r,MONITOR_DEFAULTTONULL)){x=CW_USEDEFAULT;y=CW_USEDEFAULT;}
 embeddedParent=parent;
 window=CreateWindowExA(parent?0:WS_EX_TOOLWINDOW,wc.lpszClassName,parent?"ReaNuage Control Room / Main Meter":"ReaVo v0.18.1 — EVO Monitor Control",
   parent?(WS_CHILD|WS_VSCROLL):(WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_THICKFRAME|WS_VSCROLL),
   parent?0:x,parent?0:y,parent?280:w,parent?400:h,parent?parent:g_host->hwnd_main,nullptr,g_dll,nullptr);
 if(!window){embeddedParent=nullptr;return;}
 if(!parent&&!forceEvoPanel&&dockRemove){if(dockAddEx){dockAddEx(window,"ReaNuage Control Room",ident,true);docked=true;}else if(dockAdd){dockAdd(window,"ReaNuage Control Room",-1,true);docked=true;}}
 ShowWindow(window,SW_SHOW);SetTimer(window,1,16,nullptr);InvalidateRect(window,nullptr,FALSE);
}
// The desktop console and dockable panel share one native instance and one
// metering/talkback lease. Moving into the console saves the floating layout.
static void attach(HWND parent,int x,int y,int w,int h){
 if(!parent||w<=0||h<=0||CRNative::evo()||(window&&forceEvoPanel))return;
 if(window&&embeddedParent!=parent)close();
 if(!window)openWindow(parent);
 if(!window||embeddedParent!=parent)return;
 RECT r{};GetWindowRect(window,&r);MapWindowPoints(nullptr,parent,reinterpret_cast<POINT*>(&r),2);
 if(r.left!=x||r.top!=y||r.right-r.left!=w||r.bottom-r.top!=h)
   SetWindowPos(window,nullptr,x,y,w,h,SWP_NOZORDER|SWP_NOACTIVATE);
}
static void detach(HWND parent){if(window&&embeddedParent==parent)close();}
static void show(){
 if(window&&embeddedParent)close();
 if(window){close();return;}openWindow();
}
static ReaProject* compactProject=nullptr;
static std::string compactGuid;
static int compactY=0;static double compactNorm=0.;static bool compactDrag=false;
static void closeCompact(){
 if(!compact)return;auto hwnd=compact;compact=nullptr;compactDrag=false;
 if(GetCapture()==hwnd)ReleaseCapture();KillTimer(hwnd,1);
 if(compactDocked&&dockRemove)dockRemove(hwnd);compactDocked=false;
 if(IsWindow(hwnd))DestroyWindow(hwnd);
}
static LRESULT CALLBACK compactProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
 RECT r{};GetClientRect(hwnd,&r);int w=r.right,h=r.bottom;
 auto valid=[](){return CRNative::evo()&&ready()&&CRLevels::track(0)&&wheelProject()==compactProject&&focusGuid(CRLevels::track(0))==compactGuid;};
 switch(msg){
 case WM_ERASEBKGND:return 1;
 case WM_TIMER:if(IsWindowVisible(hwnd))InvalidateRect(hwnd,nullptr,FALSE);return 0;
 case WM_PAINT:{
  PAINTSTRUCT ps{};auto dc=BeginPaint(hwnd,&ps);
  rect(dc,0,0,w,h,rgb(26,32,39));art(dc,"MonPanelBack.bmp",0,0,w,h);
  bool good=CRNative::evo()&&ready()&&CRLevels::track(0);
  if(!compactDrag){compactProject=wheelProject();compactGuid=good?focusGuid(CRLevels::track(0)):"";}
  const int kw=w/2,kh=std::max(16,h-22);
  if(!art(dc,"Monitor Knob.bmp",3,2,std::min(kw-6,kh),kh))paintStripKnob(dc,kw/2,kh/2,std::max(5,std::min(kw,kh)/2-3),good?CRLevels::norm(0):0.,rgb(26,32,39),rgb(80,160,160));
  label(dc,good?CRLevels::levelText(0):"--",0,h-22,kw,22,12,rgb(225,238,242),true,true);
  auto key=[&](const char* img,const char* t,int y,int hh,bool on){
   if(!art(dc,img,kw+2,y,w-kw-4,hh))rect(dc,kw+2,y,w-kw-4,hh,on?rgb(155,80,60):rgb(67,82,91));
   label(dc,t,kw+2,y,w-kw-4,hh,12,rgb(230,240,245),true,on);
  };
  if(good&&CRLevels::dimOn())key("Monitor Dim On.bmp","Dim",2,h/2-4,true);else key("BUTTON_CS_AMBER_DIM.bmp","Dim",2,h/2-4,false);
  key(good&&CRLevels::muted(0)?"Monitor Mute On.bmp":"Monitor Mute Off.bmp","Mute",h/2+1,h-h/2-3,good&&CRLevels::muted(0));
  EndPaint(hwnd,&ps);return 0;}
 case WM_LBUTTONDOWN:if(valid()){
  int x=(short)LOWORD(lp),y=(short)HIWORD(lp);
  if(x<w/2){compactDrag=true;compactY=y;compactNorm=CRLevels::norm(0);SetCapture(hwnd);}
  else changed(y<h/2?CRLevels::toggleDim():CRLevels::toggleMute(0));
  InvalidateRect(hwnd,nullptr,FALSE);
 }return 0;
 case WM_MOUSEMOVE:if(compactDrag&&GetCapture()==hwnd&&valid())changed(CRLevels::setNorm(0,compactNorm+(compactY-(short)HIWORD(lp))/180.));return 0;
 case WM_MOUSEWHEEL:if(valid())changed(CRLevels::stepVolume(0,(short)HIWORD(wp)/WHEEL_DELTA));return 0;
 case WM_LBUTTONUP:compactDrag=false;if(GetCapture()==hwnd)ReleaseCapture();return 0;
 case WM_CANCELMODE:case WM_CAPTURECHANGED:compactDrag=false;return 0;
 case WM_CLOSE:closeCompact();return 0;
 case WM_DESTROY:KillTimer(hwnd,1);if(compact==hwnd)compact=nullptr;return 0;
 }
 return DefWindowProcA(hwnd,msg,wp,lp);
}
static void showCompact(){
 if(compact){SetForegroundWindow(compact);return;}if(!g_host)return;
 dockAddEx=(decltype(dockAddEx))g_host->GetFunc("DockWindowAddEx");
 dockRemove=(decltype(dockRemove))g_host->GetFunc("DockWindowRemove");
 WNDCLASSA wc{};wc.lpfnWndProc=compactProc;wc.hInstance=g_dll;wc.lpszClassName="ReaVoCompactMonitor";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
 if(!RegisterClassA(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return;
 compact=CreateWindowExA(WS_EX_TOOLWINDOW,wc.lpszClassName,"ReaVo Monitor Level",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_THICKFRAME,CW_USEDEFAULT,CW_USEDEFAULT,218,166,g_host->hwnd_main,nullptr,g_dll,nullptr);
 if(!compact)return;
 if(dockAddEx&&dockRemove){dockAddEx(compact,"ReaVo Monitor Level","ReaVo_MonitorLevel",true);compactDocked=true;}
 ShowWindow(compact,SW_SHOW);SetTimer(compact,1,50,nullptr);
}
static int panelCommands[3]{};static gaccel_register_t panelAccel[3]{};static bool panelActionRegistered[3]{},panelHook=false;
static bool panelCommandHook(int cmd,int){
 if(panelCommands[0]&&cmd==panelCommands[0]){if(window&&embeddedParent)close();if(!window)openWindow();if(window)SetForegroundWindow(window);return true;}
 if(panelCommands[1]&&cmd==panelCommands[1]){showCompact();return true;}
 if(panelCommands[2]&&cmd==panelCommands[2]){CRNative::showStatus();return true;}return false;
}
static void registerActions(){
 if(!g_host||panelHook)return;
 const char* ids[]={"REAVO_SHOW_MONITOR","REAVO_SHOW_MONITOR_LEVEL","REAVO_VALIDATE_EVO_CONTROL_ROOM"};
 const char* descriptions[]={"ReaVo: Show monitor control panel","ReaVo: Show compact monitor level","ReaVo: Validate EVO Control Room"};
 for(int i=0;i<3;++i){panelCommands[i]=g_host->Register("command_id",(void*)ids[i]);if(panelCommands[i]){
  panelAccel[i].accel.cmd=(WORD)panelCommands[i];panelAccel[i].desc=descriptions[i];
  panelActionRegistered[i]=g_host->Register("gaccel",&panelAccel[i])!=0;}}
 panelHook=g_host->Register("hookcommand",(void*)panelCommandHook)!=0;
}
static void unregisterActions(){
 closeCompact();evoArt.clear();if(!g_host)return;
 if(panelHook)g_host->Register("-hookcommand",(void*)panelCommandHook);
 for(int i=0;i<3;++i){if(panelActionRegistered[i])g_host->Register("-gaccel",&panelAccel[i]);panelActionRegistered[i]=false;panelCommands[i]=0;}
 panelHook=false;UnregisterClassA("ReaVoCompactMonitor",g_dll);
}
static bool open(){return window!=nullptr;}
}

